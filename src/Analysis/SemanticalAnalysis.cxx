#include "SemanticalAnalysis.hxx"

#include <algorithm>
#include <optional>
#include <source_location>
#include <utility>
#include <variant>

#include "../Lex/Lexer.hxx"
#include "../Parser/Parser.hxx"
#include "../Diagnostic/Exceptions.hxx"
#include "Declarations.hxx"
#include "Diagnostic/Sources.hxx"
#include "Expr/Expr.hxx"
#include "../Builtins/Builtins.hxx"


// potential macro
#if false
#define PIE_FIND_VAR_OR_RET(name)
#endif


namespace pie {
namespace analysis {

std::string stringify(const std::vector<std::string>& spaces) {
    if (spaces.size() == 1) return spaces[0];

    std::string s = spaces[0];
    for (const auto& space : spaces | std::views::drop(1))
        s += "::" + space;

    return s;
}

size_t SemanticalAnalysis::next() noexcept {
    auto index = variable_index++;

    // skip reserved IDs
    if (index == std::to_underlying(ReservedIDs::UNNAMED)) {
        index += RESERVED_IDS_SIZE;
        variable_index = index + 1;
    }

    return index;
}

SemanticalAnalysis::SemanticalAnalysis(const size_t v_index) :
    variable_index{std::max(v_index, builtins::NAMES.size())}, constant_index{0}
{
    env.push_back({{}, EnvTag::SCOPE});


    for (size_t i{}; const auto builtin : builtins::NAMES) 
        env[0].first.vars[builtin] = i++;
}



void SemanticalAnalysis::operator()(expr::Num *n) {
    auto str = n->stringify();

    // has it been re-assigned?
    if (auto id = findVariable(str)) {
        n->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }


    // has it been used before? (avoid loading it twice)
    if (auto id = findConstant(str)) {
        n->constant_ID = *id;
        return;
    }


    // load it into memory
    n->constant_ID = constant_index++;
    if (n->num.find('.') != std::string::npos) {
        // double
        constants.insert({str, {n->constant_ID, std::stod(n->num)}});
    }
    else {
        // integer
        constants.insert({str, {n->constant_ID, BigInt{n->num}}});
    }
}



void SemanticalAnalysis::operator()(expr::Bool *b) {
    auto str = b->stringify();

    if (auto id = findVariable(str)) {
        b->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }


    // has it been used before? (avoid loading it twice)
    if (auto id = findConstant(str)) {
        b->constant_ID = *id;
        return;
    }


    // load it into memory
    b->constant_ID = constant_index++;
    constants.insert({str, {b->constant_ID, b->boolean}});
}



void SemanticalAnalysis::operator()(expr::String *s) {
    auto str = s->stringify();

    if (auto id = findVariable(str)) {
        s->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }


    // has it been used before? (avoid loading it twice)
    if (auto id = findConstant(str)) {
        s->constant_ID = *id;
        return;
    }


    // load it into memory
    s->constant_ID = constant_index++;
    constants.insert({str, {s->constant_ID, s->str}});
}



void SemanticalAnalysis::operator()(expr::FString *s) {
    auto str = s->stringify();

    if (auto id = findVariable(str)) {
        s->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    for (const auto& inner : s->exprs) {
        std::visit(*this, inner.second->variant());
    }

    // // has it been used before? (avoid loading it twice)
    // if (auto id = findConstant(str)) {
    //     s->constant_ID = *id;
    //     return;
    // }


    // // load it into memory
    // s->constant_ID = constant_index++;
    // constants.insert({str, {s->constant_ID, s->str}});
}



void SemanticalAnalysis::operator()(expr::Fix *f) {
    if (auto id = findVariable(f->stringify())) {
        f->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    // std::visit(*this, f->funcs[0]->variant());
    auto func = dynamic_cast<expr::Closure*>(f->funcs[0].get());
    // std::visit(*this, func->body->variant());
    std::visit(*this, func->variant());
}



void SemanticalAnalysis::accessAssign(expr::Access *acc, expr::Assignment *ass) {
    std::visit(*this, ass->rhs->variant());

    if (auto name = dynamic_cast<expr::Name*>(acc->var.get())) {
        if (const auto id = findVariable(name->name); id) {
            name->var_ID = *id;
        }
        else util::error<except::NameLookup>("Name `" + acc->var->stringify() + "` not found in assignment: " + ass->stringify());
    }
    else std::visit(*this, acc->var->variant());

}



void SemanticalAnalysis::spaceAccessAssign(expr::SpaceAccess *acc, expr::Assignment *ass) {
    const auto space = findSpace(acc->spaces, acc->global);
    if (not space) { // global access `::x`
        for (const auto& [name, id] : env.front().first.vars) {
            if (name == acc->expr->stringify()) {
                acc->expr->var_ID = id;
                break;
            }
        }
    }
    else for (const auto& [name, id] : space->members) {
        if (name == acc->expr->stringify()) {
            acc->expr->var_ID = id;
            break;
        }
    }

    std::visit(*this, ass->rhs->variant());
}



bool SemanticalAnalysis::declareBefore(const expr::Expr *expr) {
    return dynamic_cast<const expr::Closure*>(expr)
        or dynamic_cast<const expr::Class  *>(expr)
        or dynamic_cast<const expr::Union  *>(expr)
        or dynamic_cast<const expr::Enum   *>(expr);
}

void SemanticalAnalysis::operator()(expr::Assignment *ass) {
    if (auto *acc = dynamic_cast<expr::Access*>(ass->lhs.get()))
        return accessAssign(acc, ass);

    if (auto *acc = dynamic_cast<expr::SpaceAccess*>(ass->lhs.get())) 
        return spaceAccessAssign(acc, ass);




    // this allows for recursion
    const bool pre_declare = declareBefore(ass->rhs.get());
    if (pre_declare) {
        // if there is a type explicitly stated, then a new variable should be create no matter what
        if (not type::shouldReassign(ass->type)) {
            ass->lhs->var_ID = inside_syntax ? std::to_underlying(ReservedIDs::DYNAMIC) : next();
            ass->declares = true;
            addVar(ass->lhs->stringify(), ass->lhs->var_ID);
        }
        else if (const auto id = findVariable(ass->lhs->stringify()); id) {
            ass->lhs->var_ID = *id;
        }
        else {
            // ass->lhs->var_ID = next();
            ass->lhs->var_ID = inside_syntax ? std::to_underlying(ReservedIDs::DYNAMIC) : next();
            ass->declares = true;
            addVar(ass->lhs->stringify(), ass->lhs->var_ID);
        }
    }

    std::visit(*this, ass->rhs->variant());
    if (const auto id = findVariable(ass->type->text()); id) {
        ass->type->ID = *id;
    }
    else std::visit(*this, expr::Type{ass->type}.variant());


    if (not pre_declare) {
        // if there is a type explicitly stated, then a new variable should be create no matter what
        if (not type::shouldReassign(ass->type)) {
            // ass->lhs->var_ID = inside_syntax ? std::to_underlying(ReservedIDs::DYNAMIC) : next();
            ass->lhs->var_ID = next();
            ass->declares = true;
            addVar(ass->lhs->stringify(), ass->lhs->var_ID);
        }
        else if (const auto id = findVariable(ass->lhs->stringify()); id) {
            ass->lhs->var_ID = *id;

            // add it to the scope
            if (inside_syntax) addVar(ass->lhs->stringify(), *id);
        }
        else { // I could probably shorten this to only use an "if-else" and not "if-elif-else"
            // ass->lhs->var_ID = inside_syntax ? std::to_underlying(ReservedIDs::DYNAMIC) : next();
            ass->lhs->var_ID = next();
            ass->declares = true;
            addVar(ass->lhs->stringify(), ass->lhs->var_ID);
        }
    }
}



void SemanticalAnalysis::operator()(expr::InferredAssignment *inf) {
    // Inferred Assignment always declares a new variable

    // allows for recursion
    const bool is_closure = dynamic_cast<expr::Closure*>(inf->rhs.get());
    const bool is_class   = dynamic_cast<expr::Class  *>(inf->rhs.get());
    if (is_closure or is_class) {
        inf->name.ID = next();
        addVar(inf->name.name, inf->name.ID);
    }

    std::visit(*this, inf->rhs->variant());

    if (not is_closure and not is_class) {
        inf->name.ID = next();
        addVar(inf->name.name, inf->name.ID);
    }
}



void SemanticalAnalysis::checkPattern(expr::unpack::Pattern *pattern) {
    // regular assignment could re-assign an exisiting variable,
    // or create a new one if it doesn't already exisit

    if (pattern->value) std::visit(*this, pattern->value->variant());
    if (pattern->type ) visitType(pattern->type);

    if (auto expr = dynamic_cast<expr::unpack::Expr*>(pattern)) {
        if (
            dynamic_cast<expr::Access     *>(expr->expr.get()) or
            dynamic_cast<expr::SpaceAccess*>(expr->expr.get())
        )
            return std::visit(*this, expr->expr->variant());


        if (expr->expr) {
            if (const auto id = findVariable(expr->expr->stringify()); id) {
                expr->expr->var_ID = *id;
                if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
            }
            expr->expr->var_ID = next();
            addVar(expr->expr->stringify(), expr->expr->var_ID);
        }
    }
    else if (auto list = dynamic_cast<expr::unpack::List*>(pattern)) {
        // std::ranges::for_each(list->patterns, [this](const auto& pat) { return checkPattern(pat.get()); });
        for (const auto& pat : list->patterns) checkPattern(pat.get());
    }
    // else if (auto map = dynamic_cast<expr::unpack::Map*>(pattern)) {
    //     for (const auto& [key, val] : map->patterns) {
    //         checkPattern(key.get());
    //         checkPattern(val.get());
    //     }
    // }
    else if (auto pack = dynamic_cast<expr::unpack::Pack*>(pattern)) {
        // nameless pack
        if (not pack->pattern) return;
        checkPattern(pack->pattern.get());

        // if (const auto id = findVariable(pack->expr->stringify()); id) {
        //     pack->expr->var_ID = *id;
        //     if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
        // }

        // pack->expr->var_ID = next();
        // addVar(pack->expr->stringify(), pack->expr->var_ID);
    }
    else util::error();
}



// bad naming, but the implication of `inferred` is to ALWAYS introduce a new name
// as oppose to assigning to an existing one
void SemanticalAnalysis::checkPattern(expr::unpack::Pattern *pattern, [[maybe_unused]] bool inferred) {
    // Inferred Assignment always declares a new variable

    if (auto expr = dynamic_cast<expr::unpack::Expr*>(pattern)) {
        // relaxing that restriction
        // if (not dynamic_cast<expr::Name*>(expr->expr.get()))
        //     util::error("Only proper names may appear on the LHS of the walrus operator `:=`");

        if (expr->expr) {
            expr->expr->var_ID = next();
            addVar(expr->expr->stringify(), expr->expr->var_ID);
        }
    }
    else if (auto list = dynamic_cast<expr::unpack::List*>(pattern)) {
        // std::ranges::for_each(list->patterns, [this, inferred](const auto& pat) { return checkPattern(pat.get(), inferred); });
        for (const auto& pat : list->patterns) checkPattern(pat.get(), {});
    }
    // else if (auto map = dynamic_cast<expr::unpack::Map*>(pattern)) {
    //     for (const auto& [key, val] : map->patterns) {
    //         checkPattern(key.get(), inferred);
    //         checkPattern(val.get(), inferred);
    //     }
    // }
    else if (auto pack = dynamic_cast<expr::unpack::Pack*>(pattern)) {
        // nameless pack
        if (not pack->pattern) return;
        checkPattern(pack->pattern.get(), {});
    }
    // should I add one in the uninferred overload too?
    // effectively allowing reassigning to outer vars..
    else if (auto syn = dynamic_cast<expr::unpack::Syntax*>(pattern)) {
        // holes declare their names. the same name twice is the same hole
        std::unordered_map<std::string, ssize_t> ids;

        for (const auto& hole : syn->holes) {
            auto name = hole->expr->stringify();

            auto [it, fresh] = ids.try_emplace(name, -1);

            if (fresh) {
                it->second = next();
                addVar(name, it->second);
            }

            hole->var_ID = it->second;
        }
    }
    else util::error();

    if (pattern->type) visitType(pattern->type);
    if (pattern->value) std::visit(*this, pattern->value->variant());
}



void SemanticalAnalysis::operator()(expr::InferredUnpackment *unpack) {
    constexpr auto INFERRED = true;

    std::visit(*this, unpack->rhs->variant());

    checkPattern(unpack->pattern.get(), INFERRED);
}


void SemanticalAnalysis::operator()(expr::Unpackment *unpack) {
    std::visit(*this, unpack->rhs->variant());

    if (const auto id = findVariable(unpack->type->text()))
        unpack->type->ID = *id;
    else
        std::visit(*this, expr::Type{unpack->type}.variant());

    checkPattern(unpack->pattern.get());
}



void SemanticalAnalysis::operator()(expr::Name *name) {
    if (const auto id = findVariable(name->name)) {
        name->var_ID = *id;
        return;
    }

    util::error<except::NameLookup>("Name `" + name->name + "` with ID [" + std::to_string(name->var_ID) + "] not found!");
}



void SemanticalAnalysis::operator()(expr::Block *b) {
    if (auto id = findVariable(b->stringify())) {
        b->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    ScopeGuard sg{this};

    for (const auto& e : b->lines)
        std::visit(*this, e->variant());
}



void SemanticalAnalysis::operator()(expr::Closure *c) {
    if (auto id = findVariable(c->stringify())) {
        c->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }


    auto process = [this] (
        expr::Closure::Param& param,
        const type::TypePtr& type,
        const expr::ExprPtr& def
    ) {
        std::visit(*this, expr::Type{type}.variant());

        if (auto expr_type = type::isExpr(type)) {
            if (const auto id = findVariable(type->text()); id)
                expr_type->t->var_ID = *id;
        }

        if (std::holds_alternative<expr::unpack::PatternPtr>(param)) {
            constexpr auto INFERRED = true;
            checkPattern(get<expr::unpack::PatternPtr>(param).get(), INFERRED);
        }
        else {
            auto& regular_param = get<expr::Closure::RegularParam>(param);
            regular_param.ID = next();
            addVar(regular_param.expr->stringify(), regular_param.ID);
        }

        if (def) std::visit(*this, def->variant());
    };


    ScopeGuard sg{this};



    for (const auto& [param, type, def] : std::views::zip(c->pos_params, c->type.pos_params, c->pos_defaults))
        process(param, type, def);

    for (const auto& [param, type, def] : std::views::zip(c->params, c->type.params, c->defaults))
        process(param, type, def);

    for (const auto& [param, type, def] : std::views::zip(c->kw_params, c->type.kw_params, c->kw_defaults))
        process(param, type, def);

    std::visit(*this, expr::Type{c->type.ret}.variant());
    std::visit(*this, c->body->variant());
}



void SemanticalAnalysis::operator()(expr::Call *call) {
    if (auto id = findVariable(call->stringify())) {
        call->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    std::visit(*this, call->func->variant());

    for (const auto& [_, named_arg] : call->named_args)
        std::visit(*this, named_arg->variant());


    for (const auto& arg : call->args)
        std::visit(*this, arg->variant());
}



void SemanticalAnalysis::operator()(expr::List *list) {
    // this should never be true
    // since assigning to a list is basically an unpackment
    if (auto id = findVariable(list->stringify())) {
        list->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    for (const auto& e : list->elements)
        std::visit(*this, e->variant());
}



void SemanticalAnalysis::operator()(expr::Map *map) {
    if (auto id = findVariable(map->stringify())) {
        map->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    for (const auto& [key, value] : map->items)
        std::visit(*this, key->variant()), std::visit(*this, value->variant());
}



void SemanticalAnalysis::operator()(expr::Tuple *tuple) {
    if (auto id = findVariable(tuple->stringify())) {
        tuple->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    for (const auto& e : tuple->elts)
        std::visit(*this, e->variant());
}



void SemanticalAnalysis::operator()(expr::ListComp *comp) {
    if (auto id = findVariable(comp->stringify())) {
        comp->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    ScopeGuard sg{this};

    if (comp->kind) std::visit(*this, comp->kind->variant());

    // the extra argument `{}` acts as a tag for static dispatch
    // is means "introduce new names instead of acting as assignment"
    if (comp->var) checkPattern(comp->var.get(), {});
    else addVar("_", std::to_underlying(ReservedIDs::UNNAMED)); // implicit loop var

    if (comp->guard) std::visit(*this, comp->guard->variant());


    const auto was_in_loop = in_loop;
    in_loop = true;
    std::visit(*this, comp->body->variant());
    in_loop = was_in_loop;
}



void SemanticalAnalysis::operator()(expr::MapComp *comp) {
    if (auto id = findVariable(comp->stringify())) {
        comp->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }


    ScopeGuard sg{this};

    if (comp->kind) std::visit(*this, comp->kind->variant());

    // the extra argument `{}` acts as a tag for static dispatch
    // is means "introduce new names instead of acting as assignment"
    if (comp->var) checkPattern(comp->var.get(), {});

    if (comp->guard) std::visit(*this, comp->guard->variant());


    const auto was_in_loop = in_loop;
    in_loop = true;

    {
        ScopeGuard first_body{this};
        std::visit(*this, comp->body1->variant());
    }

    {
        ScopeGuard first_body{this};
        std::visit(*this, comp->body2->variant());
    }

    in_loop = was_in_loop;
}



void SemanticalAnalysis::operator()(expr::Expansion *e) {
    if (auto id = findVariable(e->stringify())) {
        e->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    std::visit(*this, e->pack->variant());
}



void SemanticalAnalysis::operator()(expr::UnaryFold *fold) {
    if (auto id = findVariable(fold->stringify())) {
        fold->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    std::visit(*this, fold->pack->variant());
}



void SemanticalAnalysis::operator()(expr::SeparatedUnaryFold *fold) {
    if (auto id = findVariable(fold->stringify())) {
        fold->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    std::visit(*this, fold->lhs->variant());
    std::visit(*this, fold->rhs->variant());
}



void SemanticalAnalysis::operator()(expr::BinaryFold *fold) {
    if (auto id = findVariable(fold->stringify())) {
        fold->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    std::visit(*this, fold->pack->variant());
    std::visit(*this, fold->init->variant());

    if (fold->sep) std::visit(*this, fold->sep->variant());
}



void SemanticalAnalysis::operator()(expr::Class *cls) {
    if (auto id = findVariable(cls->stringify())) {
        cls->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    ScopeGuard sg{this};
    addVar("self", next());

     // needed for methods to access member variables
    for (auto& [name, _, __] : cls->fields) {
        name.var_ID = next();
        addVar(name.name, name.var_ID);
    }



    for (size_t i{}; const auto& [_, type, expr] : cls->fields) {
        ScopeGuard sg{this};

        // members declared before this one win over later ones with the same name
        for (const auto& [name, _, __] : cls->fields | std::views::take(i++))
            addVar(name.name, name.var_ID);

        std::visit(*this, expr::Type{type}.variant());
        std::visit(*this, expr->variant());
    }
}



void SemanticalAnalysis::operator()(expr::Union *onion) {
    if (auto id = findVariable(onion->stringify())) {
        onion->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    ScopeGuard sg{this};

    for (auto& type : onion->types) {
        if (const auto id = findVariable(type->text()); id)
            type->ID = *id;

        else std::visit(*this, expr::Type{type}.variant());
    }
}


void SemanticalAnalysis::operator()(expr::Enum *enumeration) {
    if (auto id = findVariable(enumeration->stringify())) {
        enumeration->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }


    ScopeGuard sg{this};

    // const util::Overload visitor{
    //     [this] (expr::Enum::Value& var) { var.ID = next(); },
    //     [this] (expr::Enum::Type & var) {
    //         var.ID = next();
    //         for (const auto& type : var.types) visitType(type);
    //     },
    // };


    for (auto& variant : enumeration->variants) {
        variant.ID = next();
        addVar(variant.name, variant.ID);
    }

    for (auto& variant : enumeration->variants) {

        // choose one style and stick with it :/
        // for (const auto& type : variant.types) visitType(type);
        std::ranges::for_each(variant.members, [this] (const auto& m) { return visitType(m.type); });
        // std::ranges::for_each(variant.types, std::bind_front(&SemanticalAnalysis::visitType, this));
    }



    addVar("self", next());
    for (auto& [name, _, __] : enumeration->fields) {
        name.var_ID = next();
        addVar(name.name, name.var_ID);
    }

    for (size_t i{}; const auto& [_, type, expr] : enumeration->fields) {
        ScopeGuard sg{this};

        // members declared before this one win over later ones with the same name
        for (const auto& [name, _, __] : enumeration->fields | std::views::take(i++))
            addVar(name.name, name.var_ID);

        std::visit(*this, expr::Type{type}.variant());
        std::visit(*this, expr->variant());
    }
}



void SemanticalAnalysis::operator()(expr::Match *match) {
    if (auto id = findVariable(match->stringify())) {
        match->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    ScopeGuard sg{this};

    std::visit(*this, match->expr->variant());


    for (const auto& kase : match->cases) {
        ScopeGuard sg{this};

        checkPattern(kase.pattern.get(), {});

        if (kase.guard) std::visit(*this, kase.guard->variant());

        std::visit(*this, kase.body->variant());
    }
}



void SemanticalAnalysis::operator()(expr::Loop *loop) {
    if (auto id = findVariable(loop->stringify())) {
        loop->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    ScopeGuard sg{this};

    if (loop->kind) std::visit(*this, loop->kind->variant());

    // the extra argument `{}` acts as a tag for static dispatch
    // is means "introduce new names instead of acting as assignment"
    if (loop->var) checkPattern(loop->var.get(), {});
    else addVar("_", std::to_underlying(ReservedIDs::UNNAMED)); // implicit loop var


    const auto was_in_loop = in_loop;
    in_loop = true;
    std::visit(*this, loop->body->variant());
    in_loop = was_in_loop;

    if (loop->els) std::visit(*this, loop->els->variant());
}



void SemanticalAnalysis::operator()(expr::Break *br) {
    if (auto id = findVariable(br->stringify())) {
        br->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    if (not in_loop) util::error("Can't use `break` outside a loop: " + br->stringify());

    std::visit(*this, br->expr->variant());
}



void SemanticalAnalysis::operator()(expr::Continue *cont) {
    if (auto id = findVariable(cont->stringify())) {
        cont->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    if (not in_loop) util::error("Can't use `continue` outside a loop: " + cont->stringify());

    if (cont->expr) std::visit(*this, cont->expr->variant());
}



void SemanticalAnalysis::operator()(const expr::Access *acc) {
    std::visit(*this, acc->var->variant());

    // if (auto id = findVariable(acc->var->stringify())) acc->var->ID = *id;
    // else util::error("Name `" + acc->var->stringify() + "` not found in access expression: " + acc->stringify());

    // can't check the accessee
    // since the type of the accessor is not know until runtime
    // so..we just allow it (which is fine since it doesn't fall under lexical scoping)
    // checkName(acc->name);
}



void SemanticalAnalysis::operator()(expr::Cascade *cas) {
    if (auto id = findVariable(cas->stringify())) {
        cas->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    ScopeGuard sg{this};

    for (const auto& e : cas->lines)
        std::visit(*this, e->variant());
}



void SemanticalAnalysis::operator()(expr::Import *import) {
    if (auto id = findVariable(import->stringify())) {
        import->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    // Zen of Pie
    if (import->path == "self") return;


    const auto path = auto{import->path}.replace_extension(".pie").string();
    const auto src = util::readFile(path);
    util::sources.insert({path, src});
    const token::Tokens tokens = lex::lex(std::move(src), true, std::move(path));
    if (tokens.empty()) util::error("Can't import an empty file!");

    parse::Parser p{std::move(tokens), import->path};

    auto exprs = p.parse();

    indeces.push_back(variable_index);
    SemanticalAnalysis v{variable_index};

    for (const auto& expr : exprs)
        std::visit(v, std::move(expr)->variant());


    // for (const auto& [ns, space] : v.global_spaces) {
    //     for (const auto& [name, id] : space->members) {
    //         namespaces[ns][name] = id;
    //     }
    // }


    // addNamespaces(current_space.empty() ? global_spaces : current_space.back()->children, v.global_spaces);

    addNamespaces(env.back().first.spaces, v.env.front().first.spaces);


    variable_index = v.variable_index;
}



void SemanticalAnalysis::operator()(expr::Namespace *n) {
    if (auto id = findVariable(n->stringify())) {
        n->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    // ScopeGuard sg{this};
    addSpace(n->name);

    for (const auto& expr : n->space)
        std::visit(*this, expr->variant());



    // const auto ns = getNamespaceAt(space_dir, global_spaces);

    for (auto& [name, id] : env.back().first.vars) {
        current_space.back()->members[std::move(name)] = id;
    }

    popSpace();
}



void SemanticalAnalysis::operator()(expr::UseFix *use) {
    if (auto id = findVariable(use->stringify())) {
        use->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    // util::error();
}



void SemanticalAnalysis::operator()(expr::UseSpace *use) {
    if (auto id = findVariable(use->stringify())) {
        use->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }


    auto ns = findSpace(use->spaces, use->global);
    if (not ns) util::error();

    // for (const auto& [var, id] : namespaces[fullName(space)])
    for (const auto& [var, id] : ns->members) {
        addVar(var, id);
        use->last_item_id = id;
    }


    for (const auto& [name, id] : ns->members) {
        env.back().first.vars[name] = id;
    }


    for (const auto& [name, space] : ns->children){
        if (not env.back().first.spaces.contains(name)) {
            env.back().first.spaces[name] = space;
        }
        else for (const auto& [member_name, member_id] : space->members) {
            env.back().first.spaces[name]->members[member_name] = member_id;
        }

        if (env.back().second == EnvTag::SPACE) {
            if (not current_space.back()->children.contains(name)) {
                current_space.back()->children[name] = space;
            }
            else for (const auto& [member_name, member_id] : space->members) {
                current_space.back()->children[name]->members[member_name] = member_id;
            }
        }
    }
}



void SemanticalAnalysis::operator()(expr::Use *use) {
    if (auto id = findVariable(use->stringify())) {
        use->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }


    const auto space = findSpace(use->spaces, use->global);
    if (not space) util::error();

    // for (const auto& [var, id] : namespaces[fullName(space)]) {
    for (const auto& [var, id] : space->members) {
        if (var == use->expr->stringify()) {
            use->expr->var_ID = id;
            addVar(var, id);
            return;
        }
    }

    util::error<except::NameLookup>("Name " + use->expr->stringify() + " not found in space " + stringify(use->spaces));
}



void SemanticalAnalysis::operator()(expr::SpaceAccess *acc) {
    const auto space = findSpace(acc->spaces, acc->global);


    const auto member = acc->expr->stringify();
    if (not space) { // global access
        const auto& globals = env.front().first.vars;
        if (const auto it = globals.find(member); it != globals.end()) {
            acc->expr->var_ID = it->second;
            return;
        }
        util::error<except::NameLookup>("Name `" + member + "` not found in the global scope");
    }


    // for (const auto& [var, id] : namespaces[fullName(space)]) {
    for (const auto& [var, id] : space->members) {
        if (var == member) {
            acc->expr->var_ID = id;
            return;
        }
    }

    util::error<except::NameLookup>("Member `" + member + "` not found in space " + stringify(acc->spaces));
}



void SemanticalAnalysis::operator()(expr::Grouping *group) {
    if (auto id = findVariable(group->stringify())) {
        group->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    std::visit(*this, group->expr->variant());
}


void SemanticalAnalysis::operator()(expr::OpRef *ref) {
    std::visit(*this, ref->closure->variant());
}


void SemanticalAnalysis::operator()(expr::UnaryOp *up) {
    if (auto id = findVariable(up->stringify())) {
        up->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    std::visit(*this, up->expr->variant());
}



void SemanticalAnalysis::operator()(expr::BinOp *bp) {
    if (auto id = findVariable(bp->stringify())) {
        bp->var_ID = *id;

        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    std::visit(*this, bp->lhs->variant());
    std::visit(*this, bp->rhs->variant());
}



void SemanticalAnalysis::operator()(expr::PostOp   *pp) {
    if (auto id = findVariable(pp->stringify())) {
        pp->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    std::visit(*this, pp->expr->variant());
}



void SemanticalAnalysis::operator()(expr::CircumOp *cp) {
    if (auto id = findVariable(cp->stringify())) {
        cp->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    std::visit(*this, cp->expr->variant());
}



void SemanticalAnalysis::operator()(expr::OpCall *oc) {
    if (auto id = findVariable(oc->stringify())) {
        oc->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    for (const auto& expr : oc->exprs)
        std::visit(*this, expr->variant());
}



void SemanticalAnalysis::visitType(const type::TypePtr& type) {
    if (auto expr_type = type::isExpr(type)) {
        // leave em empty for now...
        if      ([[maybe_unused]] const auto n = dynamic_cast<const expr::Num*>(expr_type->t.get()));
        else if ([[maybe_unused]] const auto b = dynamic_cast<const expr::Bool*>(expr_type->t.get()));
        else if ([[maybe_unused]] const auto s = dynamic_cast<const expr::String*>(expr_type->t.get()));

        else if (const auto id = findVariable(type->text()); id) {
            expr_type->ID = *id;
            expr_type->t->var_ID = *id;
        }
        else if (auto unio = dynamic_cast<expr::Union*>(expr_type->t.get())) {
            for (auto& type : unio->types) {
                if (const auto id = findVariable(type->text()); id) type->ID = *id;
                else visitType(type);
                // else std::visit(*this, type->variant());
            }
        }

        std::visit(*this, expr_type->t->variant());
        // else util::error<except::NameLookup>("Type `" + type->text() + "` not found!");
    }
    else if (const auto func = type::isFunction(type)) {
        for (const auto& param_type : func->pos_params) visitType(param_type);
        for (const auto& param_type : func->params) visitType(param_type);
        for (const auto& param_type : func->kw_params) visitType(param_type);
        visitType(func->ret);
    }
    else if(const auto var = type::isList(type)) {
        visitType(var->type);
    }
    else if(const auto var = type::isTuple(type)) {
        for (const auto& type : var->types) visitType(type);
    }
    else if(const auto var = type::isMap(type)) {
        visitType(var->key_type);
        visitType(var->val_type);
    }
    else if(const auto var = type::isVariadic(type)) {
        visitType(var->type);
    }
    else if(const auto var = type::isBuiltin(type); var) {
        if (const auto id = findVariable(var->t); id) {
            var->ID = *id;
        }
    }
}


void SemanticalAnalysis::operator()(expr::Hole *hole) {
    std::visit(*this, hole->expr->variant());
    hole->var_ID = hole->expr->var_ID;
}


void SemanticalAnalysis::operator()(expr::Syntax *syn) {
    if (auto id = findVariable(syn->stringify())) {
        syn->var_ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    ScopeGuard sg{this};
    inside_syntax = true;
    std::visit(*this, syn->expr->variant());
    inside_syntax = false;
}



void SemanticalAnalysis::operator()(expr::Type *type) {
    if (auto id = findVariable(type->stringify())) {
        type->var_ID = *id;
        type->type->ID = *id;
        if (*id != std::to_underlying(ReservedIDs::DYNAMIC)) return;
    }

    visitType(type->type);
}



void SemanticalAnalysis::addSpace(const std::string& name) {
    std::shared_ptr<NameSpace> ns;

    if (env.back().second == EnvTag::SPACE) {
        if (current_space.back()->children.contains(name)) {
            ns = current_space.back()->children[name];
        }
        else {
            ns = current_space.back()->children[name] = env.back().first.spaces[name] = std::make_shared<NameSpace>(name);
        }
    }
    else {
        if (env.back().first.spaces.contains(name)) {
            ns = env.back().first.spaces[name];
        }
        else {
            ns = env.back().first.spaces[name] = std::make_shared<NameSpace>(name);
        }
    }


    current_space.push_back(ns.get());
    scope(ns);
}



void SemanticalAnalysis::popSpace() {
    // if (env[env.size() - 2].second == EnvTag::SPACE) {
    //     for (auto& [name, space] : env.back().first.spaces) {

    //     }
    // }

    unscope();
    current_space.pop_back();
}



NameSpace* SemanticalAnalysis::matchChain(const std::vector<std::string>& names, NameSpace *space) {
    if (names.empty()) return nullptr;
    if (names[0] != space->name) return nullptr;


    for (const auto& name : names | std::views::drop(1)) {
        for (const auto& [child_name, child] : space->children) {
            // if the space is found
            // move the current down the chain to look for the nested name
            if (name == child_name) {
                space = child.get();
                goto keep_going;
            }
        }
        return nullptr;

        keep_going:
    }

    return space;
}



// ideally, should be called findSpaces!
NameSpace* SemanticalAnalysis::findSpace(const std::vector<std::string>& names, const bool global_search_only, const std::source_location& loc) {
    if (names.empty()) return nullptr;

    if (not global_search_only) {
        for (const auto space : std::views::reverse(current_space)) {
            if (const auto s = matchChain(names, space)) return s;

            for (const auto& [_, child] : space->children)
                if (const auto s = matchChain(names, child.get())) return s;
        }
    }


    for (const auto& [_, ns] : env.front().first.spaces) {
        if (const auto s = matchChain(names, ns.get()))
            return s;
    }



    util::error<except::NameLookup>("Space `" + stringify(names) + "` not found!", loc);
}



void SemanticalAnalysis::addVar(std::string name, const size_t index) {
    env.back().first.vars[std::move(name)] = index;

    // if (space_dir.empty()) 
    // else {
    //     const auto space = getNamespaceAt(space_dir, global_spaces);
    //     namespaces[fullName(space)][std::move(name)] = index;
    // }
}



std::optional<size_t> SemanticalAnalysis::findVarInSpace(const std::string& name) const {

    for (const auto space : std::views::reverse(current_space)) {

        if (space->members.contains(name))
            return space->members.at(name);

        // for (const auto& child : space->children) {
        //     const auto fullname = fullName(child.get());
        //     if (namespaces.at(fullname).contains(name))
        //         return namespaces.at(fullname).at(name);
        // }
    }

    return {};
}



void SemanticalAnalysis::addNamespaces(
    std::unordered_map<std::string, std::shared_ptr<NameSpace>>& spaces,
    const std::unordered_map<std::string, std::shared_ptr<NameSpace>>& new_spaces
) {
    for (const auto& [new_space_name, new_space] : new_spaces) {
        if (spaces.contains(new_space_name)) {
            for (const auto& [name, id] : new_space->members) {
                spaces[new_space_name]->members[name] = id;
            }

            addNamespaces(spaces[new_space_name]->children, new_space->children);
        }
        // in this case, just push the new space with all its children
        else {
            spaces[new_space_name] = new_space;
        }
    }


    if (env.back().second == EnvTag::SPACE) {
        for (const auto& [new_space_name, new_space] : new_spaces) {
            if (current_space.back()->children.contains(new_space_name)) {
                for (const auto& [name, id] : new_space->children[new_space_name]->members) {
                    current_space.back()->members[name] = id;
                }
            }
            else {
                current_space.back()->children[new_space_name] = new_space;
            }
        }
    }
}



[[nodiscard]] std::optional<size_t> SemanticalAnalysis::findVariable(const std::string& name) const {
    if (name.empty()) return {}; // no reason to search

    if (not current_space.empty()) {
        if (const auto id = findVarInSpace(name); id) return id;
    }


    // previously, the order of traversal didn't matter
    // since once the name was found, that was enough proof that it was lexically available
    // now we need to assign IDs, which means a reverse traversal is needed
    for (const auto& e : std::views::reverse(env))
        if (e.first.vars.contains(name)) return e.first.vars.at(name);


    // either link up against the original name, or dynamically look for it later
    if (inside_syntax) return std::to_underlying(ReservedIDs::DYNAMIC);

    return {};
}


[[nodiscard]] std::optional<size_t> SemanticalAnalysis::findConstant(const std::string& str) const {
    if (constants.contains(str)) return constants.at(str).first;

    return {};
}


[[nodiscard]] std::unordered_map<ssize_t, const value::Value> SemanticalAnalysis::extractConstantMap() const {
    std::unordered_map<ssize_t, const value::Value> consts;

    for (const auto& [_, idXval] : constants) {
        const auto& [id, val] = idXval;
        consts.insert({id, val});
    }

    return consts;
}


void SemanticalAnalysis::scope() {
    env.push_back({{}, EnvTag::SCOPE});
}



void SemanticalAnalysis::scope(const std::shared_ptr<NameSpace>& space) {
    env.push_back({{}, EnvTag::SPACE});

    env.back().first.spaces[space->name] = space;
}



void SemanticalAnalysis::unscope() { env.pop_back(); }

} // namespace analysis
} // namespace pie
