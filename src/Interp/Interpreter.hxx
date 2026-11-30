#pragma once

#include <functional>
#include <limits>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <variant>
#include <vector>
#include <unordered_map>
#include <ranges>
#include <algorithm>
#include <iterator>
#include <optional>
#include <utility>
#include <memory>
#include <filesystem>
#include <concepts>


#include <cctype>
#include <cassert>
#include <dlfcn.h>

#include <stdx/tuple.hpp>

#if not WEB_PIE
#include <ffi.h>
#include "FFI.hxx"
#endif


#include "../Declarations.hxx"
#include "../Utils/utils.hxx"
#include "../Utils/Overload.hxx"
#include "../Diagnostic/Exceptions.hxx"
#include "../Diagnostic/Sources.hxx"
#include "../Lex/Token.hxx"
#include "../Lex/Lexer.hxx"
#include "../Analysis/SemanticalAnalysis.hxx"
#include "../Builtins/Builtins.hxx"
#include "../Expr/Expr.hxx"
#include "../Parser/Parser.hxx"
#include "../Value/Value.hxx"
#include "../Type/Type.hxx"
#include "../Builtins/ConstexprLookup.hxx"
#include "../Builtins/BuiltinFunctions.hxx"
#include "TreeMaker.hxx"
#include "../Http/Http.hxx"


#define LAZY(expr) [&] { return expr; }


namespace pie {

namespace interp {

struct NameSpace {
    std::string name;
    std::unordered_map<
        ssize_t,
        std::tuple<
            value::SpaceRef,
            value::ValuePtr,
            type::TypePtr
        >
    > members;
    Operators prefix_op_env;
    Operators op_env;

    std::unordered_map<std::string, std::shared_ptr<NameSpace>> children;
};



class Visitor {

    const std::filesystem::path root;
    const std::span<std::string_view> argv;


    // maintain invariant: these two vectors MUST be the same size!
    std::vector<std::shared_ptr<value::Env>> env;
    std::vector<std::vector<std::pair<expr::ExprPtr, std::shared_ptr<value::Env>>>> deferred;

    std::unordered_map<std::string, std::shared_ptr<NameSpace>> global_spaces;

    // non-owning pointers
    std::vector<NameSpace*> current_space;

    // _this_ (or self) context
    // storing type info so I can whether it's an enum or not...
    // std::vector<std::pair<type::TypePtr, value::Members*>> selves{};
    std::vector<expr::Closure::This> selves{};

    std::vector<expr::ExprPtr> spliced_code;


    // loop context
    ssize_t loop_counter{};
    bool broken{}, continued{};


    std::vector<size_t> import_indices;

    util::SourceSpan curr_span{};

public:

    void setCurrentSpan(util::SourceSpan span) { curr_span = std::move(span); }
    const util::SourceSpan& getCurrentSpan() const { return curr_span; }


    Visitor(std::vector<size_t> indices, std::filesystem::path r, std::span<std::string_view> arg_vec) noexcept :
    root{r.parent_path()},
    argv{arg_vec},
    env{{std::make_shared<value::Env>()}},
    deferred{{}},
    import_indices{std::move(indices)}
    {
        addBuiltinGlobals(0);
    }


    ~Visitor() try
    {
        // no need to mess with captured envs since this is global scope
        for (const auto& [expr, env] : deferred[0] | std::views::reverse) {
            ScopeGuard sg{this, env->env};
            sg.addPrefixOps(env->prefix_op_env);
            sg.addOps(env->nonpre_op_env);
            std::visit(*this, expr->variant());
        }
    }
    catch (...) {
        std::println(std::cerr, "An exception was thrown when evaluating expression inside `__builtin_defer()`. Aborting!");
        // program was exiting anyways
        // just the last couple deferred probably didn't run
        // but if a module failed to run it's deferred
        // maybe `exit` is waranted since we don't know if
        // the module has completed normally or not
        exit(3);
    }

    // void addOperators(Operators os) {
    //     // ops.insert(os.begin(), os.end());
    //     // ops.merge(std::move(os));

    //     for (auto& [name, fix] : os) {
    //         if (ops.contains(name)) {
    //             for (auto& func : fix->funcs) {
    //                 ops.at(name)->funcs.push_back(std::move(func));
    //             }
    //         }
    //         else ops[std::move(name)] = std::move(fix);
    //     }
    // }

private:

    bool prefixOpsContain(const std::string& op) const {
        // no need to reverse in this case
        for (const auto& e : env) {
            if (e->prefix_op_env.contains(op)) return true;
        }

        return false;
    }



    bool opsContain(const std::string& op) const {
        // no need to reverse in this case
        for (const auto& e : env) {
            if (e->nonpre_op_env.contains(op)) return true;
        }

        return false;
    }


    const std::shared_ptr<expr::Fix>& findPrefixOp(const std::string& op, const std::source_location& loc = std::source_location::current()) const {
        for (const auto& e : std::views::reverse(env)) {
            if (e->prefix_op_env.contains(op)) return e->prefix_op_env.at(op);
        }

        // util::error("Operator `" + op + "` not found!");
        util::error(loc);
    }


    const std::shared_ptr<expr::Fix>& findOp(const std::string& op, const std::source_location& loc = std::source_location::current()) const {
        for (const auto& e : std::views::reverse(env)) {
            if (e->nonpre_op_env.contains(op)) return e->nonpre_op_env.at(op);
        }

        // util::error("Operator `" + op + "` not found!");
        util::error(loc);
    }




public:

    struct ValueType {
        value::Value value;
        type::TypePtr type;

        ValueType(value::Value value, type::TypePtr type) noexcept
        : value{std::move(value)}, type{std::move(type)} {}

        // ValueType(value::Value value) noexcept
        // : value{std::move(value)}, type{typeOf(value)} {}

        // operator value::Value() { return value; }
    };


    // value::Value evalExpr(const expr::ExprPtr& expr) { 
    //     return std::visit(*this, expr->variant());
    // }



    // to delay stringifying until needed.
    // avoid slow recursive virtual calls and string allocations
    static auto liftName(const expr::Expr* expr) { return [expr] { return expr->stringify(); }; }


    ValueType operator()(const expr::Num *n) {
        if (const auto& var = getVar(n->var_ID, liftName(n)); var) return *var;


        // have to do an if rather than ternary so the return value isn't always coerced into doubles
        if (n->num.find('.') != std::string::npos) return {std::stod(n->num), type::builtins::Double()};
        else return {BigInt{n->num}, type::builtins::Int()};
    }


    ValueType operator()(const expr::Bool *b) {
        if (const auto& var = getVar(b->var_ID, liftName(b)); var) return *var;

        return {b->boolean, type::builtins::Bool()};
    }


    ValueType operator()(const expr::String *s) {
        if (const auto& var = getVar(s->var_ID, liftName(s)); var) return *var;

        return {s->str, type::builtins::String()};
    }


    ValueType operator()(const expr::FString *fs) {
        if (const auto& var = getVar(fs->var_ID, liftName(fs)); var) return *var;

        std::string s;

        for (size_t i{}, e{}; i < fs->str.size() or e < fs->exprs.size(); ++i) {
            for (; e < fs->exprs.size() and fs->exprs[e].first == i; ++e) {
                s += stringify(std::visit(*this, fs->exprs[e].second->variant()).value, 2);
            }

            if (i < fs->str.size()) s.push_back(fs->str[i]);
        }

        return {s, type::builtins::String()};
    }


    std::optional<ValueType> checkMemberInThisObject(const std::string& name) const {
        if (selves.empty()) return {};

        for (const auto& self : std::views::reverse(selves)) {
            if (std::holds_alternative<value::Object>(self)) {
                for (const auto& [member, type, value] : get<value::Object>(self).second->members) {
                    if (member.name == name) return {{*value, type}};
                }
            }
            else {
                const auto& obj = get<value::EnumObject>(self);
                for (const auto& [member, type, value] : obj.members->members) {
                    if (member.name == name) return {{*value, type}};
                }


                const auto *type = type::isEnumVariant(obj.type);
                for (const auto& variant : type->siblings) {
                    if (type::isEnumVariant(variant)->name == name) return {{variant, type::builtins::Type()}};
                }
            }
        }

        return {};
    }

    std::optional<ValueType> checkMemberInThisObject(const ssize_t ID) const {
        if (selves.empty()) return {};

        for (const auto& self : std::views::reverse(selves)) {
            if (std::holds_alternative<value::Object>(self)) {
                for (const auto& [member, type, value] : get<value::Object>(self).second->members) {
                    if (member.var_ID == ID) return {{*value, type}};
                }
            }
            else {
                const auto& obj = get<value::EnumObject>(self);
                for (const auto& [member, type, value] : obj.members->members) {
                    if (member.var_ID == ID) return {{*value, type}};
                }


                const auto *type = type::isEnumVariant(obj.type);
                for (const auto& variant : type->siblings) {
                    if (variant->ID == ID) return {{variant, type::builtins::Type()}};
                }
            }
        }

        return {};
    }


    ValueType changeThis(const std::string& name, const value::Value& val) {
        if (selves.empty()) util::error();

        for (const auto& self : std::views::reverse(selves)){
            const auto& members =
                std::holds_alternative<value::Object>(self) ?
                get<value::Object>(self).second->members
                :
                get<value::EnumObject>(self).members->members;

            for (auto& [member, type, value] : members) {
                if (member.name == name) {
                    *value = val;
                    return {val, type};
                }
            }
        }

        // util::error("Name '" + name + "' not found in object: " + stringify(selves.back()));
        util::error();
    }

    // ValueType fetchRef(const expr::Name *n) {
    //     for (const auto& e : std::views::reverse(env)) {
    //         if (e->env.contains(n->var_ID)) {
    //             const auto& [named_ref, value_ptr, type_ptr] = e->env.at(n->var_ID);
    //             const auto& [_, space] = named_ref;

    //             if (not space or not space->members.contains(n->var_ID)) 
    //                 util::error();

    //             const auto& member = space->members[n->var_ID];
    //             return {*get<value::ValuePtr>(member), get<type::TypePtr>(member)};
    //         }
    //     }


    //     util::error();
    // }

    NameSpace* refSpace(const size_t ID) const {
        const auto spaceOf = [ID](const value::Environment& e) {
            const auto& [named_ref, _, __] = e.at(ID);
            if (not named_ref.isRef() or not named_ref.space->members.contains(ID)) util::error();
            return named_ref.space;
        };

        for (size_t i = env.size(); i-- > 0; ) {
            if (env[i]->env.contains(ID)) return spaceOf(env[i]->env);
            if (env[i]->tag == value::EnvTag::FUNC) break;
        }

        if (env.front()->env.contains(ID)) return spaceOf(env.front()->env);

        util::error();
    }

    ValueType fetchRef(const expr::Name *n) {
        const auto& member = refSpace(n->var_ID)->members[n->var_ID];
        return {*get<value::ValuePtr>(member), get<type::TypePtr>(member)};
    }


    ValueType operator()(const expr::Name *n) {
        if (const auto& var = getVar(n->var_ID, liftName(n)); var) {
            if (isRef(n->var_ID)) return fetchRef(n);

            return *var;
        }

        if (const auto var = checkMemberInThisObject(n->name); var) return *var;

        // TODO: FIX THIS!!
        // should be fine!
        if (n->name == "self" and not selves.empty()) {
            if (std::holds_alternative<value::Object>(selves.back())) {
                const auto& obj = get<value::Object>(selves.back());
                return {
                    obj,
                    obj.first
                };
            }
            else {
                const auto& enum_obj = get<value::EnumObject>(selves.back());
                return {
                    enum_obj,
                    enum_obj.type
                };
            }
        }


        #ifdef PIE_DEBUG
            util::error("Name `" + n->name + "`, with ID [" + std::to_string(n->var_ID) + "] is not defined!");
        #else
            util::error("Name `" + n->name + "` is not defined!");
        #endif
    }


    ValueType operator()(const expr::Expansion *exp) { util::error("Can only expand in function calls or fold expressions: `" + exp->stringify() + "`"); }


    ValueType operator()(const expr::List *list) {
        if (const auto& var = getVar(list->var_ID, liftName(list)); var) return *var;

        std::vector<value::Value> values;

        for (auto& elt : list->elements) {
            // pack expansion
            if (auto exp = expr::is<expr::Expansion>(elt.get())) {
                auto pack = std::visit(*this, std::move(exp)->pack->variant()).value;

                if (not std::holds_alternative<value::Pack>(pack))
                    util::error(
                        "Expansion applied on a non-pack variable `" + elt->stringify() +
                        "\nWhich evaluated to: " + stringify(pack)
                    );



                for (const auto& v : get<value::Pack>(pack)->values) values.push_back(v);
            }
            else values.push_back(std::visit(*this, std::move(elt)->variant()).value);
        }


        auto list_value = value::makeList(std::move(values));
        auto type = typeOf(list_value);

        return {std::move(list_value), std::move(type)};
    }


    ValueType operator()(const expr::Tuple *tuple) {
        if (const auto& var = getVar(tuple->var_ID, liftName(tuple)); var) return *var;

        std::vector<value::Value> values;

        for (auto& elt : tuple->elts) {
            // pack expansion
            if (auto exp = expr::is<expr::Expansion>(elt.get())) {
                auto pack = std::visit(*this, std::move(exp)->pack->variant()).value;

                if (not std::holds_alternative<value::Pack>(pack))
                    util::error(
                        "Expansion applied on a non-pack variable `" + elt->stringify() +
                        "\nWhich evaluated to: " + stringify(pack)
                    );



                for (const auto& v : get<value::Pack>(pack)->values) values.push_back(v);
            }
            else values.push_back(std::visit(*this, std::move(elt)->variant()).value);
        }


        auto tuple_value = value::makeTuple(std::move(values));
        auto type = typeOf(tuple_value);

        return {std::move(tuple_value), std::move(type)};
    }


    ValueType operator()(const expr::Map *map) {
        value::Map map_value{std::make_shared<value::Items>()};

        for (auto [key, expr] : map->items) {
            // evaluating key here first instead of inside the call to .insert_or_assign()
            // because functions arguments are indeterminantly evaluated
            // and I want the evaluation order to be l2r in case of side-effects

            auto key_value = std::visit(*this, std::move(key)->variant()).value;
            map_value.items->map.insert_or_assign(
                std::move(key_value),
                std::visit(*this, std::move(expr)->variant()).value
            );
        }

        auto type = typeOf(map_value);
        return {std::move(map_value), std::move(type)};
    }


    value::Value typeCheck(const value::Value& value, const type::TypePtr& type, std::string err_msg = "", const std::source_location& location = std::source_location::current()) {
        const auto value_type = typeOf(value);
        if (err_msg.empty()) err_msg = "Expected type '" + type->text() + "', got type '" + value_type->text() + '\'';

        if (not type->typeCheck(this, value, value_type)) util::error<except::TypeMismatch>(err_msg, location);

        if (const auto *cls = type::isClass(type)) {
            auto obj = get<value::Object>(value);
            // copy so I don't erase original object members
            obj.second = std::make_shared<value::Members>(obj.second->members);

            std::erase_if(
                obj.second->members,
                [cls] (const auto& member) {
                    const auto& [name, _, __] = member;

                    return std::ranges::find_if(cls->cls->blueprint->fields, [&name](const auto& field) {
                        return get<expr::Name>(field).name == name.name;
                    }) == cls->cls->blueprint->fields.cend();
                }
            );
            obj.first = type;

            return obj;
        }

        if (const auto *prod = type::isTuple(type)) {
            auto tup = get<value::Tuple>(value);

            // for (; tup.elts->values.size() > prod->types.size(); tup.elts->values.pop_back());
            while (tup.elts->values.size() > prod->types.size()) tup.elts->values.pop_back();

            return tup;
        }

        if (const auto uni = type::isUnion(type)) {
            if (auto nested_type = uni->whichType(this, value, value_type)) {
                // recursivly find the deepest type in the union
                return typeCheck(value, *nested_type);
            }
        }

        return value;
    }


    static std::string stringifyParam(const expr::Closure::Param& param) {
        if (std::holds_alternative<expr::Closure::RegularParam>(param)) {
            return get<expr::Closure::RegularParam>(param).expr->stringify();
        }
        else {
            return expr::unpack::stringifyPattern(get<expr::unpack::PatternPtr>(param).get());
        }
    }


    void bindParam(const expr::Closure::Param& parameter, ValueType valuetype, value::Environment& args_env) {
        if (std::holds_alternative<expr::Closure::RegularParam>(parameter)) {
            auto& param = get<expr::Closure::RegularParam>(parameter);

            // if (param.is_syntax) {
            //     // args_env[param.ID] = {
            //     //     {param.expr->stringify()},
            //     //     std::make_shared<value::Value>(valuetype.value),
            //     //     valuetype.type
            //     // };
            //     // return
            // }

            args_env[param.ID] = {
                {param.expr->stringify()},
                std::make_shared<value::Value>(valuetype.value),
                valuetype.type
            };
        }
        else {
            constexpr auto INFERRED = true;
            auto& pattern = get<expr::unpack::PatternPtr>(parameter);
            ScopeGuard sg{this};
            bindPattern<INFERRED>(LAZY(expr::unpack::stringifyPattern(pattern.get())), pattern.get(), valuetype);

            for (auto& [id, space_ref] : env.back()->env) {
                auto& [ref, value, type] = space_ref;
                args_env[id] = {{std::move(ref).name}, std::move(value), std::move(type)};
            }
        }
    }


    ValueType operator()(const expr::UnaryFold *fold) {
        if (const auto& var = getVar(fold->var_ID, liftName(fold)); var) return *var;

        value::Value pack = std::visit(*this, fold->pack->variant()).value;

        if (not std::holds_alternative<value::Pack>(pack)) util::error("Folding over a non-pack: " + stringify(pack));

        auto& packlist = get<value::Pack>(pack);

        if (packlist->values.empty()) util::error("Folding over an empty pack: " + fold->stringify());
        if (packlist->values.size() == 1) return {packlist->values[0], typeOf(packlist->values[0])};


        value::Value ret = fold->left_to_right ? packlist->values.front() : packlist->values.back(); // [packlist->values.size() - 2];
        const auto values = fold->left_to_right?
            packlist->values |                       std::views::drop(1) | /* std::views::as_rvalue | */ std::ranges::to<std::vector>():
            packlist->values | std::views::reverse | std::views::drop(1) | /* std::views::as_rvalue | */ std::ranges::to<std::vector>();

        const auto& op = findOp(fold->op);

        // // can't have any syntax type since the pack consists of values, not expressions..
        // // unless...!
        // // TODO: allow for folding over syntax...maybe
        // checkNoSyntaxType(op->funcs);

        expr::Closure* func;

        const size_t  first_idx = 1 - fold->left_to_right;
        const size_t second_idx =     fold->left_to_right;

        // no overload resolution required
        if (op->funcs.size() == 1) {
            func = dynamic_cast<expr::Closure*>(op->funcs[0].get());

            func->type.ret =                validateType(std::move(func)->type.ret               );
            func->type.params[ first_idx] = validateType(std::move(func)->type.params[ first_idx]);
            func->type.params[second_idx] = validateType(std::move(func)->type.params[second_idx]);


            const std::array params_strs = {
                stringifyParam(func->params[0]),
                stringifyParam(func->params[1]),
            };

            // const std::array args_str = {
            //     stringifyParam(func->params[first_idx ]),
            //     stringifyParam(func->params[second_idx]),
            // };


            for (const auto& value : values) {

                typeCheck(ret, func->type.params[first_idx],
                    "Type mis-match in Fold expressions with Infix operator '" + fold->op + 
                    "', parameter '" + params_strs[0] +
                    "' expected: " + func->type.params[0]->text() +
                    ", got: " + stringify(ret) + " which is " + typeOf(ret)->text()
                );


                typeCheck(value, func->type.params[second_idx], 
                    "Type mis-match in Fold expressions with Infix operator '" + fold->op + 
                    "', parameter '" + params_strs[1] +
                    "' expected: " + func->type.params[1]->text() +
                    ", got: " + stringify(value) + " which is " + typeOf(value)->text()
                );


                value::Environment args_env;

                bindParam(func->params[ first_idx], {std::move(ret  ), func->type.params[ first_idx]}, args_env);
                bindParam(func->params[second_idx], {value, func->type.params[second_idx]}, args_env);
                // args_env[func->params[ first_idx].ID] = {{func->params[ first_idx].expr->stringify()}, std::make_shared<value::Value>(ret  ), func->type.params[ first_idx]};
                // args_env[func->params[second_idx].ID] = {{func->params[second_idx].expr->stringify()}, std::make_shared<value::Value>(value), func->type.params[second_idx]};


                ScopeGuard sg{this, args_env};

                ret = checkReturnType(std::visit(*this, func->body->variant()).value, func->type.ret);
            }
        }
        else { // fuck me
            // checkNoSyntaxType(op->funcs);

            for (const auto& value : values) {

                // if the overload set is resolved, no need to type check again...i think!!!
                func = resolveOverloadSet(
                    op->OpName(), op->funcs,
                    {ret, value}
                    // {validateType(typeOf(ret)), validateType(typeOf(value))},
                );
                func->type.ret                = validateType(std::move(func)->type.ret               );
                func->type.params[ first_idx] = validateType(std::move(func)->type.params[ first_idx]);
                func->type.params[second_idx] = validateType(std::move(func)->type.params[second_idx]);


                value::Environment args_env;


                bindParam(func->params[ first_idx], {std::move(ret  ), func->type.params[ first_idx]}, args_env);
                bindParam(func->params[second_idx], {value, func->type.params[second_idx]}, args_env);

                // args_env[func->params[1 - fold->left_to_right].ID] =
                //     {{func->params[1 - fold->left_to_right].expr->stringify()}, std::make_shared<value::Value>(ret)  , func->type.params[1 - fold->left_to_right]};

                // args_env[func->params[    fold->left_to_right].ID] =
                //     {{func->params[    fold->left_to_right].expr->stringify()}, std::make_shared<value::Value>(value), func->type.params[    fold->left_to_right]};


                ScopeGuard sg{this, args_env};
                ret = checkReturnType(std::visit(*this, func->body->variant()).value, func->type.ret);
            }
        }

        return {ret, func->type.ret};
    }


    ValueType operator()(const expr::SeparatedUnaryFold *fold) {
        if (const auto& var = getVar(fold->var_ID, liftName(fold)); var) return *var;


        value::Value lhs = std::visit(*this, fold->lhs->variant()).value;
        value::Value rhs = std::visit(*this, fold->rhs->variant()).value;


        const auto l_pack = std::holds_alternative<value::Pack>(lhs), l2r = l_pack;
        const auto r_pack = std::holds_alternative<value::Pack>(rhs);


        if (l_pack == r_pack) {
            std::string err = l_pack ? "Folding over 2 packs: '" : "Folding over non-packs: '";
            util::error(err + fold->lhs->stringify() + "' and '" + fold->rhs->stringify() + '\'');
        }

        value::Value pack = l_pack? std::move(lhs) : std::move(rhs);
        value::Value sep  = r_pack? std::move(lhs) : std::move(rhs);

        auto& packlist = get<value::Pack>(pack);

        if (packlist->values.empty()) util::error("Folding over an empty pack: " + fold->stringify());
        if (packlist->values.size() == 1) return {packlist->values[0], typeOf(packlist->values[0])};


        value::Value ret;
        std::vector<value::Value> values;
        values.reserve(packlist->values.size() * 2 - 1);
        if (l2r) {
            ret = std::move(packlist)->values[0];

            for (const auto& value : packlist->values | std::views::drop(1)) {
                values.push_back(sep);
                values.push_back(value);
            }
        }
        else {
            ret = sep;

            const auto len = packlist->values.size();

            values.push_back(std::move(packlist)->values[len - 1]);
            values.push_back(std::move(packlist)->values[len - 2]);

            for (const auto& value : packlist->values | std::views::reverse | std::views::drop(2)) {
                values.push_back(sep);
                values.push_back(value);
            }
        }


        type::TypePtr ret_type;
        const size_t  first_idx = 1 - l2r;
        const size_t second_idx =     l2r;

        const auto& op1 = findOp(fold->op1);
        const auto& op2 = findOp(fold->op2);
        for (size_t i{}; const auto& value : values) {
            expr::Closure *func = 
                (i++) % 2 == 1 ? // start with the second operator
                    resolveOverloadSet(op1->OpName(), op1->funcs, {ret, value}) :
                    resolveOverloadSet(op2->OpName(), op2->funcs, {ret, value}) ;

            // I think these lines are needed. Have to check 
            func->type.ret                = validateType(std::move(func)->type.ret             );
            func->type.params[ first_idx] = validateType(std::move(func)->type.params[ first_idx]);
            func->type.params[second_idx] = validateType(std::move(func)->type.params[second_idx]);

            // this will pick the the last func called's type
            ret_type = func->type.ret;

            value::Environment args_env;
            bindParam(func->params[ first_idx], {std::move(ret  ), func->type.params[ first_idx]}, args_env);
            bindParam(func->params[second_idx], {value, func->type.params[second_idx]}, args_env);
            // args_env[func->params[ first_idx].ID] = {{func->params[ first_idx].expr->stringify()}, std::make_shared<value::Value>(ret)  , func->type.params[ first_idx]};
            // args_env[func->params[second_idx].ID] = {{func->params[second_idx].expr->stringify()}, std::make_shared<value::Value>(value), func->type.params[second_idx]};


            ScopeGuard sg{this, args_env};
            ret = checkReturnType(std::visit(*this, func->body->variant()).value, func->type.ret);
        }

        return {ret, ret_type};
    }


    ValueType operator()(const expr::BinaryFold *fold) {
        if (const auto& var = getVar(fold->var_ID, liftName(fold)); var) return *var;


        value::Value pack = std::visit(*this, fold->pack->variant()).value;

        if (not std::holds_alternative<value::Pack>(pack)) util::error("Folding over a non-pack: " + stringify(pack));

        auto& packlist = get<value::Pack>(pack);


        if (packlist->values.empty()) return std::visit(*this, fold->init->variant());

        value::Value ret = std::visit(*this, fold->init->variant()).value;

        std::vector<value::Value> values;
        if (fold->left_to_right) {
            if (fold->sep) {
                const value::Value sep = std::visit(*this, fold->sep->variant()).value;

                for (const auto& value : packlist->values) {
                    values.push_back(sep);
                    values.push_back(value);
                }
            }
            else for (const auto& value : packlist->values) values.push_back(value);
        }
        else {
            if (fold->sep) {
                const value::Value sep = std::visit(*this, fold->sep->variant()).value;

                for (const auto& value : packlist->values) {
                    values.push_back(value);
                    values.push_back(sep);
                }
            }
            else for (const auto& value : packlist->values) values.push_back(value);

            std::ranges::reverse(values);
        }


        const auto& op = findOp(fold->op);

        // // can't have any syntax type since the pack consists of values, not expressions..
        // // unless...!
        // // TODO: allow for folding over syntax...maybe
        // checkNoSyntaxType(op->funcs);

        expr::Closure* func;

        const auto  first_idx = 1 - fold->left_to_right;
        const auto second_idx =     fold->left_to_right;

        // no overload resolution required
        if (op->funcs.size() == 1) {
            func = dynamic_cast<expr::Closure*>(op->funcs[0].get());
            func->type.ret                = validateType(std::move(func)->type.ret               );
            func->type.params[ first_idx] = validateType(std::move(func)->type.params[ first_idx]);
            func->type.params[second_idx] = validateType(std::move(func)->type.params[second_idx]);


            const std::array params_strs = {
                stringifyParam(func->params[0]),
                stringifyParam(func->params[1]),
            };


            for (value::Environment args_env; auto& value : values) {

                ret = typeCheck(ret, func->type.params[first_idx],
                    "Type mis-match in Fold expressions with Infix operator '" + fold->op + 
                    "', parameter '" + params_strs[0] +
                    "' expected: " + func->type.params[0]->text() +
                    ", got: " + stringify(ret) + " which is " + typeOf(ret)->text()
                );


                value = typeCheck(value, func->type.params[second_idx],
                        "Type mis-match in Fold expressions with Infix operator '" + fold->op + 
                        "', parameter '" + params_strs[1] +
                        "' expected: " + func->type.params[1]->text() +
                        ", got: " + stringify(value) + " which is " + typeOf(value)->text()
                );


                bindParam(func->params[ first_idx], {std::move(ret  ), func->type.params[ first_idx]}, args_env);
                bindParam(func->params[second_idx], {std::move(value), func->type.params[second_idx]}, args_env);
                // args_env[func->params[ first_idx].ID] = {{func->params[ first_idx].expr->stringify()}, std::make_shared<value::Value>(ret)  , func->type.params[ first_idx]};
                // args_env[func->params[second_idx].ID] = {{func->params[second_idx].expr->stringify()}, std::make_shared<value::Value>(value), func->type.params[second_idx]};

                ScopeGuard sg{this, args_env};
                ret = checkReturnType(std::visit(*this, func->body->variant()).value, func->type.ret);
            }
        }
        else { // fuck me
            // checkNoSyntaxType(op->funcs);

            for (value::Environment args_env; const auto& value : values) {
                // auto type1 = validateType(typeOf(ret  ));
                // auto type2 = validateType(typeOf(value));

                func = resolveOverloadSet(op->OpName(), op->funcs, {ret, value});
                // * may be not needed....idk tho ;-;
                func->type.ret                = validateType(std::move(func)->type.ret               );
                func->type.params[ first_idx] = validateType(std::move(func)->type.params[ first_idx]);
                func->type.params[second_idx] = validateType(std::move(func)->type.params[second_idx]);


                bindParam(func->params[ first_idx], {std::move(ret  ), func->type.params[ first_idx]}, args_env);
                bindParam(func->params[second_idx], {value, func->type.params[second_idx]}, args_env);
                // args_env[func->params[ first_idx].ID] = {{func->params[ first_idx].expr->stringify()}, std::make_shared<value::Value>(ret)  , func->type.params[ first_idx]};
                // args_env[func->params[second_idx].ID] = {{func->params[second_idx].expr->stringify()}, std::make_shared<value::Value>(value), func->type.params[second_idx]};


                ScopeGuard sg{this, args_env};
                ret = checkReturnType(std::visit(*this, func->body->variant()).value, func->type.ret);
            }
        }

        // return {ret, typeOf(ret)};
        return {ret, func->type.ret};
    }


    ValueType accessAssign(const expr::Assignment *ass, expr::Access *acc) {
        if (auto name = dynamic_cast<const expr::Name*>(acc->var.get()); name and name->name == "self") {
            if (selves.empty())
                util::error("Can't use 'self' outside of class scope: " + ass->stringify()); // ~shouldn't happen anyway~ now happens since we have static methods

            if (not checkMemberInThisObject(acc->name))
                util::error("Name '" + acc->name + "' not found in object '" + acc->var->stringify() + "' in assignment: " + ass->stringify());

            const value::Value value = std::visit(*this, ass->rhs->variant()).value;
            return changeThis(acc->name, value);
        }

        const value::Value left = std::visit(*this, acc->var->variant()).value;

        if (not std::holds_alternative<value::Object>(left)) util::error("Can't access a non-class type!");

        const auto& obj = get<value::Object>(left);

        const auto& found = std::ranges::find_if(obj.second->members,
            [name = acc->name] (const auto& member) { return get<expr::Name>(member).stringify() == name; }
        );
        if (found == obj.second->members.end()) util::error("In assignment '" + ass->stringify() + "', Name '" + acc->name + "' doesn't exist in object: " + stringify(obj));

        value::Value value = std::visit(*this, ass->rhs->variant()).value;
        const type::TypePtr& type = get<type::TypePtr>(*found);

        value = typeCheck(value, type,
            "In assignment: " + ass->stringify() +
            "\nType mis-match! Expected: " + type->text() + ", got: " + typeOf(value)->text()
        );


        // get<value::Value>(*found) = value;
        *get<value::ValuePtr>(*found) = value;

        return {value, type};
    }



    ValueType spaceAccessAssign(const expr::Assignment *ass, expr::SpaceAccess *sa) {
        value::Value value = std::visit(*this, ass->rhs->variant()).value;

        const auto space = findNS(sa->spaces, sa->global);
        if (space) {
            auto [_, __, type] = space->members[sa->name.ID];

            *get<value::ValuePtr>(space->members[sa->name.ID]) = typeCheck(value, type,
                "In assignment: " + ass->stringify() +
                "\nType mis-match! Expected: " + type->text() + ", got: " + typeOf(value)->text()
            );

            // was this a bug??
            // *get<value::ValuePtr>(space->members[sa->name.ID]) = std::move(value);

            return {*get<value::ValuePtr>(space->members[sa->name.ID]), type};
        }

        // global access

        if (env.front()->env.contains(sa->name.ID)) {
            const auto& var = env.front()->env.at(sa->name.ID);
            *get<1>(var) = std::move(value);
            return {*get<value::ValuePtr>(var), get<type::TypePtr>(var)};
        }

        util::error<except::NameLookup>("Name: `::" + sa->name.name + "` not found!");
    }



    ValueType refAssign(const expr::Assignment *ass, const expr::Name* name) {

        for (const auto& e : std::views::reverse(env)) {
            if (e->env.contains(name->var_ID)) {
                const auto& [named_ref, value_ptr, type_ptr] = e->env.at(name->var_ID);
                const auto& [_, space] = named_ref;

                if (not space or not space->members.contains(name->var_ID)) 
                    util::error();


                // should never happen now that there is lexical analysis
                // if (not namespaces.contains(space)) util::error("Namespace `" + space + "` not found!");
                // if (not namespaces[space].contains(name->ID)) util::error("Name `" + name->name + "` with ID [" + std::to_string(name->ID) + "] not found in space " + space);

                auto [__, ___, type] = space->members[name->var_ID];

                value::Value value = std::visit(*this, ass->rhs->variant()).value;

                *get<value::ValuePtr>(space->members[name->var_ID]) = typeCheck(value, type,
                    "In assignment: " + ass->stringify() +
                    "\nType mis-match! Expected: " + type->text() + ", got: " + typeOf(value)->text()
                );

                // again, was this a bug??
                // *get<value::ValuePtr>(space->members[name->ID]) = std::move(value);

                return {*get<value::ValuePtr>(space->members[name->var_ID]), type};
            }
        }

        util::error();
    }


    // code in backticks doesn't know which variables will be around when it runs
    // so its names are DYNAMIC
    // which means they're found by name..
    // assigning to one, changes the nearest variable with that name
    // ..or makes one here
    ValueType dynamicAssign(const expr::Assignment *ass, const expr::Name* name) {
        value::Value value = std::visit(*this, ass->rhs->variant()).value;
        const auto wanted = name->stringify();

        for (const auto& e : std::views::reverse(env)) {
            for (auto& [_, var] : e->env) {
                auto& [ref, value_ptr, type] = var;
                if (ref.name != wanted) continue;

                value = typeCheck(value, type,
                    "In assignment: " + ass->stringify() +
                    "\nType mis-match! Expected: " + type->text() + ", got: " + typeOf(value)->text()
                );
                *value_ptr = value;
                return {value, type};
            }
        }

        const type::TypePtr type = type::shouldReassign(ass->type) ? type::builtins::Any() : validateType(ass->type);
        value = typeCheck(value, type,
            "In assignment: " + ass->stringify() +
            "\nType mis-match! Expected: " + type->text() + ", got: " + typeOf(value)->text()
        );
        static size_t next_dynamic_ID = 220220220;
        addVar(wanted, next_dynamic_ID++, std::make_shared<value::Value>(value), type);
        return {value, type};
    }



    ValueType nameAssign(const expr::Assignment *ass, const expr::Name* name) {
        if (name->var_ID == std::to_underlying(analysis::SemanticalAnalysis::ReservedIDs::DYNAMIC))
            return dynamicAssign(ass, name);

        type::TypePtr type = ass->type;

        if (ass->declares) {
            type = type::shouldReassign(type) ? type::builtins::Any() : validateType(std::move(type));
        }
        else { // var already exists. Confirmed by static analysis
            auto var = getVar(name->var_ID, liftName(name));
            if (not var) util::error(name->name + " not found [" + std::to_string(name->var_ID) + "] !!!");

            if (isRef(name->var_ID)) return refAssign(ass, name);

            if (type::shouldReassign(type)) {
                // no need to check if it's a valid type since that already was checked when it was creeated
                type = var->type;
            }
        }

        value::Value value = std::visit(*this, ass->rhs->variant()).value;
        value = typeCheck(value, type,
            "In assignment: " + ass->stringify() +
            "\nType mis-match! Expected: " + type->text() + ", got: " + typeOf(value)->text()
        );


        // casting the function type in case assigning a function to our variable
        if (std::holds_alternative<expr::Closure>(value)) {
            auto& closure = get<expr::Closure>(value);
            // we verified types are compatible so this is fine..should be...I hope
            if (const auto *t = type::isFunction(type)) narrowClosureType(closure, *t);
            else if (not type::isAny(type)) util::error();
        }


        if (ass->declares) addVar(name->stringify(), name->var_ID, std::make_shared<value::Value>(value), type);
        else if (not changeVar(name->var_ID, value)) util::error();


        return {value, type};
    }


    ValueType operator()(const expr::Assignment *ass) {
        if (checkMemberInThisObject(ass->lhs->var_ID)) {
            const value::Value val = std::visit(*this, ass->rhs->variant()).value;
            return changeThis(ass->lhs->stringify(), val);
        }


        if (ass->is_syntax) {
            addVar(
                ass->lhs->stringify(),
                ass->lhs->var_ID,
                std::make_shared<value::Value>(ass->rhs->variant())
            );

            return {ass->rhs->variant(), type::builtins::Syntax()};
        }


        // assigning to x.y should never create a variable "x.y" bu access x and change y;
        if (auto *acc = dynamic_cast<expr::Access*>(ass->lhs.get())) return accessAssign(ass, acc);

        // ns::x = 1;
        if (auto *sa  = dynamic_cast<expr::SpaceAccess*>(ass->lhs.get())) return spaceAccessAssign(ass, sa);

        // name = 1;
        if (auto name = dynamic_cast<expr::Name*>(ass->lhs.get())) return nameAssign(ass, name);


        // // can't assign non-names to namespaces
        // // makes 1::2::3 impossible, which is consistent with the fact that 1 + 2::3 + 4; is ambiguous
        // // ... unless! (1 + 2)::3 is different than 1 + 2::3
        // if (dynamic_cast<expr::Namespace*>(ass->rhs.get()) and not dynamic_cast<expr::Name*>(ass->lhs.get()))
        //     util::error("Cannot assign namespaces to non-names: " + ass->stringify());


        // assign to the serialization (stringification) of the AST node
        const value::Value value = std::visit(*this, ass->rhs->variant()).value;
        addVar(
            ass->lhs->stringify(),
            ass->lhs->var_ID,
            std::make_shared<value::Value>(value)
        );

        return {value, typeOf(value)};
    }


    ValueType operator()(const expr::InferredAssignment *infr) {
        auto [value, type] = std::visit(*this, infr->rhs->variant());

        addVar(
            infr->name.name,
            infr->name.ID,
            std::make_shared<value::Value>(value),
            type
        );

        return {std::move(value), std::move(type)};
    }



    ValueType accessUnpackment(const auto& expr_str, expr::Access *acc, value::Value value) {

        if (auto name = dynamic_cast<const expr::Name*>(acc->var.get()); name and name->name == "self") {
            if (selves.empty())
                util::error("Can't use 'self' outside of class scope: " + expr_str()); // shouldn't happen anyway

            if (not checkMemberInThisObject(acc->name))
                util::error("Name '" + acc->name + "' not found in object '" + acc->var->stringify() + "' in assignment: " + expr_str());

            return changeThis(acc->name, value);
        }


        const value::Value left = std::visit(*this, acc->var->variant()).value;

        if (not std::holds_alternative<value::Object>(left)) util::error("Can't access a non-class type!");

        const auto& obj = get<value::Object>(left);

        const auto& found = std::ranges::find_if(obj.second->members,
            [name = acc->name] (const auto& member) { return get<expr::Name>(member).name == name; }
        );
        if (found == obj.second->members.end()) util::error("In unpackment '" + expr_str() + "', Name '" + acc->name + "' doesn't exist in object: " + stringify(obj));


        const type::TypePtr& type = get<type::TypePtr>(*found);

        value = typeCheck(value, type,
            "In unpackment: " + expr_str() +
            "\nType mis-match! Variable `" + acc->stringify() + "` expected: " + type->text() + ", got: " + typeOf(value)->text()
        );


        // get<value::Value>(*found) = value;
        *get<value::ValuePtr>(*found) = value;

        return {value, type};
    }



    ValueType spaceAccessUnpackment(const auto& expr_str, expr::SpaceAccess *sa, const value::Value& value) {
        const auto space = findNS(sa->spaces, sa->global);

        auto [_, __, type] = space->members[sa->name.ID];

        *get<value::ValuePtr>(space->members[sa->name.ID]) = typeCheck(value, type,
            "In unpackment: " + expr_str() +
            "\nType mis-match! Variable `" + sa->stringify() + "` expected: " + type->text() + ", got: " + typeOf(value)->text()
        );

        return {*get<value::ValuePtr>(space->members[sa->name.ID]), type};
    }



    ValueType refUnpackment(auto expr_str, const expr::Name* name, const value::Value& value) {
        for (const auto& e : std::views::reverse(env)) {
            if (e->env.contains(name->var_ID)) {
                const auto& [named_ref, value_ptr, type_ptr] = e->env.at(name->var_ID);
                const auto& [_, space] = named_ref;

                if (not space or not space->members.contains(name->var_ID)) 
                    util::error();


                // should never happen now that there is lexical analysis
                // if (not namespaces.contains(space)) util::error("Namespace `" + space + "` not found!");
                // if (not namespaces[space].contains(name->ID)) util::error("Name `" + name->name + "` with ID [" + std::to_string(name->ID) + "] not found in space " + space);

                auto [__, ___, type] = space->members[name->var_ID];


                *get<value::ValuePtr>(space->members[name->var_ID]) = typeCheck(value, type,
                    "In unpackment: " + expr_str() +
                    "\nType mis-match! Variable `" + name->name + "` expected: " + type->text() + ", got: " + typeOf(value)->text()
                );

                // again, was this a bug??
                // *get<value::ValuePtr>(space->members[name->ID]) = std::move(value);

                return {*get<value::ValuePtr>(space->members[name->var_ID]), type};
            }
        }

        util::error();
    }


    // newly introduced vars here will always be `Any`
    ValueType nameUnpackment(const auto& expr_str, const expr::Name* name, value::Value value) {
        type::TypePtr type = type::builtins::Any();
        bool change{};

        // variable already exists. Check that type matches the rhs type
        if (const auto& var = getVar(name->var_ID, liftName(name)); var) {
            if (isRef(name->var_ID)) return refUnpackment(expr_str, name, std::move(value));

            type = var->type;
            change = true;
        }


        value = typeCheck(value, type,
            "In unpackment: " + expr_str() +
            "\nType mis-match! Variable `" +  name->name + "` expected: " + type->text() + ", got: " + typeOf(value)->text()
        );


        // casting the function type in case assigning a function to our variable
        if (std::holds_alternative<expr::Closure>(value)) {
            auto& closure = get<expr::Closure>(value);
            // we verified types are compatible so this is fine..should be...I hope
            if (const auto* t = dynamic_cast<type::Func*>(type.get()))
                narrowClosureType(closure, *t);
            else if (const auto* t = dynamic_cast<type::Builtin*>(type.get()); t and t->text() != "Any")
                    util::error();
        }


        if (change) {
            if (not changeVar(name->var_ID, value)) util::error();
        }
        else addVar(name->stringify(), name->var_ID, std::make_shared<value::Value>(value), type);

        return {value, type};
    }




    // @pre-condition: values.reserve(n)
    template <bool TEST = false>
    std::conditional_t<TEST, bool, void> unpackIntoList(
        const auto& expr_str,
        std::vector<ValueType>& valuetypes,
        const value::Value& value,
        const size_t at_least,
        const bool has_pack = false
    ) {
        if (std::holds_alternative<value::Object>(value)) {
            const auto& object = get<value::Object>(value);

            if (object.second->members.size() < at_least) {
                if constexpr (TEST) return false;
                else util::error("Unpacking more members than available: " + expr_str());
            }

            for (const auto& [_, type, value_ptr] : object.second->members) {
                valuetypes.emplace_back(*value_ptr, type);
            }
        }
        else if (std::holds_alternative<value::EnumObject>(value)) {
            const auto& object = get<value::EnumObject>(value);

            if (object.values->values.size() < at_least) {
                if constexpr (TEST) return false;
                else util::error("Unpacking more values than available: " + expr_str());
            }

            for (const auto& value : object.values->values) {
                valuetypes.emplace_back(value, typeOf(value));
            }
        }
        else if (std::holds_alternative<value::List>(value)) {
            const auto& list = get<value::List>(value);

            if (list.elts->values.size() < at_least) {
                if constexpr (TEST) return false;
                else util::error("Unpacking more elements than available: " + expr_str());
            }

            for (const auto& value : list.elts->values) {
                valuetypes.emplace_back(value, typeOf(value));
            }
        }
        else if (std::holds_alternative<value::Tuple>(value)) {
            const auto& tuple = get<value::Tuple>(value);

            if (tuple.elts->values.size() < at_least) {
                if constexpr (TEST) return false;
                else util::error("Unpacking more elements than available: " + expr_str());
            }

            for (const auto& value : tuple.elts->values) {
                valuetypes.emplace_back(value, typeOf(value));
            }
        }
        else if (std::holds_alternative<value::Map>(value)) {
            const auto& map = get<value::Map>(value);

            if (map.items->map.size() < at_least) {
                if constexpr (TEST) return false;
                else util::error("Unpacking more elements than available: " + expr_str());
            }

            for (const auto& [key, value] : map.items->map) {
                auto list = value::makeList({key, value});
                valuetypes.emplace_back(list, typeOf(list));
            }
        }
        else if (std::holds_alternative<value::Pack>(value)) {
            const auto& list = get<value::Pack>(value);

            if (not has_pack and list->values.size() != at_least) {
                if constexpr (TEST) return false;
                else util::error("Packs must be unpacked exactly: " + expr_str());
            }


            for (const auto& value : list->values) {
                valuetypes.emplace_back(value, typeOf(value));
            }
        }
        else {
            if constexpr (TEST) return false;
            else util::error("Cannot unpack value: " + stringify(value));
        }


        if constexpr (TEST) return true;
    }


    void unpackIntoMap(
        const auto& expr_str,
        std::vector<std::pair<ValueType, ValueType>>& valuetypes,
        const value::Value& value,
        const size_t at_least
    ) {

        if (std::holds_alternative<value::Object>(value)) {
            util::error("Map unpacking is not allowed on objects: " + expr_str());
            // const auto& object = get<value::Object>(value);

            // if (object.second->members.size() < at_least)
            //     util::error("Unpacking more members than available: " + unpack->stringify());

            // for (const auto& [name, type, value_ptr] : object.second->members) {
            //     valuetypes.emplace_back(ValueType{name.name, type::builtins::String()}, ValueType{*value_ptr, type});
            // }

            // // valuetypes.emplace_back(
            // //     ValueType{*get<2>(object.second->members[0]), get<1>(object.second->members[0])},
            // //     ValueType{*get<2>(object.second->members[1]), get<1>(object.second->members[1])}
            // // );
        }
        else if (std::holds_alternative<value::List>(value)) {
            const auto& list = get<value::List>(value);

            if (list.elts->values.size() < at_least)
                util::error("Unpacking more elements than available: " + expr_str());

            for (ssize_t i = -1; const auto& value : list.elts->values) {
                valuetypes.emplace_back(ValueType{++i, type::builtins::Int()}, ValueType{value, typeOf(value)});
            }
        }
        else if (std::holds_alternative<value::Map>(value)) {
            const auto& map = get<value::Map>(value);
            auto type = typeOf(map);
            auto map_type = dynamic_cast<type::Map*>(type.get());

            if (map.items->map.size() < at_least)
                util::error("Unpacking more elements than available: " + expr_str());

            for (const auto& [key, val] : map.items->map) {
                valuetypes.emplace_back(ValueType{key, map_type->key_type}, ValueType{val, map_type->val_type});
            }
        }
    }


    template <bool INFERRED>
    void bindExpr(const auto& expr_str, const expr::unpack::Expr* bound, ValueType valuetype) {
        if (not bound->expr) return;

        auto& [value, type] = valuetype;

        if constexpr (INFERRED) {
            if (bound->expr)
                addVar(
                    bound->expr->stringify(),
                    bound->expr->var_ID,
                    std::make_shared<value::Value>(std::move(value)),
                    std::move(type)
                );
        }
        else if (auto access = dynamic_cast<expr::Access*>(bound->expr.get())) {
            if constexpr (INFERRED)
                util::error("In: " + expr_str() + "\nCannot have an access inside a match expression case: " + bound->expr->stringify());
            else
                accessUnpackment(expr_str, access, value);
        }
        else if (auto access = dynamic_cast<expr::SpaceAccess*>(bound->expr.get())) {
            if constexpr (INFERRED)
                util::error("In: " + expr_str() + "\nCannot have a qualified name inside a match expression case: " + bound->expr->stringify());
            else
            spaceAccessUnpackment(expr_str, access, value);
        }
        else if (auto name = dynamic_cast<expr::Name*>(bound->expr.get())) {
            nameUnpackment(expr_str, name, value);
        }
        else {
            if (bound->type) {
                addVar(
                    bound->expr->stringify(),
                    bound->expr->var_ID,
                    std::make_shared<value::Value>(value)
                );
            }
            else {
                addVar(
                    bound->expr->stringify(),
                    bound->expr->var_ID,
                    std::make_shared<value::Value>(value),
                    std::move(type)
                );
            }
        }
    }



    std::optional<ValueType> checkMatchedMethod(const value::Value& value) {
        if (not std::holds_alternative<value::Object>(value)) return {};

        const auto& obj = get<value::Object>(value);

        const auto& iter = std::ranges::find_if(obj.second->members, [] (const auto& member) {
            return get<expr::Name>(member).name == "matched";
        });

        if (iter == obj.second->members.end()) return {};

        const auto& value_ptr = get<value::ValuePtr>(*iter);

        if (not std::holds_alternative<expr::Closure>(*value_ptr)) return {};

        auto& func = get<expr::Closure>(*value_ptr);

        func.captureThis(obj);

        return std::visit(*this, expr::Call{std::make_shared<expr::Closure>(func)}.variant());
    }



    enum class PatternMode {
        INFER,     // declare new variables              (was bindPattern<true>)
        REASSIGN,  // assign to existing names/accesses  (was bindPattern<false>)
        TEST,      // match cases: failure returns false (was testBindPattern)
        VARIADIC,  // variadic patterns: no checks, no bindings; record each node's value
    };



    template <PatternMode MODE>
    bool matchPattern(
        const auto& expr_str,
        const expr::unpack::Pattern *pattern,
        ValueType valuetype,
        std::unordered_map<const expr::unpack::Pattern*, std::vector<value::Value>> *record = nullptr
    ) {
        using enum PatternMode;
        using Expr = expr::unpack::Expr;
        using List = expr::unpack::List;
        using Pack = expr::unpack::Pack;


        auto og_value = valuetype.value;
        auto type_of_value = typeOf(og_value);
        if (auto new_valuetype = checkMatchedMethod(valuetype.value)) {
            valuetype.value = std::move(new_valuetype)->value;
            // valuetype = *std::move(new_valuetype)
        }


        if constexpr (MODE == VARIADIC) {
            (*record)[pattern].push_back(valuetype.value);
        }
        else {
            if (pattern->value and std::visit(*this, pattern->value->variant()).value != valuetype.value) {
                if constexpr (MODE != TEST)
                    util::error(
                        "In Unpackment:\n" + expr_str() + "\n"
                        "Pattern: " + expr::unpack::stringifyPattern(pattern) + "\n"
                        "Value: `" + pattern->value->stringify() +
                        "` didn't match value: " + value::stringify(valuetype.value)
                    );
                else return false;
            }


            if (pattern->type) {
                auto type = validateType(pattern->type);

                if constexpr (MODE == TEST) {
                    // `==` rather than >= no structural sub-typing in match cases
                    if (type::isClass(type)) {
                        if (not (*type == *type_of_value)) return false;
                    }
                    else if (not type->typeCheck(this, valuetype.value, typeOf(valuetype.value)))
                        return false;
                    // if (not (*type == *type_of_value)) return false;
                    // if (not (*type == *typeOf(valuetype.value))) return false;
                    // if (not (*type >= *typeOf(valuetype.value))) return false;
                }
                else {
                    valuetype.value = typeCheck(
                        og_value,
                        type,
                        "Type mis-match in Unpackment:\n" + expr_str() +
                        "\nPattern: " + expr::unpack::stringifyPattern(pattern) +
                        "\nType: `" + type->text() +
                        "` didn't match value: " + value::stringify(valuetype.value)
                    );
                    valuetype.type = std::move(type);
                }
            }
        }



        if (auto code = dynamic_cast<const expr::unpack::Syntax*>(pattern)) {
            if (not std::holds_alternative<expr::Node>(valuetype.value)) {
                if constexpr (MODE != TEST)
                    util::error(
                        "In Unpackment:\n" + expr_str() + "\n"
                        "Code pattern " + expr::unpack::stringifyPattern(pattern) +
                        " can only match Syntax. Got: " + value::stringify(valuetype.value)
                    );
                else return false;
            }


            auto target = expr::toExpr(get<expr::Node>(valuetype.value));

            expr::Captures captures;
            if (not code->expr->matches(target, captures)) {
                if constexpr (MODE != TEST)
                    util::error(
                        "In Unpackment:\n" + expr_str() + "\n"
                        "Code pattern " + expr::unpack::stringifyPattern(pattern) +
                        " didn't match: " + target->stringify()
                    );
                else return false;
            }


            if constexpr (MODE != VARIADIC) {
                for (const auto& hole : code->holes) {
                    const auto name = hole->expr->stringify();

                    value::ValuePtr value;
                    type::TypePtr type;
                    if (hole->pack) {
                        std::vector<value::Value> pieces;
                        for (const auto& piece : static_cast<const expr::List&>(*captures.at(name)).elements)
                            pieces.push_back(piece->variant());

                        value = std::make_shared<value::Value>(value::makePack(std::move(pieces)));
                        type = type::VariadicOf(type::builtins::Syntax());
                    }
                    else {
                        value = std::make_shared<value::Value>(captures.at(name)->variant());
                        type = type::builtins::Syntax();
                    }

                    addVar(
                        name,
                        hole->var_ID,
                        std::move(value),
                        std::move(type)
                    );
                }
            }

            return true;
        }




        // supposedly I don't need to check if the expression is a name
        // since SemanticalAnalysis should've done it..i think :)
        if (auto expr_ptr = dynamic_cast<const Expr*>(pattern)) {
            constexpr auto INFERRED = true;

            if      constexpr (MODE == REASSIGN) bindExpr<not INFERRED>(expr_str, expr_ptr, std::move(valuetype));
            else if constexpr (MODE != VARIADIC) bindExpr<    INFERRED>(expr_str, expr_ptr, std::move(valuetype));

            return true;
        }

        const auto list = dynamic_cast<const List*>(pattern);
        if (not list) return true;


        const auto pack_index = [list] -> std::optional<size_t> {
            for (size_t i{}; const auto& sub : list->patterns)
                if (++i; dynamic_cast<const Pack*>(sub.get())) return i - 1;
            return {};
        }();


        std::vector<ValueType> valuetypes;
        const size_t at_least = list->patterns.size() - pack_index.has_value();

        if constexpr (MODE == TEST or MODE == VARIADIC) {
            constexpr auto INFERRED = true;
            if (not unpackIntoList<INFERRED>(expr_str, valuetypes, valuetype.value, at_least, pack_index.has_value()))
                return false;
        }
        else unpackIntoList(expr_str, valuetypes, valuetype.value, at_least, pack_index.has_value());

        const size_t size = valuetypes.size();


        if (not pack_index) {
            for (const auto& [sub, vt] : std::views::zip(list->patterns, valuetypes))
                if (not matchPattern<MODE>(expr_str, sub.get(), vt, record)) return false;

            return true;
        }


        const size_t leading_count  = *pack_index;
        const size_t trailing_count = list->patterns.size() - leading_count - 1; // minus 1 for the pack

        for (const auto& [sub, vt] : std::views::zip(list->patterns, valuetypes) | std::views::take(leading_count))
            if (not matchPattern<MODE>(expr_str, sub.get(), vt, record)) return false;


        if (const auto pack_pattern = dynamic_cast<const Pack*>(list->patterns[*pack_index].get()); pack_pattern->pattern) {
            value::Value pack = value::makePack(
                valuetypes
                | std::views::drop(leading_count)
                | std::views::take(size - leading_count - trailing_count)
                | std::views::transform([] (const auto& vt) { return vt.value; })
                | std::ranges::to<std::vector>()
            );
            type::TypePtr type = typeOf(pack);

            if constexpr (MODE == VARIADIC) {
                (*record)[pack_pattern].push_back(std::move(pack));
            }
            else {
                if (pack_pattern->value and std::visit(*this, pack_pattern->value->variant()).value != pack) {
                    if constexpr (MODE != TEST)
                        util::error(
                            "In Unpackment:\n" + expr_str() + "\n"
                            "Pattern: " + expr::unpack::stringifyPattern(pack_pattern) + "\n"
                            "Value: `" + pack_pattern->value->stringify() +
                            "` didn't match value (pack): " + value::stringify(pack)
                        );
                    else return false;
                }


                if (pack_pattern->type) {
                    auto pack_type = validateType(pack_pattern->type);

                    if constexpr (MODE == TEST) {
                        // if (not (*pack_type == *type)) return false;
                        if (not (*pack_type >= *type)) return false;
                    }
                    else {
                        pack = typeCheck(
                            pack,
                            pack_type,
                            "Type mis-match in Unpackment:\n" + expr_str() +
                            "\nPattern: " + expr::unpack::stringifyPattern(pack_pattern) +
                            "\nType: `" + pack_type->text() +
                            "` didn't match value: " + value::stringify(pack) +
                            "\nwhich is of type: " + type->text()
                        );
                        type = std::move(pack_type);
                    }
                }



                value::Environment e;
                constexpr auto VARIADIC_MODE = MODE == TEST ? TEST : INFER;
                if (not bindVariadicPattern<VARIADIC_MODE>(expr_str, pack_pattern->pattern.get(), get<value::Pack>(pack)->values, e))
                    return false;

                for (auto& [id, entry] : e) env.back()->env[id] = std::move(entry);

                // addVar(
                //     pack_pattern->expr->stringify(),
                //     pack_pattern->expr->var_ID,
                //     std::make_shared<value::Value>(std::move(pack)),
                //     std::move(type)
                // );
            }
        }


        for (
            const auto& [sub, vt] :
            std::views::zip(
                list->patterns | std::views::drop(list->patterns.size() - trailing_count),
                valuetypes     | std::views::drop(size                  - trailing_count)
            )
        ) {
            if (not matchPattern<MODE>(expr_str, sub.get(), vt, record)) return false;
        }

        return true;
    }




    template <bool INFERRED>
    void bindPattern(const auto& expr_str, const expr::unpack::Pattern *pattern, ValueType valuetype) {
        matchPattern<INFERRED ? PatternMode::INFER : PatternMode::REASSIGN>(expr_str, pattern, std::move(valuetype));
    }






    // Binds a variadic pattern: each node's values across all elements become one pack.
    // In TEST mode, a failed match returns false instead of raising an error, and nothing is bound.
    template <PatternMode MODE = PatternMode::INFER>
    bool bindVariadicPattern(
        const auto& expr_str,
        const expr::unpack::Pattern *pattern,
        const std::vector<value::Value>& elements,
        value::Environment& out
    ) {
        static_assert(MODE == PatternMode::INFER or MODE == PatternMode::TEST);


        // destructure every element.
        // no checks, no bindings
        std::unordered_map<const expr::unpack::Pattern*, std::vector<value::Value>> record;

        for (size_t i{}; i < elements.size(); ++i) {
            if (not matchPattern<PatternMode::VARIADIC>(expr_str, pattern, {elements[i], typeOf(elements[i])}, &record)) {
                if constexpr (MODE == PatternMode::TEST) return false;
                else util::error(
                    "In Unpackment:\n" + expr_str() +
                    "\nElement " + std::to_string(i + 1) + " doesn't fit the pattern " +
                    expr::unpack::stringifyPattern(pattern) + ": " + value::stringify(elements[i])
                );
            }
        }


        // collected first, so a failure below can return straight out of the function
        std::vector<const expr::unpack::Pattern*> nodes;
        expr::unpack::forEach(pattern, [&nodes] (const expr::unpack::Pattern *node) { nodes.push_back(node); });


        // check each node's constraints against its pack, then bind named nodes
        ScopeGuard sg{this}; // collects the variables added below; discarded if we return false
        for (const auto *node : nodes) {
            // anonymous `...` packs are not recorded
            if (auto p = dynamic_cast<const expr::unpack::Pack*>(node); p and not p->pattern) continue;

            value::Value pack = value::makePack(record[node]);
            type::TypePtr type = typeOf(pack);

            if (node->value and std::visit(*this, node->value->variant()).value != pack) {
                if constexpr (MODE == PatternMode::TEST) return false;
                else util::error(
                    "In Unpackment:\n" + expr_str() +
                    "\nPattern: " + expr::unpack::stringifyPattern(node) +
                    "\nValue: `" + node->value->stringify() +
                    "` didn't match value (pack): " + value::stringify(pack)
                );
            }

            if (node->type) {
                auto expected = validateType(node->type);

                if constexpr (MODE == PatternMode::TEST) {
                    if (not (*expected >= *type)) return false; // same rule as your pack check in TEST mode
                }
                else {
                    pack = typeCheck(
                        pack,
                        expected,
                        "Type mis-match in Unpackment:\n" + expr_str() +
                        "\nPattern: " + expr::unpack::stringifyPattern(node) +
                        "\nType: `" + expected->text() +
                        "` didn't match value: " + value::stringify(pack)
                    );
                }
                type = std::move(expected);
            }

            if (const auto p = dynamic_cast<const expr::unpack::Pack*>(node)) {
                // every element contributed one pack: destructure each with the sub-pattern
                // then collect each name it binds across elements (one more pack level)
                std::vector<expr::ExprPtr> names;
                expr::unpack::forEachName(p->pattern.get(), [&names] (const expr::ExprPtr& name) { names.push_back(name); });

                std::vector<std::vector<value::Value>> columns(names.size());

                for (const auto& element_pack : record[node]) {
                    value::Environment inner;
                    if (not bindVariadicPattern<MODE>(expr_str, p->pattern.get(), get<value::Pack>(element_pack)->values, inner))
                        return false; // only reachable in TEST mode

                    for (size_t j{}; j < names.size(); ++j) {
                        const auto& [ref, value_ptr, t] = inner.at(names[j]->var_ID);
                        columns[j].push_back(*value_ptr);
                    }
                }

                for (size_t j{}; j < names.size(); ++j) {
                    value::Value collected = value::makePack(std::move(columns[j]));
                    auto collected_type = typeOf(collected);
                    addVar(names[j]->stringify(), names[j]->var_ID, std::make_shared<value::Value>(std::move(collected)), std::move(collected_type));
                }

                continue;
            }

            if (auto e = dynamic_cast<const expr::unpack::Expr*>(node); e and e->expr)
                addVar(e->expr->stringify(), e->expr->var_ID, std::make_shared<value::Value>(std::move(pack)), std::move(type));
        }

        for (auto& [id, entry] : env.back()->env) out[id] = std::move(entry);
        return true;
    }



    ValueType operator()(const expr::InferredUnpackment *unpack) {
        auto rhs = std::visit(*this, unpack->rhs->variant());
        constexpr auto INFERRED = true;

        bindPattern<INFERRED>(liftName(unpack), unpack->pattern.get(), rhs);


        return rhs;
    }



    ValueType operator()(const expr::Unpackment *unpack) {
        auto rhs = std::visit(*this, unpack->rhs->variant());
        constexpr auto INFERRED = true;


        if (type::shouldReassign(unpack->type)) {
            bindPattern<not INFERRED>(liftName(unpack), unpack->pattern.get(), rhs);
            return rhs;
        }
        else { // still inferred
            auto expected_type = validateType(unpack->type);

            auto checked_value = typeCheck(rhs.value, expected_type,
                "In unpackment: " + unpack->stringify() +
                "\nType mis-match! Expected: " + expected_type->text() + ", got: " + typeOf(rhs.value)->text()
            );

            bindPattern<INFERRED>(liftName(unpack), unpack->pattern.get(), {checked_value, expected_type});

            return {checked_value, expected_type};
        }
    }


    ValueType createClass(
        std::vector<std::tuple<expr::Name, type::TypePtr, expr::ExprPtr>> fields
        // ,value::Env names = {}
    ) {

        value::Env captured;
        for (const auto& e : env) {
            for (const auto& [key, value] : e->env) captured.env[key] = value;
            for (const auto& [key, value] : e->nonpre_op_env) captured.nonpre_op_env[key] = value;
            for (const auto& [key, value] : e->prefix_op_env) captured.prefix_op_env[key] = value;
        }


        // for (auto& [key, value] : names.env) captured.env[std::move(key)] = std::move(value);
        // for (auto& [key, value] : names.op_env) captured.op_env[std::move(key)] = std::move(value);
        // for (auto& [key, value] : names.prefix_op_env) captured.prefix_op_env[std::move(key)] = std::move(value);

        return {
            // getting lispy :sob: fuck this memory ass shit
            std::make_shared<type::Class>(
                std::make_shared<value::ClassValue>(
                    std::make_shared<value::Fields>(
                        std::move(fields)
                    ),
                    std::move(captured),
                    current_space
                )
            ),
            type::builtins::Type()
        };

    }

    ValueType operator()(expr::Class *cls) {
        if (const auto& var = getVar(cls->var_ID, liftName(cls)); var) return *var;
        return createClass(std::move(cls)->fields);
    }



    ValueType operator()(const expr::Union *onion) {
        if (const auto& var = getVar(onion->var_ID, liftName(onion)); var) return *var;

        std::vector<type::TypePtr> types;
        for (auto& type : onion->types) {
            if (auto expr_type = type::isExpr(type)) {
                if (auto expansion = expr::is<expr::Expansion>(expr_type->t.get())) {
                    auto pack = std::visit(*this, expansion->pack->variant()).value;
                    if (not std::holds_alternative<value::Pack>(pack))
                        util::error(
                            "Expansion applied on a non-pack variable `" + expansion->pack->stringify() +
                            "\nWhich evaluated to: " + stringify(pack)
                        );

                    for (auto& elt : get<value::Pack>(pack)->values) {
                        types.push_back(validateValueType(elt));
                    }

                    continue;
                }
            }

            types.push_back(validateType(std::move(type)));
        }


        return {std::make_shared<type::Union>(std::move(types)), type::builtins::Type()};
    }



    ValueType operator()(const expr::Enum *enumeration) {


        auto members = std::make_shared<value::Members>();
        for (auto& [name, typ, expr] : enumeration->fields) {
            type::TypePtr type = typ;
            value::Value v;


            type = validateType(std::move(type));

            v = std::visit(*this, expr->variant()).value;

            typeCheck(v, type,
                "In class member assignment '" +
                name.stringify() + ": " + typ->text() + " = " + expr->stringify() +
                ": Type mis-match! Expected: " + type->text() + ", got: " + typeOf(v)->text()
            );

            const auto value = std::make_shared<value::Value>(v);
            addVar(name.name, name.var_ID, value, type);
            members->members.push_back({name, type, value});
        }


        value::Env captured;
        for (const auto& e : env) {
            for (const auto& [key, value] : e->env) captured.env[key] = value;
            for (const auto& [key, value] : e->nonpre_op_env) captured.nonpre_op_env[key] = value;
            for (const auto& [key, value] : e->prefix_op_env) captured.prefix_op_env[key] = value;
        }


        std::vector<type::EnumVariant> variants;
        variants.reserve(enumeration->variants.size());

        std::ranges::transform(
            enumeration->variants,
            std::back_inserter(variants),
            [this, enumeration, captured] (const expr::Enum::Variant& var) -> type::EnumVariant {
                return {
                    var.name,
                    var.types
                    | std::views::transform([this] (const auto& t) { return validateType(t); })
                    | std::ranges::to<std::vector>(),
                    std::make_shared<value::Fields>(enumeration->fields),
                    {},
                    captured,
                    current_space
                };
            }
        );

        std::vector<type::TypePtr> siblings;
        for (const auto& v : variants) siblings.push_back(std::make_shared<type::EnumVariant>(v));
        for (auto& v : variants) v.siblings = siblings;


        return {
            std::make_shared<type::Enum>(
                std::move(variants),
                std::make_shared<value::Fields>(std::move(enumeration->fields))
            ),
            type::builtins::Type()
        };
    }



    ValueType objectAccess(const value::Object& obj, const std::string& name) {
        const auto& found = std::ranges::find_if(obj.second->members, [&name] (const auto& member) { return get<0>(member).stringify() == name; });
        if (found == obj.second->members.end()) util::error("Name '" + name + "' doesn't exist in object: " + /*acc->var->*/ stringify(obj));


        const auto& type = get<type::TypePtr>(*found);
        auto& value = *get<value::ValuePtr>(*found);

        if (std::holds_alternative<expr::Closure>(value)) {
            auto& closure = get<expr::Closure>(value);
            closure.captureThis(obj);
        }

        return {value, type};
    }


    ValueType enumObjectAccess(const value::EnumObject& obj, const std::string& name) {
        const auto& found = std::ranges::find_if(obj.members->members, [&name] (const auto& member) { return get<0>(member).stringify() == name; });
        if (found == obj.members->members.end()) util::error("Name '" + name + "' doesn't exist in enum object: " + stringify(obj));


        const auto& type = get<type::TypePtr>(*found);
        auto& value = *get<value::ValuePtr>(*found);

        if (std::holds_alternative<expr::Closure>(value)) {
            auto& closure = get<expr::Closure>(value);
            closure.captureThis(obj);
        }

        return {value, type};
    }



    ValueType staticAccess(const type::Class& cls, const std::string& name) {

        const auto& found = std::ranges::find_if(
            cls.cls->blueprint->fields,
            [&name] (const auto& member) { return get<0>(member).stringify() == name; }
        );

        if (found == cls.cls->blueprint->fields.end()) util::error("Name '" + name + "' doesn't exist in class `" + /*acc->var->*/ cls.text() + '`');

        const auto& type = get<type::TypePtr>(*found);

        ScopeGuard sg{this, cls.cls->env.env};
        sg.addPrefixOps(cls.cls->env.prefix_op_env);
        sg.addOps(cls.cls->env.nonpre_op_env);
        auto value = typeCheck(std::visit(*this, get<expr::ExprPtr>(*found)->variant()).value, type);


        if (std::holds_alternative<expr::Closure>(value)) {
            auto& closure = get<expr::Closure>(value);
            closure.capture(cls.cls->env.env);
        }

        return {value, type};
    }


    ValueType enumAccess(const type::Enum& enm, const std::string& name) {
        const auto& found = std::ranges::find_if(
            enm.variants,
            [&name] (const auto& variant) {
                return variant.name == name;
            }
        );

        if (found == enm.variants.end()) util::error("Variant '" + name + "' doesn't exist in Enum `" + enm.text() + '`');


        return {
            std::make_shared<type::EnumVariant>(*found),
            type::builtins::Type()
        };
        // const auto& enum_value = get<type::Enum::EnumValue>(*found);
    }


    ValueType packAccess(const value::Pack& pack, const std::string& name) {
        // if (pack->values.empty()) return {value::makePack(), type::VariadicOf(type)};

        auto field_pack = value::makePack();
        for (const auto& value : pack->values) {
            if (not std::holds_alternative<value::Object>(value))
                util::error("Can't access a non-class type: " + value::stringify(value));

            const auto& object = get<value::Object>(value);

            auto iter = std::ranges::find_if(
                object.second->members,
                [&name] (const auto& member) {
                    return get<expr::Name>(member).name == name;
                }
            );


            if (iter == object.second->members.cend())
                util::error("Pack access coudn't find member `" + name + "` inside object: " + value::stringify(value));


            field_pack->values.push_back(*get<value::ValuePtr>(*iter));
        }


        auto type = typeOf(field_pack);

        return {std::move(field_pack), std::move(type)};
    }


    ValueType operator()(const expr::Access *acc) {
        // is this next `if` needed? Doesn't "self" already yield the object? why do I need a special case..

        // // in case user does self.xyz
        // if (auto var = dynamic_cast<const expr::Name*>(acc->var.get()); var and var->name == "self") {
        //     // I have a feeling this doesn't need to be checked here
        //     // it should already be checked in static analysis
        //     if (selves.empty()) util::error("Can't use 'self' outside of class scope: " + acc->stringify());

        //     const auto value = checkMemberInThisObject(acc->name);
        //     if (not value)
        //         util::error("Name '" + acc->name + "' not found in object '" + acc->var->stringify());

        //     return *value;
        // }


        auto left = std::visit(*this, acc->var->variant()).value;

        if (std::holds_alternative<type::TypePtr>(left)) {
            const auto& type = get<type::TypePtr>(left);
            if (auto cls = dynamic_cast<type::Class*>(type.get()))
                return staticAccess(*cls, acc->name);
            else if (auto enm = dynamic_cast<type::Enum*>(type.get()))
                return enumAccess(*enm, acc->name);


            util::error("Cannot access a non-object value: " + acc->stringify());
        }

        if (std::holds_alternative<value::Pack>(left)) return packAccess(get<value::Pack>(left), acc->name);

        if (std::holds_alternative<value::Object>(left))
            return objectAccess(get<value::Object>(left), acc->name);


        if (std::holds_alternative<value::EnumObject>(left))
            return enumObjectAccess(get<value::EnumObject>(left), acc->name);


        util::error("Can't access a non-class type: " + acc->stringify());
    }




    ValueType operator()(const expr::Cascade *cas) {
        if (const auto& var = getVar(cas->var_ID, liftName(cas)); var) return *var;

        return evalBlock(cas->lines);
    }



    NameSpace* matchChain(const std::vector<std::string>& names, NameSpace *space) {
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


    NameSpace* findNS(const std::vector<std::string>& names, const bool global_search_only) {
        if (names.empty()) return nullptr;

        if (not global_search_only) {
            for (const auto space : std::views::reverse(current_space)) {
                if (const auto s = matchChain(names, space)) return s;

                for (const auto& [_, ns] : space->children)
                    if (const auto s = matchChain(names, ns.get())) return s;
            }
        }


        for (const auto& [_, ns] : global_spaces)
            if (const auto s = matchChain(names, ns.get()))
                return s;



        util::error("Namespace `" + analysis::stringify(names) + "` not found!");
    }





    void addSpace(const std::string& name) {
        NameSpace* ns;
        if (current_space.empty()) {
            if (global_spaces.contains(name)) {
                ns = global_spaces[name].get();
            }
            else {
                ns = (global_spaces[name] = std::make_shared<NameSpace>(name)).get();
            }
        }
        else if (current_space.back()->children.contains(name)) {
            ns = current_space.back()->children[name].get();
        }
        else {
            ns = (current_space.back()->children[name] = std::make_shared<NameSpace>(name)).get();
        }

        current_space.push_back(ns);

        scope();
    }


    void popSpace() {
        unscope();
        current_space.pop_back();
    }





    ValueType operator()(const expr::Namespace *ns) {
        if (const auto& var = getVar(ns->var_ID, liftName(ns)); var) return *var;


        ScopeGuard sg{this};
        addSpace(ns->name);
        sg.addEnv(current_space.back()->members);

        util::Deferred d{[this] { popSpace(); }};

        // const auto ns_name = NSName(current_space);
        // if (namespaces.contains(ns_name)) sg.addEnv(namespaces.at(ns_name));

        if (ns->space.empty()) util::error("Empty namespaces not allowed: " + ns->stringify());

        value::Value value;
        type::TypePtr type;
        // execute all the expressions in the namespace
        for (const auto& expr : ns->space) {
            const auto [v, t] = std::visit(*this, expr->variant());
            value = std::move(v);
            type  = std::move(t);
        }



        // for (auto& [id, val] : env.back().env) {
            //     auto& [name, value, type] = val;
            //     // I know this name is not a reference since each class member is responsible for its members
            //     current_space.back()->members[id] = {{std::move(name)}, std::move(value), std::move(type)};
            // }

        // then add the variables that resulted from that execution
        current_space.back()->members = std::move(env).back()->env;
        current_space.back()->prefix_op_env = std::move(env).back()->prefix_op_env;
        current_space.back()->op_env = std::move(env).back()->nonpre_op_env;


        return {std::move(value), std::move(type)};
    }


    ValueType operator()(const expr::Use *use) {
        if (const auto& var = getVar(use->var_ID, liftName(use)); var) return *var;


        const auto space = findNS(use->spaces, use->global);

        // lexical scoping must've taken care of that!
        // if (not space->members.contains(use->name.ID)) util::error("Name `" + use->name.name + "` not found in space " + space->name);

        const auto& member = space->members.at(use->name.ID);

        const auto& value_ptr = get<value::ValuePtr>(member);
        const auto& type      = get< type::TypePtr>(member);

        addVar(use->name.name, use->name.ID, value_ptr, type::builtins::Any(), space);

        return {*value_ptr, type};
    }

    ValueType operator()(const expr::UseSpace *use) {
        if (const auto& var = getVar(use->var_ID, liftName(use)); var) return *var;

        const auto ns = findNS(use->spaces, use->global);

        // lexical scoping must've taken care of that
        // if (not namespaces.contains(space)) util::error("space '" + space + "' not found!");

        value::Value value;
        type::TypePtr type;
        for (const auto& [ID, t_v] : ns->members) {
            const auto& [name, value_ptr, type_ptr] = t_v;

            value = *value_ptr;
            type = type_ptr;

            // this any type should be `type_ptr`, but for some reason the language works fine without it  
            addVar(name.name, ID, value_ptr, type::builtins::Any(), ns);
        }


        // this gotta change and be bundled with ENV instead of being its own thing
        if (current_space.empty()) {
            for (const auto& [name, space] : ns->children) {
                global_spaces[name] = space;
            }
        }
        else for (const auto& [name, space] : ns->children) {
            current_space.back()->children[name] = space;
        }


        // `use space ns::;` always wil pull ALL OPS
        if (use->pull_ops) {
            for (const auto& [name, prefix_op] : ns->prefix_op_env) {
                env.back()->prefix_op_env[name] = prefix_op;
            }
            for (const auto& [name, op] : ns->op_env) {
                env.back()->nonpre_op_env[name] = op;
            }
        }



        return {value, type};
    }


    ValueType operator()(const expr::UseFix *use) {
        const auto ns = findNS(use->spaces, use->global);

        std::optional<value::Value> value;
        type::TypePtr type;

        switch (use->filter) {
            using enum token::TokenKind;

            case PREFIX:
                for (const auto& [name, prefix_op] : ns->prefix_op_env)
                    if (
                        prefix_op->type() == PREFIX and
                        (use->op_name.empty() or name == use->op_name)
                    ) {
                        env.back()->prefix_op_env[name] = prefix_op;
                        const auto *func = dynamic_cast<expr::Closure*>(prefix_op->funcs[0].get());

                        value = *func;
                        type = std::make_shared<type::Func>(func->type);
                    }
                break;

            case INFIX:
                for (const auto& [name, op] : ns->op_env)
                    if (
                        op->type() == INFIX and
                        (use->op_name.empty() or name == use->op_name)
                    ) {
                        env.back()->nonpre_op_env[name] = op;

                        const auto *func = dynamic_cast<expr::Closure*>(op->funcs[0].get());
                        value = *func;
                        type = std::make_shared<type::Func>(func->type);
                    }
                break;

            case SUFFIX:
                for (const auto& [name, op] : ns->op_env)
                    if (
                        op->type() == SUFFIX and
                        (use->op_name.empty() or name == use->op_name)
                    ) {
                        env.back()->nonpre_op_env[name] = op;

                        const auto *func = dynamic_cast<expr::Closure*>(op->funcs[0].get());
                        value = *func;
                        type = std::make_shared<type::Func>(func->type);
                    }
                break;

            case EXFIX:
                for (const auto& [name, prefix_op] : ns->prefix_op_env)
                    if (
                        prefix_op->type() == EXFIX and
                        (use->op_name.empty() or name == use->op_name)
                    ) {
                        const auto exfix = dynamic_cast<const expr::Exfix*>(prefix_op.get());

                        env.back()->prefix_op_env[exfix->name ] = prefix_op;
                        env.back()->nonpre_op_env       [exfix->name2] = prefix_op;


                        const auto *func = dynamic_cast<expr::Closure*>(prefix_op->funcs[0].get());
                        value = *func;
                        type = std::make_shared<type::Func>(func->type);
                    }
                break;

            case MIXFIX:
                for (const auto& [name, prefix_op] : ns->prefix_op_env) {
                    if (
                        prefix_op->type() == MIXFIX and
                        (use->op_name.empty() or name == use->op_name)
                    ) {
                        const auto mixfix = dynamic_cast<const expr::Operator*>(prefix_op.get());

                        env.back()->prefix_op_env[mixfix->name] = prefix_op;
                        for (const auto& sub_name : mixfix->rest) {
                            env.back()->nonpre_op_env[sub_name] = prefix_op;
                        }


                        const auto *func = dynamic_cast<expr::Closure*>(prefix_op->funcs[0].get());
                        value = *func;
                        type = std::make_shared<type::Func>(func->type);
                    }
                }

                for (const auto& [name, op] : ns->op_env) {
                    if (
                        op->type() == MIXFIX and
                        (use->op_name.empty() or name == use->op_name)
                    ) {
                        const auto mixfix = dynamic_cast<const expr::Operator*>(op.get());

                        env.back()->prefix_op_env[mixfix->name] = op;
                        for (const auto& sub_name : mixfix->rest) {
                            env.back()->nonpre_op_env[sub_name] = op;
                        }


                        const auto *func = dynamic_cast<expr::Closure*>(op->funcs[0].get());
                        value = *func;
                        type = std::make_shared<type::Func>(func->type);
                    }
                }
                break;

            case NONE:
                for (const auto& [name, prefix_op] : ns->prefix_op_env) {
                    if (use->op_name.empty() or name == use->op_name) {
                        env.back()->prefix_op_env[name] = prefix_op;

                        const auto *func = dynamic_cast<expr::Closure*>(prefix_op->funcs[0].get());
                        value = *func;
                        type = std::make_shared<type::Func>(func->type);
                    }
                }

                for (const auto& [name, op] : ns->op_env) {
                    if (use->op_name.empty() or name == use->op_name) {
                        env.back()->nonpre_op_env[name] = op;

                        const auto *func = dynamic_cast<expr::Closure*>(op->funcs[0].get());
                        value = *func;
                        type = std::make_shared<type::Func>(func->type);
                    }
                }
                break;


            default: util::error();
        }


        if (not value) util::error("Fix operator `use` directive didn't pull any operators into scope: " + use->stringify());

        return {*std::move(value), std::move(type)};
    }



    void addNamespaces(
        std::unordered_map<std::string, std::shared_ptr<NameSpace>>& spaces,
        const std::unordered_map<std::string, std::shared_ptr<NameSpace>>& new_spaces
    ) {
        for (const auto& [new_space_name, new_space] : new_spaces) {
            if (
                auto iter = std::ranges::find_if(
                    spaces,
                    [&new_space_name] (const auto& space) { return space.first == new_space_name; }
                );
                iter != spaces.cend()
            ) {
                for (auto& [id, val] : new_space->members)
                    spaces[new_space_name]->members[id] = std::move(val);

                addNamespaces((*iter).second->children, new_space->children);
            }
            // in this case, just push the new space with all its children
            else spaces[new_space_name] = new_space;

            // else spaces.push_back(new_space);
        }
    }

    static ValueType zenOfPie() {
        const std::string_view zen =  
R"(
           .-.           
   .-..   ( __)   .--.   
  /    \  (''")  /    \  
 ' .-,  ;  | |  |  .-. ; 
 | |  . |  | |  |  | | | 
 | |  | |  | |  |  |/  | 
 | |  | |  | |  |  ' _.' 
 | |  ' |  | |  |  .'.-. 
 | `-'  '  | |  '  `-' / 
 | \__.'  (___)  `.__.'  
 | |                     
(___)                    


The Zen of Pie, by Ali Almutawa Jr.

Express yourself.
Be unique, but still familiar.
Having the option is better than not.
More control to you.
You decide what operates.
null is void.
Break the rules.
Be whimzy, be quirky.
Code is art.
You're an artist..
not a good one,
but a great one.
Steal. Every. Idea.
Don't forget to have fun.
There are no mistakes with art.)";

        std::println("{}", zen);

        static bool twice = false;
        if (twice) {
            return {314, type::builtins::Int()};
        }
        else {
            twice = true;
            return {"", type::builtins::String()};
        }
    }


    ValueType operator()(const expr::Import *import) {
        if (const auto& var = getVar(import->var_ID, liftName(import)); var) return *var;

        if (import->path == "self") return zenOfPie();


        const auto path = auto{import->path}.replace_extension(".pie").string();
        const auto src = util::readFile(path);
        util::sources.insert({path, src});
        const token::Tokens tokens = lex::lex(std::move(src), true, std::move(path));
        if (tokens.empty()) util::error("Can't import an empty file!");

        Parser p{std::move(tokens), import->path};

        auto exprs = p.parse();



        const auto import_index = [this] -> size_t {
            if (import_indices.empty()) return 0;

            const auto index = import_indices[0];
            import_indices.erase(import_indices.begin());
            return index;
        }();

        analysis::SemanticalAnalysis ls{import_index};

        for (auto& expr : exprs)
            std::visit(ls, expr->variant());



        value::Value value;
        Visitor v{std::move(ls).indeces, ".", argv};

        for (size_t i{}; i < builtins::NAMES.size(); ++i)
            // reference the same global
            v.env.front()->env[i] = env.front()->env[i];

        for (const auto& expr : exprs)
            value = std::visit(v, std::move(expr)->variant()).value;


        addNamespaces(current_space.empty() ? global_spaces : current_space.back()->children, v.global_spaces);

        return {value, typeOf(value)};
    }


    ValueType operator()(const expr::SpaceAccess *sa) {
        // x::z` Don't need to check if `z` is inside space `x`.
        // Lexical Analysis should already have taken care of it

        // Assigning to qualified names doesn't assign to the stringification of the expression,
        // So, need to check for this.
        // if (const auto& var = getVar(sa->var_ID); var) return *var;

        const auto space = findNS(sa->spaces, sa->global);
        if (space) {
            const auto& member = space->members[sa->name.ID];
            return {*get<value::ValuePtr>(member), get<type::TypePtr>(member)};
        }

        // global access
        // we can deref since static analysis gurantees the variable existence
        return *getVar(sa->name.ID, LAZY(sa->name.name));

    }




    ValueType operator()(const expr::Match *m) {
        if (const auto& var = getVar(m->var_ID, liftName(m)); var) return *var;

        auto valuetype = std::visit(*this, m->expr->variant());

        for (const auto& kase : m->cases) {
            ScopeGuard sg{this};
            if (matchPattern<PatternMode::TEST>(LAZY(m->stringify()), kase.pattern.get(), valuetype)) {
                bool guard = true;
                if (kase.guard) {
                    const value::Value& cond = std::visit(*this, kase.guard->variant()).value;

                    if (not std::holds_alternative<bool>(cond)) {
                        std::println(std::cerr, "In guard: {}", kase.guard->stringify());
                        util::error("Case guard must evaluate to a boolean. Got '" + typeOf(cond)->text() + "' instead!");
                    }

                    guard = get<bool>(cond);
                }

                if (guard) return std::visit(*this, kase.body->variant());
            }
        }


        util::error("Match expression didn't match any pattern:\n" + m->stringify() + "\nWith object:\n" + stringify(valuetype.value));
    }


    ValueType operator()(const expr::Hole*) {
        util::error();
    }


    ValueType operator()(const expr::Syntax *syn) {
        if (const auto& var = getVar(syn->var_ID, liftName(syn)); var) return *var;


        if (syn->holes.empty()) return {syn->expr->variant(), type::builtins::Syntax()};


        // code goes in as it is, and a few kinds of values go in as literals
        expr::Fillings fillings;
        for (const auto& hole : syn->holes) {
            auto name = hole->expr->stringify();

            if (fillings.contains(name)) continue;

            // what its expression is bound to, or else what it evaluates to.
            // a plain name has to be bound.
            // a hole where a param is declared (`(\p) => ...`) never got an ID, so it's always looked up by name
            const value::Value value = [&] {
                const auto id = hole->var_ID == -1 ? std::to_underlying(analysis::SemanticalAnalysis::ReservedIDs::DYNAMIC) : hole->var_ID;
                if (const auto var = getVar(id, LAZY(name)); var) return var->value;
                if (const auto var = dynamicLookup(name   ); var) return var->value;

                if (dynamic_cast<const expr::Name*>(hole->expr.get()))
                    util::error("Hole `" + hole->stringify() + "` has nothing to fill it with!");

                return std::visit(*this, hole->expr->variant()).value;
            }();



            const auto toCode = [this, &hole] (const value::Value& value) -> expr::ExprPtr {
                if (std::holds_alternative<expr::Node>(value))
                    return expr::ExprPtr{expr::ExprPtr{}, expr::toExpr(get<expr::Node>(value))}; // non-owning!

                // return std::make_shared<expr::Syntax>();
                if (std::holds_alternative<BigInt     >(value)) return std::make_shared<expr::Num   >(stringify(value)       , hole->span);
                if (std::holds_alternative<double     >(value)) return std::make_shared<expr::Num   >(stringify(value)       , hole->span);
                if (std::holds_alternative<bool       >(value)) return std::make_shared<expr::Bool  >(get<bool>(value)       , hole->span);
                if (std::holds_alternative<std::string>(value)) return std::make_shared<expr::String>(get<std::string>(value), hole->span);

                util::error("Can't fill a hole with a non-syntax. Got: " + stringify(value));
            };

            if (not hole->pack) {
                fillings[name] = toCode(value);
                continue;
            }

            // a rest hole takes a pack or a list, and is filled with a `List` of all of it
            const value::Elements* elements = nullptr;
            if      (std::holds_alternative<value::Pack>(value)) elements = get<value::Pack>(value).get();
            else if (std::holds_alternative<value::List>(value)) elements = get<value::List>(value).elts.get();
            else util::error("Rest hole `" + hole->stringify() + "` can only be filled with a pack or a list. Got: " + stringify(value));

            auto list = std::make_shared<expr::List>();
            for (const auto& element : elements->values) list->elements.push_back(toCode(element));

            fillings[name] = std::move(list);
        }

        auto code = expr::fill(syn->expr, fillings);

        spliced_code.push_back(code);
        return {code->variant(), type::builtins::Syntax()};
    }


    ValueType operator()(const expr::Type* type) {
        if (const auto& var = getVar(type->var_ID, liftName(type)); var) return *var;

        return {validateType(type->type), type::builtins::Type()};
    };


    void handleLoop(
        expr::Expr *body,
        expr::unpack::Pattern *var,
        expr::Expr *kind,
        expr::Expr *els,
        std::invocable<expr::Node> auto handle,
        const auto& expr_str
    ) {

        enum class Type { NONE = 0, INT, BOOL, LIST, TUPLE, STR, PACK, OBJECT };
        const auto classify = [](const value::Value& v) {
            if (std::holds_alternative<BigInt          >(v)) return Type::INT   ;
            if (std::holds_alternative<bool            >(v)) return Type::BOOL  ;
            if (std::holds_alternative<  std::string   >(v)) return Type::STR   ;
            if (std::holds_alternative<value::List     >(v)) return Type::LIST  ;
            if (std::holds_alternative<value::Tuple    >(v)) return Type::TUPLE  ;
            if (std::holds_alternative<value::Pack     >(v)) return Type::PACK  ;
            if (std::holds_alternative<value::Object   >(v)) return Type::OBJECT; // iterators

            return Type::NONE;
        };

        ScopeGuard sg{this};

        // push
        const auto current_counter = loop_counter;

        if (constexpr auto CREATE_NEW_VAR = true; kind) {
            const auto& [kind_value, kind_type] = std::visit(*this, kind->variant());

            switch (classify(kind_value)) {
                // for loop
                case Type::INT: {
                    const auto limit = get<BigInt>(kind_value);
                    if (limit <= 0) {
                        if (not els) util::error("Loop which didn't run doesn't have else branch: " + expr_str());
                        handle(els->variant());
                        return;
                    }


                    if (var) {

                        for (loop_counter = 0; loop_counter < limit; ++loop_counter) {
                            continued = false;

                            bindPattern<CREATE_NEW_VAR>(expr_str, var, {loop_counter, type::builtins::Int()});

                            handle(body->variant());

                            if (broken) break;
                            // if (continued) continue;
                        }
                    }
                    else for (loop_counter = 0; loop_counter < limit; ++loop_counter) {
                        continued = false;

                        addVar(
                            "_",
                            std::to_underlying(analysis::SemanticalAnalysis::ReservedIDs::UNNAMED),
                            std::make_shared<value::Value>(loop_counter),
                            type::builtins::Int()
                        );
                        handle(body->variant());

                        if (broken) break;
                    }

                } break;

                // while loop
                case Type::BOOL: {
                    if (not get<bool>(kind_value)) {
                        if (not els) util::error("Loop which didn't run doesn't have else branch: " + expr_str());
                        handle(els->variant());
                        return;
                    }

                    if (auto cond = kind_value; var) {
                        for (loop_counter = 0; get<bool>(cond); ++loop_counter) {
                            continued = false;

                            bindPattern<CREATE_NEW_VAR>(expr_str, var, {loop_counter, type::builtins::Int()});

                            handle(body->variant());


                            if (broken) break;
                            // if (continued) continue;

                            cond = std::visit(*this, kind->variant()).value;
                            if (not std::holds_alternative<bool>(cond))
                                util::error(
                                    "While loop condition changed type from Bool to: " + 
                                    stringify(cond) +
                                    "\nWhich is of type: " + typeOf(cond)->text()
                                );
                        }

                    }
                    else for (loop_counter = 0; get<bool>(cond); ++loop_counter) {
                        continued = false;

                        addVar(
                            "_",
                            std::to_underlying(analysis::SemanticalAnalysis::ReservedIDs::UNNAMED),
                            std::make_shared<value::Value>(loop_counter),
                            type::builtins::Int()
                        );
                        handle(body->variant());

                        if (broken) break;

                        cond = std::visit(*this, kind->variant()).value;
                        if (not std::holds_alternative<bool>(cond))
                            util::error(
                                "While loop condition changed type from Bool to: " + 
                                stringify(cond) +
                                "\nWhich is of type: " + typeOf(cond)->text()
                            );
                    }
                } break;

                case Type::LIST: {
                    const auto& list = get<value::List>(kind_value);
                    if (list.elts->values.empty()) {
                        if (not els) util::error("Loop which didn't run doesn't have else branch: " + expr_str());
                        handle(els->variant());
                        return;
                    }


                    auto list_type = type::isList(kind_type); // this is effectively a cast
                    // a place for the type to live in so that it doesn't "die" before `list_type`
                    type::TypePtr memory;
                    if (not list_type) {
                        memory = typeOf(kind_value);
                        list_type = type::isList(memory);
                    }

                    if (var) {
                        for (const auto& elt : list.elts->values) {
                            continued = false;

                            bindPattern<CREATE_NEW_VAR>(expr_str, var, {elt, list_type->type});

                            handle(body->variant());

                            if (broken) break;
                        }

                    }
                    else for ([[maybe_unused]] const auto& elt : list.elts->values) {
                        continued = false;

                        addVar(
                            "_",
                            std::to_underlying(analysis::SemanticalAnalysis::ReservedIDs::UNNAMED),
                            std::make_shared<value::Value>(elt),
                            list_type->type
                        );
                        handle(body->variant());

                        if (broken) break;
                    }
                } break;

                case Type::TUPLE: {
                    const auto& tuple = get<value::Tuple>(kind_value);
                    if (tuple.elts->values.empty()) {
                        if (not els) util::error("Loop which didn't run doesn't have else branch: " + expr_str());
                        handle(els->variant());
                        return;
                    }


                    auto tuple_type = type::isTuple(kind_type); // this is effectively a cast
                    // a place for the type to live in so that it doesn't "die" before `list_type`
                    type::TypePtr memory;
                    if (not tuple_type) {
                        memory = typeOf(kind_value);
                        tuple_type = type::isTuple(memory);
                    }

                    if (var) {
                        for (const auto& [elt, type] : std::views::zip(tuple.elts->values, tuple_type->types)) {
                            continued = false;

                            bindPattern<CREATE_NEW_VAR>(expr_str, var, {elt, type});

                            handle(body->variant());

                            if (broken) break;
                        }

                    }
                    else for (const auto& [elt, type] : std::views::zip(tuple.elts->values, tuple_type->types)) {
                        continued = false;

                        addVar(
                            "_",
                            std::to_underlying(analysis::SemanticalAnalysis::ReservedIDs::UNNAMED),
                            std::make_shared<value::Value>(elt),
                            type
                        );
                        handle(body->variant());

                        if (broken) break;
                    }
                } break;


                case Type::STR: {
                    const auto& str = get<std::string>(kind_value);
                    if (str.empty()) {
                        if (not els) util::error("Loop which didn't run doesn't have else branch: " + expr_str());
                        handle(els->variant());
                        return;
                    }


                    if (var) {
                        for (const auto& elt : str) {
                            continued = false;

                            bindPattern<CREATE_NEW_VAR>(expr_str, var, {std::string{elt}, type::builtins::String()});

                            handle(body->variant());

                            if (broken) break;
                        }

                    }
                    else for ([[maybe_unused]] const auto& elt : str) {
                        continued = false;

                        addVar(
                            "_",
                            std::to_underlying(analysis::SemanticalAnalysis::ReservedIDs::UNNAMED),
                            std::make_shared<value::Value>(elt),
                            type::builtins::String()
                        );
                        handle(body->variant());

                        if (broken) break;
                    }
                } break;

                case Type::PACK: {
                    const auto& pack = get<value::Pack>(kind_value);
                    if (pack->values.empty()) {
                        if (not els) util::error("Loop which didn't run doesn't have else branch: " + expr_str());
                        handle(els->variant());
                        return;
                    }


                    auto pack_type = type::isVariadic(kind_type);
                    // a place for the type to live in so that it doesn't "die" before `list_type`
                    type::TypePtr memory;
                    if (not pack_type) {
                        memory = typeOf(kind_value);
                        pack_type = type::isVariadic(memory);
                    }

                    if (var) {

                        for (const auto& elt : pack->values) {
                            continued = false;

                            bindPattern<CREATE_NEW_VAR>(expr_str, var, {elt, pack_type->type});

                            handle(body->variant());

                            if (broken) break;
                        }

                    }
                    else for ([[maybe_unused]] const auto& elt : pack->values) {
                        continued = false;

                        addVar(
                            "_",
                            std::to_underlying(analysis::SemanticalAnalysis::ReservedIDs::UNNAMED),
                            std::make_shared<value::Value>(elt),
                            pack_type->type
                        );
                        handle(body->variant());

                        if (broken) break;
                    }
                } break;

                case Type::OBJECT: {
                    const auto& obj = get<value::Object>(kind_value);

                    // const auto& next_it    = std::ranges::find_if(obj.second->members, [](const auto& p) { return p.first.name == "next";    });
                    // const auto& hasNext_it = std::ranges::find_if(obj.second->members, [](const auto& p) { return p.first.name == "hasNext"; });
                    // if (next_it == obj.second->members.cend() or hasNext_it == obj.second->members.cend())
                    //     error("Object in loop: " + loop->stringify() + "\ndoesn't follow the iterator protocol!");


                    // // I know objectAccess errors if the accessee is not found, but more specific err messages are nicer
                    const value::Value hasNext = objectAccess(obj, "hasNext").value;
                    const value::Value    next = objectAccess(obj,    "next").value;

                    if (not std::holds_alternative<expr::Closure>(hasNext) or not std::holds_alternative<expr::Closure>(next))
                        util::error("Object in loop: " + expr_str() + " doesn't follow the iterator protocol!");

                    const auto& hasNext_func = get<expr::Closure>(hasNext);
                    const auto&    next_func = get<expr::Closure>(next   );

                    expr::Call hasNext_call{std::make_shared<expr::Closure>(hasNext_func)};
                    expr::Call    next_call{std::make_shared<expr::Closure>(   next_func)};

                    if (var) {


                        value::Value cond = std::visit(*this, hasNext_call.variant()).value;
                        if (not std::holds_alternative<bool>(cond))
                            util::error("Method `hasNext` did not produce a boolean value: " + hasNext_call.stringify() + "\nwhich is required in order to follow the iterator protocol!");

                        while(get<bool>(cond)) {
                            continued = false;

                            bindPattern<CREATE_NEW_VAR>(expr_str, var, std::visit(*this, next_call.variant()));

                            handle(body->variant());

                            if (broken) break;

                            cond = std::visit(*this, hasNext_call.variant()).value;
                            if (not std::holds_alternative<bool>(cond))
                                util::error("Method `hasNext` did not produce a boolean value: " + hasNext_call.stringify() + "\nwhich is required in order to follow the iterator protocol!");
                        }
                    }
                    else {
                        value::Value cond = std::visit(*this, hasNext_call.variant()).value;
                        if (not std::holds_alternative<bool>(cond))
                            util::error("Method `hasNext` did not produce a boolean value: " + hasNext_call.stringify() + "\nwhich is required in order to follow the iterator protocol!");

                        while(get<bool>(cond)) {
                            continued = false;

                            auto [elt, type] = std::visit(*this, next_call.variant());

                            addVar(
                                "_",
                                std::to_underlying(analysis::SemanticalAnalysis::ReservedIDs::UNNAMED),
                                std::make_shared<value::Value>(std::move(elt)),
                                std::move(type)
                            );

                            handle(body->variant());

                            if (broken) break;

                            cond = std::visit(*this, hasNext_call.variant()).value;
                            if (not std::holds_alternative<bool>(cond))
                                util::error("Method `hasNext` did not produce a boolean value: " + hasNext_call.stringify() + "\nwhich is required in order to follow the iterator protocol!");
                        }
                    }


                } break;

                case Type::NONE:
                    util::error("Loop type no supported: " + expr_str());
            }
        }
        // loop till break
        else if (var) {
            continued = false;

            for (loop_counter = 0; ; ++loop_counter) {
                bindPattern<CREATE_NEW_VAR>(expr_str, var, {loop_counter, type::builtins::Int()});

                handle(body->variant());

                if (broken) break;
            }

        }
        else for (loop_counter = 0; ; ++loop_counter) {
            continued = false;

            handle(body->variant());

            if (broken) break;
        }

        // pop
        loop_counter = current_counter;

        broken = continued = false;
    }



    ValueType operator()(const expr::Loop *loop) {
        if (const auto& var = getVar(loop->var_ID, liftName(loop)); var) return *var;

        value::Value value;
        type::TypePtr type;

        handleLoop(
            loop->body.get(),
            loop->var.get(),
            loop->kind.get(),
            loop->els.get(),
            [this, &value, &type] (expr::Node node) {
                auto valuetype = std::visit(*this, std::move(node));
                value = std::move(valuetype).value;
                type  = std::move(valuetype).type ;
            },
            liftName(loop)
        );

        return {std::move(value), std::move(type)};
    }


    ValueType operator()(const expr::ListComp *comp) {
        if (const auto& var = getVar(comp->var_ID, liftName(comp)); var) return *var;


        auto list = value::makeList();


        if (comp->guard)
            handleLoop(
                comp->body.get(),
                comp->var.get(),
                comp->kind.get(),
                nullptr,
                [this, comp, &list, &guard = comp->guard] (expr::Node node) {
                    auto g = std::visit(*this, guard->variant());
                    if (not std::holds_alternative<bool>(g.value))
                        util::error("Comprehension guard didn't yield a boolean: " + comp->stringify());

                    if (get<bool>(g.value))
                        list.elts->values.push_back(std::visit(*this, std::move(node)).value);
                },
                liftName(comp)
            );
        else
            handleLoop(
                comp->body.get(),
                comp->var.get(),
                comp->kind.get(),
                nullptr,
                [this, &list] (expr::Node node) {
                    list.elts->values.push_back(std::visit(*this, std::move(node)).value);
                },
                liftName(comp)
            );


        auto type = typeOf(list);
        return {std::move(list), std::move(type)};
    }


    ValueType operator()(const expr::MapComp *comp) {
        if (const auto& var = getVar(comp->var_ID, liftName(comp)); var) return *var;


        auto map = value::makeMap();

        expr::ExprPtr pair = std::make_shared<expr::List>(
            std::vector<expr::ExprPtr>{comp->body1, comp->body2}
        );


        if (comp->guard)
            handleLoop(
                pair.get(),
                comp->var.get(),
                comp->kind.get(),
                nullptr,
                [this, comp, &map, &guard = comp->guard] (expr::Node node) {
                    auto g = std::visit(*this, guard->variant());
                    if (not std::holds_alternative<bool>(g.value))
                        util::error("Comprehension guard didn't yield a boolean: " + comp->stringify());


                    if (get<bool>(g.value)) {
                        auto valuetype = std::visit(*this, std::move(node));

                        auto& list = get<value::List>(valuetype.value);
                        map.items->map.insert_or_assign(std::move(list.elts->values[0]), std::move(list.elts->values[1]));
                    }
                },
                liftName(comp)
            );
        else
            handleLoop(
                pair.get(),
                comp->var.get(),
                comp->kind.get(),
                nullptr,
                [this, &map] (expr::Node node) {
                    auto valuetype = std::visit(*this, std::move(node));

                    auto& list = get<value::List>(valuetype.value);
                    map.items->map.insert_or_assign(std::move(list.elts->values[0]), std::move(list.elts->values[1]));
                },
                liftName(comp)
            );


        auto type = typeOf(map);
        return {std::move(map), std::move(type)};
    }


    ValueType operator()(const expr::Break *brake) {
        broken = true;
        if (brake->expr) return std::visit(*this, brake->expr->variant());
        // if (brake->expr) return eval(brake->expr);

        util::error();
        // return loop_counter;
    }

    ValueType operator()(const expr::Continue *cont) {
        continued = true;

        if (cont->expr) return std::visit(*this, cont->expr->variant());

        return {loop_counter, type::builtins::Int()};
    }


    //* only added to differentiate between expressions such as: 1 + 2 and (1 + 2)
    ValueType operator()(const expr::Grouping *g) {
        if (const auto& var = getVar(g->var_ID, liftName(g)); var) return *var;

        return std::visit(*this, g->expr->variant());
    }


    static void checkNoSyntaxType(const std::vector<expr::ExprPtr>& funcs) {
        for (const auto& func : funcs) {
            const auto& closure = dynamic_cast<const expr::Closure*>(func.get());
            for (
                const auto& param :closure->params
            ) {
                if (
                    std::holds_alternative<expr::Closure::RegularParam>(param)
                    and get<expr::Closure::RegularParam>(param).is_syntax
                ) 
                    util::error("Cannot have a 'Syntax' paramater in an overload set!");
            }
        }
        return;
    }

    expr::Closure* resolveOverloadSet(
        const std::string& name,
        const std::vector<expr::ExprPtr>& funcs,
        // const std::vector< type::TypePtr >& types,
        const std::vector<value::Value>& values
    ) {

        if (funcs.size() == 1) return dynamic_cast<expr::Closure*>(funcs[0].get());

        std::vector<expr::Closure*> set;

        // std::vector<type::TypePtr> types;
        // types.reserve(values.size());
        // for (const auto& v : values) types.push_back(validateType(typeOf(v)));


        for (const auto& func : funcs) {
            auto closure = dynamic_cast<expr::Closure*>(func.get());

            bool found = true;
            for (const auto& [arg_value, param_type] : std::views::zip(values, closure->type.params)) {
                if (not param_type->typeCheck(this, arg_value, validateType(typeOf(arg_value)))) {
                    found = false;
                    break;
                }
            }

            if (found) set.push_back(closure);
        }


        if (set.size() > 1) {
            // remove the functions that take Any's to favour the concrete functions rather than "templates"
            std::erase_if(set, [] (const expr::Closure *c) { return std::ranges::all_of(c->type.params, &type::isAny); });
        }


        if (set.empty())
            util::error("No overload was found in overload set of operator: " + name);
        else if (set.size() != 1)
            util::error("Could not resolve overload set for operator: " + name);

        return set[0];
    }



    const value::Value& checkReturnType(const value::Value& ret, const type::TypePtr return_type, const std::source_location& location = std::source_location::current()) {

        typeCheck(ret, return_type,
            "Type mis-match! Function return type expected: " +
            return_type->text() + ", got: " + typeOf(ret)->text(),
            location
        );

        // if (not (*return_type >= *type_of_return_value))
        //     error<except::TypeMismatch>(
        //         "Type mis-match! Function return type expected: " +
        //         return_type->text() + ", got: " + type_of_return_value->text(),
        //         location
        //     );


        return ret;
    }

    ValueType operator()(const expr::UnaryOp *up) {
        if (const auto& var = getVar(up->var_ID, liftName(up)); var) return *var;


        const auto& op = findPrefixOp(up->op);
        expr::Closure* func;
        value::Environment args_env;

        if (op->funcs.size() == 1) {
            func = dynamic_cast<expr::Closure*>(op->funcs[0].get());

            if (std::holds_alternative<expr::unpack::PatternPtr>(func->params[0])) {
                func->type.params[0] = validateType(std::move(func)->type.params[0]);
                const auto arg = std::visit(*this, up->expr->variant());

                typeCheck(arg.value, func->type.params[0],
                    "Type mis-match! Prefix operator '" + up->op + 
                    "' expected: " + func->type.params[0]->text() +
                    ", got: " + up->expr->stringify() + "\nwhich evaluated to: "
                    + stringify(arg.value) + "\nwhich is of type" + typeOf(arg.value)->text()
                );

                constexpr auto INFERRED = true;
                bindPattern<INFERRED>(liftName(up->expr.get()), get<expr::unpack::PatternPtr>(func->params[0]).get(), std::move(arg));
            }
            else {
                auto& regular_param = get<expr::Closure::RegularParam>(func->params[0]);

                if (regular_param.is_syntax) {
                    args_env[regular_param.ID] = {
                        {regular_param.expr->stringify()},
                        std::make_shared<value::Value>(up->expr->variant()),
                        type::builtins::Syntax()
                    };
                }
                else {
                    func->type.params[0] = validateType(std::move(func)->type.params[0]);
                    const auto arg = std::visit(*this, up->expr->variant()).value;

                    typeCheck(arg, func->type.params[0],
                        "Type mis-match! Prefix operator '" + up->op + 
                        "' expected: " + func->type.params[0]->text() +
                        ", got: " + stringify(arg) + " which is " + typeOf(arg)->text()
                    );

                    args_env[regular_param.ID] = {{regular_param.expr->stringify()}, std::make_shared<value::Value>(arg), func->type.params[0]}; //? fixed
                }

                //* maybe should use Syntax() instead of Any() for all operators?
            }
        }
        else { // do selection based on type
            checkNoSyntaxType(op->funcs);

            value::Value arg = std::visit(*this, up->expr->variant()).value;

            func = resolveOverloadSet(op->OpName(), op->funcs, {arg});


            bindParam(func->params[0], {std::move(arg), func->type.params[0]}, args_env);
            // args_env[func->params[0].ID] = {{func->params[0].expr->stringify()}, std::make_shared<value::Value>(arg), func->type.params[0]};
        }


        if (func->self) selves.push_back(*func->self);
        util::Deferred d1{[this, cond = static_cast<bool>(func->self)] { if (cond) selves.pop_back(); }};

        auto old_spaces = std::move(current_space);
        current_space = std::move(func->spaces);
        util::Deferred d2{[this, &old_spaces, func] {
            func->spaces = std::move(current_space);
            current_space = std::move(old_spaces);
        }};


        ScopeGuard sg{this, args_env};

        value::Value ret;
        if (not dynamic_cast<expr::Block*>(func->body.get())) {
            ret = std::visit(*this, func->body->variant()).value;

            if (std::holds_alternative<expr::Closure>(ret))
                captureEnvForReturnedClosure(get<expr::Closure>(ret));
        }
        else ret = std::visit(*this, func->body->variant()).value; // capturing logic will be done by the scope's visitor

        if (func->self and std::holds_alternative<expr::Closure>(ret)) {
            auto& f = get<expr::Closure>(ret);
            f.captureThis(*func->self);
        }

        checkReturnType(ret, func->type.ret);
        return {ret, func->type.ret};
    }



    ValueType operator()(const expr::BinOp *bp) {
        if (const auto& var = getVar(bp->var_ID, liftName(bp)); var) return *var;


        const auto& op = findOp(bp->op);
        expr::Closure* func;
        value::Environment args_env;


        // LHS
        if (op->funcs.size() == 1) {
            func = dynamic_cast<expr::Closure*>(op->funcs[0].get());


            if (std::holds_alternative<expr::unpack::PatternPtr>(func->params[0])) {
                func->type.params[0] = validateType(std::move(func)->type.params[0]);
                const auto arg = std::visit(*this, bp->lhs->variant());

                typeCheck(arg.value, func->type.params[0],
                    "Type mis-match! Infix operator '" + bp->op + 
                    "' expected: " + func->type.params[0]->text() +
                    ", got: " + bp->lhs->stringify() + "\nwhich evaluated to: "
                    + stringify(arg.value) + "\nwhich is of type" + typeOf(arg.value)->text()
                );

                constexpr auto INFERRED = true;
                bindPattern<INFERRED>(liftName(bp->lhs.get()), get<expr::unpack::PatternPtr>(func->params[0]).get(), std::move(arg));
            }
            else {
                auto& regular_param = get<expr::Closure::RegularParam>(func->params[0]);

                if (regular_param.is_syntax) {
                    args_env[regular_param.ID] = {
                        {regular_param.expr->stringify()},
                        std::make_shared<value::Value>(bp->lhs->variant()),
                        type::builtins::Syntax()
                    };
                }
                else {
                    func->type.params[0] = validateType(std::move(func)->type.params[0]);

                    const value::Value arg1 = std::visit(*this, bp->lhs->variant()).value;

                    typeCheck(arg1, func->type.params[0],
                        "Type mis-match! Infix operator '" + bp->op + 
                        "', parameter '" + regular_param.expr->stringify() +
                        "' expected: " + func->type.params[0]->text() +
                        ", got: " + stringify(arg1) + " which is " + typeOf(arg1)->text()
                    );

                    args_env[regular_param.ID] = {{regular_param.expr->stringify()}, std::make_shared<value::Value>(arg1), func->type.params[0]};
                }
            }



            // RHS
            if (std::holds_alternative<expr::unpack::PatternPtr>(func->params[1])) {
                func->type.params[1] = validateType(std::move(func)->type.params[1]);
                auto arg = std::visit(*this, bp->rhs->variant());

                typeCheck(arg.value, func->type.params[1],
                    "Type mis-match! Infix operator '" + bp->op + 
                    "' expected: " + func->type.params[1]->text() +
                    ", got: " + bp->rhs->stringify() + "\nwhich evaluated to: "
                    + stringify(arg.value) + "\nwhich is of type" + typeOf(arg.value)->text()
                );

                constexpr auto INFERRED = true;
                bindPattern<INFERRED>(liftName(bp->rhs.get()), get<expr::unpack::PatternPtr>(func->params[1]).get(), std::move(arg));
            }
            else {
                auto& regular_param = get<expr::Closure::RegularParam>(func->params[1]);

                if (regular_param.is_syntax) {
                    args_env[regular_param.ID] = {
                        {regular_param.expr->stringify()},
                        std::make_shared<value::Value>(bp->rhs->variant()),
                        type::builtins::Syntax()
                    };
                }
                else {
                    func->type.params[1] = validateType(std::move(func)->type.params[1]);

                    const value::Value arg1 = std::visit(*this, bp->rhs->variant()).value;

                    typeCheck(arg1, func->type.params[1],
                        "Type mis-match! Infix operator '" + bp->op + 
                        "', parameter '" + regular_param.expr->stringify() +
                        "' expected: " + func->type.params[1]->text() +
                        ", got: " + stringify(arg1) + " which is " + typeOf(arg1)->text()
                    );

                    args_env[regular_param.ID] = {{regular_param.expr->stringify()}, std::make_shared<value::Value>(arg1), func->type.params[1]};
                }
            }


            // // OLD RHS
            // if (func->params[1].is_syntax) {
            //     args_env[func->params[1].ID] = {
            //         {func->params[1].expr->stringify()},
            //         std::make_shared<value::Value>(bp->lhs->variant()),
            //         type::builtins::Syntax()
            //     };
            // }
            // else {
            //     func->type.params[1] = validateType(std::move(func)->type.params[1]);

            //     const value::Value arg2 = std::visit(*this, bp->rhs->variant()).value;

            //     typeCheck(arg2, func->type.params[1],
            //         "Type mis-match! Infix operator '" + bp->op + 
            //         "', parameter '" + func->params[1].expr->stringify() +
            //         "' expected: " + func->type.params[1]->text() +
            //         ", got: " + stringify(arg2) + " which is " + typeOf(arg2)->text()
            //     );

            //     args_env[func->params[1].ID] = {{func->params[1].expr->stringify()}, std::make_shared<value::Value>(arg2), func->type.params[1]};
            // }
        }
        else {
            checkNoSyntaxType(op->funcs);

            const value::Value arg1  = std::visit(*this, bp->lhs->variant()).value;
            const value::Value arg2  = std::visit(*this, bp->rhs->variant()).value;

            func = resolveOverloadSet(op->OpName(), op->funcs, {arg1, arg2});


            bindParam(func->params[0], {std::move(arg1), func->type.params[0]}, args_env);
            bindParam(func->params[1], {std::move(arg2), func->type.params[1]}, args_env);
            // args_env[func->params[0].ID] = {{func->params[0].expr->stringify()}, std::make_shared<value::Value>(arg1), func->type.params[0]};
            // args_env[func->params[1].ID] = {{func->params[1].expr->stringify()}, std::make_shared<value::Value>(arg2), func->type.params[1]};
        }


        // !for binary fold
        // value::Value ret;
        // if (not dynamic_cast<expr::Block*>(func->body.get())) {
        //     ret = std::visit(*this, func->body->variant());

        //     if (std::holds_alternative<expr::Closure>(ret)) {
        //         captureEnvForReturnedClosure(get<expr::Closure>(ret));
        //     }
        // }
        // else ret = std::visit(*this, func->body->variant());

        // if (func->self and std::holds_alternative<expr::Closure>(ret)) {
        //     const auto& f = get<expr::Closure>(ret);
        //     f.captureThis(*func->self);
        // }


        if (func->self) selves.push_back(*func->self);
        util::Deferred d1{[this, cond = static_cast<bool>(func->self)] { if (cond) selves.pop_back(); }};

        auto old_spaces = std::move(current_space);
        current_space = std::move(func->spaces);
        util::Deferred d2{[this, &old_spaces, func] {
            func->spaces = std::move(current_space);
            current_space = std::move(old_spaces);
        }};


        ScopeGuard sg{this, args_env};

        value::Value ret;
        if (not dynamic_cast<expr::Block*>(func->body.get())) {
            ret = std::visit(*this, func->body->variant()).value;

            if (std::holds_alternative<expr::Closure>(ret))
                captureEnvForReturnedClosure(get<expr::Closure>(ret));
        }
        else ret = std::visit(*this, func->body->variant()).value;

        if (func->self and std::holds_alternative<expr::Closure>(ret)) {
            auto& f = get<expr::Closure>(ret);
            f.captureThis(*func->self);
        }

        checkReturnType(ret, func->type.ret);
        return {ret, func->type.ret};
        // return checkReturnType(std::visit(*this, func->body->variant()), func->type.ret);
    }


    ValueType operator()(const expr::PostOp *pp) {
        if (const auto& var = getVar(pp->var_ID, liftName(pp)); var) return *var;


        const auto& op = findOp(pp->op);
        expr::Closure* func;
        value::Environment args_env;

        if (op->funcs.size() == 1) {
            func = dynamic_cast<expr::Closure*>(op->funcs[0].get());

            if (std::holds_alternative<expr::unpack::PatternPtr>(func->params[0])) {
                func->type.params[0] = validateType(std::move(func)->type.params[0]);
                const auto arg = std::visit(*this, pp->expr->variant());

                typeCheck(arg.value, func->type.params[0],
                    "Type mis-match! Suffix operator '" + pp->op + 
                    "' expected: " + func->type.params[0]->text() +
                    ", got: " + pp->expr->stringify() + "\nwhich evaluated to: "
                    + stringify(arg.value) + "\nwhich is of type" + typeOf(arg.value)->text()
                );

                constexpr auto INFERRED = true;
                bindPattern<INFERRED>(liftName(pp->expr.get()), get<expr::unpack::PatternPtr>(func->params[0]).get(), std::move(arg));
            }
            else {
                auto& regular_param = get<expr::Closure::RegularParam>(func->params[0]);

                if (regular_param.is_syntax) {
                    args_env[regular_param.ID] = {
                        {regular_param.expr->stringify()},
                        std::make_shared<value::Value>(pp->expr->variant()),
                        type::builtins::Syntax()
                    };
                }
                else {
                    func->type.params[0] = validateType(std::move(func)->type.params[0]);
                    const auto arg = std::visit(*this, pp->expr->variant()).value;

                    typeCheck(arg, func->type.params[0],
                        "Type mis-match! Suffix operator '" + pp->op + 
                        "', parameter '" + regular_param.expr->stringify() +
                        "' expected: " + func->type.params[0]->text() +
                        ", got: " + stringify(arg) + " which is " + typeOf(arg)->text()
                    );

                    args_env[regular_param.ID] = {{regular_param.expr->stringify()}, std::make_shared<value::Value>(arg), func->type.params[0]}; //? fixed
                }

                //* maybe should use Syntax() instead of Any() for all operators?
            }

            // if (func->params[0].is_syntax) {
            //     args_env[func->params[0].ID] = {
            //         {func->params[0].expr->stringify()},
            //         std::make_shared<value::Value>(pp->expr->variant()),
            //         type::builtins::Syntax()
            //     };
            // }
            // else {
            //     func->type.params[0] = validateType(std::move(func)->type.params[0]);
            //     const value::Value arg = std::visit(*this, pp->expr->variant()).value;

            //     typeCheck(arg, func->type.params[0],
            //         "Type mis-match! Suffix operator '" + pp->op + 
            //         "', parameter '" + func->params[0].expr->stringify() +
            //         "' expected: " + func->type.params[0]->text() +
            //         ", got: " + stringify(arg) + " which is " + typeOf(arg)->text()
            //     );

            //     args_env[func->params[0].ID] = {{func->params[0].expr->stringify()}, std::make_shared<value::Value>(arg), func->type.params[0]}; //? fixed
            // }
        }
        else {
            checkNoSyntaxType(op->funcs);

            value::Value arg  = std::visit(*this, pp->expr->variant()).value;

            func = resolveOverloadSet(op->OpName(), op->funcs, {arg});


            bindParam(func->params[0], {std::move(arg), func->type.params[0]}, args_env);
            // args_env[func->params[0].ID] = {{func->params[0].expr->stringify()}, std::make_shared<value::Value>(arg), func->type.params[0]};
        }


        if (func->self) selves.push_back(*func->self);
        util::Deferred d1{[this, cond = static_cast<bool>(func->self)] { if (cond) selves.pop_back(); }};

        auto old_spaces = std::move(current_space);
        current_space = std::move(func->spaces);
        util::Deferred d2{[this, &old_spaces, func] {
            func->spaces = std::move(current_space);
            current_space = std::move(old_spaces);
        }};


        ScopeGuard sg{this, args_env};

        value::Value ret;
        if (not dynamic_cast<expr::Block*>(func->body.get())) {
            ret = std::visit(*this, func->body->variant()).value;

            if (std::holds_alternative<expr::Closure>(ret))
                captureEnvForReturnedClosure(get<expr::Closure>(ret));
        }
        else ret = std::visit(*this, func->body->variant()).value;

        if (func->self and std::holds_alternative<expr::Closure>(ret)) {
            auto& f = get<expr::Closure>(ret);
            f.captureThis(*func->self);
        }

        checkReturnType(ret, func->type.ret);
        return {ret, func->type.ret};
        // return checkReturnType(std::visit(*this, func->body->variant()), func->type.ret);
    }



    ValueType operator()(const expr::CircumOp *cp) {
        if (const auto& var = getVar(cp->var_ID, liftName(cp)); var) return *var;

        const auto& op = findPrefixOp(cp->op1);
        expr::Closure* func;
        value::Environment args_env;

        if (op->funcs.size() == 1) {
            func = dynamic_cast<expr::Closure*>(op->funcs[0].get());

            if (std::holds_alternative<expr::unpack::PatternPtr>(func->params[0])) {
                func->type.params[0] = validateType(std::move(func)->type.params[0]);
                const auto arg = std::visit(*this, cp->expr->variant());

                typeCheck(arg.value, func->type.params[0],
                    "Type mis-match! Suffix operator `" + cp->op1 + " : " + cp->op2 +
                    "` expected: " + func->type.params[0]->text() +
                    ", got: " + cp->expr->stringify() + "\nwhich evaluated to: "
                    + stringify(arg.value) + "\nwhich is of type" + typeOf(arg.value)->text()
                );

                constexpr auto INFERRED = true;
                bindPattern<INFERRED>(liftName(cp->expr.get()), get<expr::unpack::PatternPtr>(func->params[0]).get(), std::move(arg));
            }
            else {
                auto& regular_param = get<expr::Closure::RegularParam>(func->params[0]);

                if (regular_param.is_syntax) {
                    args_env[regular_param.ID] = {
                        {regular_param.expr->stringify()},
                        std::make_shared<value::Value>(cp->expr->variant()),
                        type::builtins::Syntax()
                    };
                }
                else {
                    func->type.params[0] = validateType(std::move(func)->type.params[0]);
                    const auto arg = std::visit(*this, cp->expr->variant()).value;

                    typeCheck(arg, func->type.params[0],
                        "Type mis-match! Suffix operator `" + cp->op1 + " : " + cp->op2 +
                        "` parameter '" + regular_param.expr->stringify() +
                        "' expected: " + func->type.params[0]->text() +
                        ", got: " + stringify(arg) + " which is " + typeOf(arg)->text()
                    );

                    args_env[regular_param.ID] = {{regular_param.expr->stringify()}, std::make_shared<value::Value>(arg), func->type.params[0]}; //? fixed
                }

                //* maybe should use Syntax() instead of Any() for all operators?
            }


            // if (func->params[0].is_syntax) {
            //     args_env[func->params[0].ID] = {
            //         {func->params[0].expr->stringify()},
            //         std::make_shared<value::Value>(cp->expr->variant()),
            //         type::builtins::Syntax()
            //     };
            // }
            // else {
            //     func->type.params[0] = validateType(std::move(func)->type.params[0]);

            //     const value::Value arg = std::visit(*this, cp->expr->variant()).value;

            //     typeCheck(arg, func->type.params[0],
            //         "Type mis-match! Exfix operator '" + cp->op1 + 
            //         "', parameter '" + func->params[0].expr->stringify() +
            //         "' expected: " + func->type.params[0]->text() +
            //         ", got: " + stringify(arg) + " which is " + typeOf(arg)->text()
            //     );

            //     args_env[func->params[0].ID] = {{func->params[0].expr->stringify()}, std::make_shared<value::Value>(arg), func->type.params[0]}; //? fixed
            // }
        }
        else {
            checkNoSyntaxType(op->funcs);

            value::Value arg  = std::visit(*this, cp->expr->variant()).value;

            func = resolveOverloadSet(op->OpName(), op->funcs, {arg});

            bindParam(func->params[0], {std::move(arg), func->type.params[0]}, args_env);
            // args_env[func->params[0].ID] = {{func->params[0].expr->stringify()}, std::make_shared<value::Value>(arg), func->type.params[0]};
        }


        if (func->self) selves.push_back(*func->self);
        util::Deferred d1{[this, cond = static_cast<bool>(func->self)] { if (cond) selves.pop_back(); }};

        auto old_spaces = std::move(current_space);
        current_space = std::move(func->spaces);
        util::Deferred d2{[this, &old_spaces, func] {
            func->spaces = std::move(current_space);
            current_space = std::move(old_spaces);
        }};


        ScopeGuard sg{this, args_env};

        value::Value ret;
        if (not dynamic_cast<expr::Block*>(func->body.get())) {
            ret = std::visit(*this, func->body->variant()).value;

            if (std::holds_alternative<expr::Closure>(ret))
                captureEnvForReturnedClosure(get<expr::Closure>(ret));
        }
        else ret = std::visit(*this, func->body->variant()).value;

        if (func->self and std::holds_alternative<expr::Closure>(ret)) {
            auto& f = get<expr::Closure>(ret);
            f.captureThis(*func->self);
        }

        checkReturnType(ret, func->type.ret);
        return {ret, func->type.ret};
        // return checkReturnType(std::visit(*this, func->body->variant()), func->type.ret);
    };


    ValueType operator()(const expr::OpCall *oc) {
        if (const auto& var = getVar(oc->var_ID, liftName(oc)); var) return *var;



        auto& op = [this, oc] -> auto& { // const std::unique_ptr<expr::Fix>&
            if (opsContain(oc->first)) return findOp(oc->first);
            return findPrefixOp(oc->first);
        }();

        expr::Closure* func;
        value::Environment args_env;

        const auto op_name = op->OpName();

        if (op->funcs.size() == 1) {

            func = dynamic_cast<expr::Closure*>(op->funcs[0].get());

            // this may be not needed
            // if (oc->exprs.size() != func->params.size()) error();

            for (
                const auto& [arg_expr, param, param_type]
                :
                std::views::zip(oc->exprs, func->params, func->type.params)
            ) {


                if (std::holds_alternative<expr::unpack::PatternPtr>(param)) {
                    auto validated_type = validateType(param_type);
                    const auto arg = std::visit(*this, arg_expr->variant());

                    typeCheck(arg.value, validated_type,
                        "Type mis-match! Prefix operator `" + op_name + 
                        // "`\nParameter: " + "" +
                        "` expected: " + validated_type->text() +
                        ", got: " + arg_expr->stringify() + "\nwhich evaluated to: "
                        + stringify(arg.value) + "\nwhich is of type" + typeOf(arg.value)->text()
                    );

                    constexpr auto INFERRED = true;
                    bindPattern<INFERRED>(liftName(arg_expr.get()), get<expr::unpack::PatternPtr>(param).get(), std::move(arg));
                }
                else {
                    auto& regular_param = get<expr::Closure::RegularParam>(param);

                    if (regular_param.is_syntax) {
                        args_env[regular_param.ID] = {
                            {regular_param.expr->stringify()},
                            std::make_shared<value::Value>(arg_expr->variant()),
                            type::builtins::Syntax()
                        };
                    }
                    else {
                        param_type = validateType(std::move(param_type));

                        auto arg = std::visit(*this, arg_expr->variant()).value;

                        typeCheck(arg, param_type,
                            "Type mis-match! Parameter '" +
                            op_name + "' expected type: " + param_type->text() + ", got: " + typeOf(arg)->text()
                        );

                        args_env[regular_param.ID] = {{regular_param.expr->stringify()}, std::make_shared<value::Value>(std::move(arg)), param_type};
                    }
                }
            }
        }
        else {
            checkNoSyntaxType(op->funcs);

            std::vector<value::Value> args;
            // std::vector<type::TypePtr> types;
            for (const auto& expr : oc->exprs) {
                args.push_back(std::visit(*this, expr->variant()).value);
                // types.push_back(validateType(typeOf(args.back())));
                // // types.back() = validateType(std::move(types).back());
            }

            func = resolveOverloadSet(op->OpName(), op->funcs, args);

            for (const auto& [param, arg, type] : std::views::zip(func->params, args, func->type.params))
                bindParam(param, {arg, type}, args_env);

            // for (const auto& [param, arg, type] : std::views::zip(func->params, args, func->type.params))
            //     args_env[param.ID] = {{param.expr->stringify()}, std::make_shared<value::Value>(arg), type};
        }


        if (func->self) selves.push_back(*func->self);
        util::Deferred d1{[this, cond = static_cast<bool>(func->self)] { if (cond) selves.pop_back(); }};

        auto old_spaces = std::move(current_space);
        current_space = std::move(func->spaces);
        util::Deferred d2{[this, &old_spaces, func] {
            func->spaces = std::move(current_space);
            current_space = std::move(old_spaces);
        }};


        ScopeGuard sg{this, args_env};

        value::Value ret;
        if (not dynamic_cast<expr::Block*>(func->body.get())) {
            ret = std::visit(*this, func->body->variant()).value;

            if (std::holds_alternative<expr::Closure>(ret))
                captureEnvForReturnedClosure(get<expr::Closure>(ret));
        }
        else ret = std::visit(*this, func->body->variant()).value;

        if (func->self and std::holds_alternative<expr::Closure>(ret)) {
            auto& f = get<expr::Closure>(ret);
            f.captureThis(*func->self);
        }

        checkReturnType(ret, func->type.ret);
        return {ret, func->type.ret};
    }

    std::optional<value::Value> objectIsCallable(const value::Object& obj) {
        for (const auto& [name, type, value] : obj.second->members) {
            if (name.name == "call" and type::isFunction(typeOf(*value))) {
                get<expr::Closure>(*value).captureThis(obj);
                return *value;
            }
        }

        return {};
    };



    ValueType operator()(const expr::Call *call) {
        if (const auto& var = getVar(call->var_ID, liftName(call)); var) return *var;

        const auto args = call->args;


        // for pack expansions at call site (there could be multiple of em)
        // i.e: func(args1..., "Hi", "hello", args2..., args3...).
        // we MUST expand before doing anything else
        // so that we can know if this is gonna be a
        // full function call or a curried call
        // if we can get the length of the pack before expanding it
        // the problem will be solved, and we'll even be able to allow
        // packs of syntax type: ...Syntax
        // for now, this is a hard problem for me
        // ===== ^^^ old ==== vvv new
        // so now that I added `Syntax` literals..
        // this problem is mostly solved?
        // but I still don't know if I wanna add implicit syntax or not
        // ===== ^^^ new old ==== vvv new new
        // I added implicit syntax
        // not sure how that affects this...:)
        // I am not schizophrenic
        // ==== ^^^ old new old ==== vvv new new new
        // I added a method `expandArgs`. Use it for every future reference + refactor this code :))
        std::vector<std::pair<size_t, std::vector<value::Value>>> expand_at;
        for (size_t i{}; i < args.size(); ++i) {
            if (const auto expand = dynamic_cast<const expr::Expansion*>(args[i].get())) {
                const value::Value pack = std::visit(*this, expand->pack->variant()).value;

                if (not std::holds_alternative<value::Pack>(pack))
                    util::error("Expansion applied on a non-pack variable: " + args[i]->stringify());

                expand_at.push_back({i, get<value::Pack>(pack)->values});
            }
        }


        auto [var, type] = std::visit(*this, call->func->variant());
        if (std::holds_alternative<value::BuiltinFunction>(var)) { // that dumb lol. but now it works

            // if (isBuiltin(name))
            auto value = evaluateBuiltin(
                call, 
                std::move(args),
                std::move(expand_at),
                std::move(call)->named_args,
                std::move(get<value::BuiltinFunction>(var))
            );
            auto type = typeOf(value);

            return {std::move(value), std::move(type)};
        }

        if (std::holds_alternative<type::TypePtr>(var)) {
            // todo
            if (not call->named_args.empty()) util::error("");

            return {constructorCall(call, var), get<type::TypePtr>(var)};
            // return {constructorCall(call, var), var};
        }


        if (std::holds_alternative<expr::Closure>(var)) {
            return closureCall(call, get<expr::Closure>(std::move(var)), std::move(args), std::move(expand_at));
        }


        if (std::holds_alternative<value::Object>(var)) {
            const auto& obj = get<value::Object>(var);
            if (const auto callable = objectIsCallable(obj); callable) {
                return closureCall(call, get<expr::Closure>(*std::move(callable)), std::move(args), std::move(expand_at));
            }
        }


        if (std::holds_alternative<expr::Node>(var)) {
            if (not args.empty()) util::error("Cannot pass arguments to syntax objects: " + call->stringify());

            return std::visit(*this, get<expr::Node>(var));
        }


        if (args.empty()) return {var, type};

        // if (args.size() == 1) {       // set
        //     const auto val = std::visit(*this, args[0]->variant());

        //     #if 0
        //         addVar(stringify(var), val, typeOf(val));
        //     #else
        //         addVar(call->func->stringify(), call->func->ID, val, typeOf(val));
        //     #endif

        //     return var;
        // }

        util::error("Can't pass arguments to values!");
    }



    struct ScopeGuard; // forward declaring so the below function knows about it


    void variadicCall(
        const expr::Closure& func,
        std::vector<std::pair<expr::Closure::Param, type::TypePtr>> pos_params,
        std::vector<expr::ExprPtr> defaults,
        std::vector<std::pair<size_t, std::vector<value::Value>>> expand_at,
        std::vector<pie::expr::ExprPtr> args,
        const size_t args_size,
        ScopeGuard& sg,
        value::Environment& args_env,
        [[maybe_unused]] const auto& expr_str
    ) {
        const size_t P = pos_params.size();
        const size_t F = P - defaults.size();
        const size_t v = std::distance(
            pos_params.begin(),
            std::ranges::find_if(pos_params, [] (const auto& e) { return type::isVariadic(e.second); })
        );

        const size_t variadic_size = args_size > P - 1 ? args_size - (P - 1) : 0;
        const size_t k = args_size - variadic_size;
        const bool variadic_uses_default = v >= F and variadic_size == 0 and k <= v;


        const auto findType = [&func] (const size_t p, const type::TypePtr& type) {
            // it doesn't matter if there are multiple arguments with this name
            // `validateType` will choose the lastly-bounded one
            // we just need to proof that A parameter exists in order to call `validateType`
            for (size_t i{}; i <= p; ++i) {
                if (std::holds_alternative<expr::Closure::RegularParam>(func.params[i])) {
                    const auto& param = get<expr::Closure::RegularParam>(func.params[i]);

                    if (type->involvesT(type::Expr{std::make_shared<expr::Name>(param.expr->stringify(), util::SourceSpan{})}))
                        return true;
                }
                // else; // todo: handle unpackmeters
            }

            // // look in the arguments env (from a partially evaluated function that yielded this function)
            // for (const auto& [key, _] : func.args_env)
            for (const auto& [_, obj] : func.envs.env.env) {
                const auto& [name, __, ___] = obj;
                if (type->involvesT(type::Expr{std::make_shared<expr::Name>(name.name, util::SourceSpan{})})) {
                    return true;
                }
            }

            return false;
        };


        // argument cursor: yields the next positional value, flattening expansions
        size_t arg_index{}, curr_expansion{}, pack_index{};
        const auto nextArg = [&] (const bool syntax = false) -> value::Value {
            const auto at_expansion = [&] {
                return curr_expansion < expand_at.size() and arg_index == expand_at[curr_expansion].first;
            };

            while (at_expansion() and expand_at[curr_expansion].second.empty()) {
                ++arg_index;
                ++curr_expansion;
            }

            if (at_expansion()) {
                auto& vals = expand_at[curr_expansion].second;
                value::Value val = std::move(vals[pack_index++]);
                if (pack_index == vals.size()) { ++arg_index; ++curr_expansion; pack_index = 0; }
                return val;
            }

            const auto& expr = args[arg_index++];
            value::Value val;
            if (syntax) val = expr->variant();
            else        val = std::visit(*this, expr->variant()).value;
            return val;
        };

        const auto evalDefault = [this, &defaults, F] (const size_t i, const bool syntax) {
            const auto& expr = defaults[i - F];
            value::Value val;
            if (syntax) val = expr->variant();
            else        val = std::visit(*this, expr->variant()).value;
            return val;
        };


        for (size_t i{}; i < P; ++i) {
            auto& [param, type] = pos_params[i];
            type = type->clone();

            if (findType(i, type)) {
                ScopeGuard type_sg{this, func.envs.env.env, args_env};
                type = validateType(std::move(type));
            }

            if (i == v) {
                auto pack = value::makePack();

                if (variadic_uses_default)
                    pack->values.push_back(checkArg(evalDefault(i, false), type, param));
                else
                    for (size_t j{}; j < variadic_size; ++j)
                        pack->values.push_back(checkArg(nextArg(), type, param));

                if (pack->values.empty()) { // kept from your original empty-pack handling
                    value::Environment sg_env;
                    bindParam(param, {value::makePack(), type}, sg_env);
                    sg.addEnv(std::move(sg_env));
                }

                // bindArg(param, std::move(pack), std::move(type));
                bindParam(param, {std::move(pack), std::move(type)}, args_env);
                continue;
            }

            const size_t rank = i - (i > v); // position among non-variadic params
            const bool syntax = isSyntaxParam(param);

            value::Value val = rank < k ? nextArg(syntax) : evalDefault(i, syntax);
            if (not syntax) val = checkArg(std::move(val), type, param);

            // bindArg(param, std::move(val), std::move(type));
            bindParam(param, {std::move(val), std::move(type)}, args_env);
        }
    }


    // sets up the arguments
    void 
    regularCall(
        const expr::Closure& func,
        std::vector<std::pair<expr::Closure::Param, type::TypePtr>> pos_params,
        std::vector<expr::ExprPtr> defaults,
        std::vector<std::pair<size_t, std::vector<value::Value>>> expand_at,
        const std::vector<pie::expr::ExprPtr>& args,
        const size_t args_size,
        value::Environment& args_env,
        const auto& expr_str
    ) {

        const auto findType = [&func] (const size_t p, const type::TypePtr& type) {
            // it doesn't matter if there are multiple arguments with this name
            // even if `validateType` will always choose the lastly-bounded one
            // we just need to proof that A parameter exists in order to call `validateType`
            for (size_t i{}; i <= p; ++i) {
                if (std::holds_alternative<expr::Closure::RegularParam>(func.params[i])) {
                    const auto& param = get<expr::Closure::RegularParam>(func.params[i]);

                    if (type->involvesT(type::Expr{std::make_shared<expr::Name>(param.expr->stringify(), util::SourceSpan{})})) {
                        return true;
                    }
                }
            }

            // look in the arguments env (from a partially evaluated function that yielded this function)

            // for (const auto& [key, _] : func.args_env)
            for (const auto& [_, obj] : func.envs.env.env) {
                const auto& [name, __, ___] = obj;
                if (type->involvesT(type::Expr{std::make_shared<expr::Name>(name.name, util::SourceSpan{})})) {
                    return true;
                }
            }

            return false;
        };

        for (size_t i{}, p{}, curr{}; p < args_size; ++p, ++i) {

            if (curr < expand_at.size() and i == expand_at[curr].first) {
                for (auto& val : expand_at[curr++].second) {
                    auto& [sid, type] = pos_params[p];

                    // const auto& [param_expr, id, is_syntax] = sid;

                    if (std::holds_alternative<expr::Closure::RegularParam>(sid)) {
                        const auto& [param_expr, id, is_syntax] = get<expr::Closure::RegularParam>(sid);

                        if (findType(p, type)) {
                            // ScopeGuard sg{this, func.args_env, args_env};
                            ScopeGuard sg{this, func.envs.env.env, args_env};
                            type = validateType(std::move(type));
                        }

                        ++p; // important to do after findType call!


                        val = typeCheck(val, type,
                            "Type mis-match! Parameter '" + param_expr->stringify() +
                            "' expected type: " + type->text() +
                            ", got: " + typeOf(val)->text()
                        );

                        if (std::holds_alternative<expr::Closure>(val))
                            captureEnvForPassedClosure(get<expr::Closure>(val));


                        // sg.addEnv({{name, {std::make_shared<value::Value>(val), type}}});
                        args_env[id] = {{param_expr->stringify()}, std::make_shared<value::Value>(std::move(val)), std::move(type)};
                    }
                    else {
                        constexpr auto INFERRED = true;

                        const auto& pattern = get<expr::unpack::PatternPtr>(sid);

                        val = typeCheck(val, type,
                            "Type mis-match! Parameter '" + expr::unpack::stringifyPattern(pattern.get()) +
                            "' expected type: " + type->text() +
                            ", got: " + typeOf(val)->text()
                        );


                        if (std::holds_alternative<expr::Closure>(val))
                            captureEnvForPassedClosure(get<expr::Closure>(val));


                        ScopeGuard sg{this}; // to store the vars bindPattern will add
                        bindPattern<INFERRED>(expr_str, pattern.get(), {std::move(val), std::move(type)});

                        for (auto& [id, space_ref] : env.back()->env) {
                            auto& [ref, value, type] = space_ref;
                            args_env[id] = {{std::move(ref).name}, std::move(value), std::move(type)};
                        }
                    }
                }
                --p; // the parameter index will have gone one too far. bring it back
            }
            else {
                auto& [sid, type] = pos_params[p];
                if (findType(p, type)) {
                    // ScopeGuard sg{this, func.args_env, args_env};
                    ScopeGuard sg{this, func.envs.env.env, args_env};
                    type = validateType(std::move(type));
                }

                const auto& expr = args[i];

                // const auto& [param_expr, id, is_syntax] = sid;
                if (std::holds_alternative<expr::Closure::RegularParam>(sid)) {
                    const auto& [param_expr, id, is_syntax] = get<expr::Closure::RegularParam>(sid);

                    auto name = param_expr->stringify();

                    value::Value value;
                    if (is_syntax) {
                        value = expr->variant();
                    }
                    else {
                        value = std::visit(*this, expr->variant()).value;

                        value = typeCheck(value, type,
                            "Type mis-match! Parameter '" + name + "' expected type: " + type->text() + ", got: " + typeOf(value)->text()
                        );

                        if (std::holds_alternative<expr::Closure>(value))
                            captureEnvForPassedClosure(get<expr::Closure>(value));
                    }

                    args_env[id] = {{name}, std::make_shared<value::Value>(std::move(value)), std::move(type)};
                }
                else {
                    constexpr auto INFERRED = true;
                    const auto& pattern = get<expr::unpack::PatternPtr>(sid);

                    auto value = std::visit(*this, expr->variant()).value;
                    value = typeCheck(value, type,
                        "Type mis-match! Unpackmeter `" + expr::unpack::stringifyPattern(pattern.get()) +
                        "` expected type: " + type->text() +
                        "\nGot expression: " + expr->stringify() +
                        " which evaluated to: " + value::stringify(value) +
                        ", which is of type: " + typeOf(value)->text()
                    );

                    if (std::holds_alternative<expr::Closure>(value))
                        captureEnvForPassedClosure(get<expr::Closure>(value));


                    ScopeGuard sg{this}; // to store the vars bindPattern will add
                    bindPattern<INFERRED>(expr_str, pattern.get(), {std::move(value), std::move(type)});

                    for (auto& [id, space_ref] : env.back()->env) {
                        auto& [ref, value, type] = space_ref;

                        args_env[id] = {{std::move(ref).name}, std::move(value), std::move(type)};
                    }
                }
            }
        }


        // processing default values
        // const auto defaults_size = func.defaults.size();
        const auto defaults_size = defaults.size();
        const auto params_size = pos_params.size();
        const auto overlap = args_size + defaults_size - params_size;
        for (size_t i = args_size; i < params_size; ++i) {
            auto& [sid, type] = pos_params[i];

            if (findType(i, type)) {
                // ScopeGuard sg{this, func.args_env, args_env};
                ScopeGuard sg{this, func.envs.env.env, args_env};
                type = validateType(std::move(type));
            }

            // const auto& expr = func.defaults[overlap + (i - args_size)];
            const auto& expr = defaults[overlap + (i - args_size)];

            // const auto& [param_expr, id, is_syntax] = sid;
            if (std::holds_alternative<expr::Closure::RegularParam>(sid)) {
                const auto& [param_expr, id, is_syntax] = get<expr::Closure::RegularParam>(sid);

                auto name = param_expr->stringify();

                value::Value value;
                if (is_syntax) {
                    value = expr->variant();
                }
                else {
                    value = std::visit(*this, expr->variant()).value;

                    value = typeCheck(value, type,
                        "Type mis-match! Parameter '" + name + "' expected type: " + type->text() + ", got: " + typeOf(value)->text()
                    );

                    if (std::holds_alternative<expr::Closure>(value))
                        captureEnvForPassedClosure(get<expr::Closure>(value));
                }

                args_env[id] = {{name}, std::make_shared<value::Value>(std::move(value)), std::move(type)};
            }
            else {
                constexpr auto INFERRED = true;
                const auto& pattern = get<expr::unpack::PatternPtr>(sid);

                auto value = std::visit(*this, expr->variant()).value;
                value = typeCheck(value, type,
                    "Type mis-match! Unpackmeter `" + expr::unpack::stringifyPattern(pattern.get()) +
                    "` expected type: " + type->text() +
                    "\nGot expression: " + expr->stringify() +
                    " which evaluated to: " + value::stringify(value) +
                    ", which is of type: " + typeOf(value)->text()
                );

                if (std::holds_alternative<expr::Closure>(value))
                    captureEnvForPassedClosure(get<expr::Closure>(value));


                ScopeGuard sg{this}; // to store the vars bindPattern will add
                bindPattern<INFERRED>(expr_str, pattern.get(), {std::move(value), std::move(type)});

                for (auto& [id, space_ref] : env.back()->env) {
                    auto& [ref, value, type] = space_ref;

                    args_env[id] = {{std::move(ref).name}, std::move(value), std::move(type)};
                }
            }
        }
    }




    static void narrowClosureType(expr::Closure& closure, const type::Func& declared) {
        std::vector<type::TypePtr> positional = declared.pos_params;
        positional.insert(positional.end(), declared.params.begin(), declared.params.end());
 
 

        std::vector<expr::Closure::Param> dropped_params;
        std::vector<type::TypePtr>        dropped_types;
        std::vector<expr::ExprPtr>        dropped_defaults;
 
        while (closure.pos_params.size() + closure.params.size() > positional.size()) {
            auto& params   = closure.params.empty() ? closure.pos_params      : closure.params;
            auto& types    = closure.params.empty() ? closure.type.pos_params : closure.type.params;
            auto& defaults = closure.params.empty() ? closure.pos_defaults    : closure.defaults;
 
            // front, so they stay in their original order
            dropped_params  .insert(dropped_params  .begin(), std::move(params  .back()));
            dropped_types   .insert(dropped_types   .begin(), std::move(types   .back()));
            dropped_defaults.insert(dropped_defaults.begin(), std::move(defaults.back()));
 
            params  .pop_back();
            types   .pop_back();
            defaults.pop_back();
        }
 

        // before any hidden from an earlier conversion, those came after these
        closure.hidden_params  .insert(closure.hidden_params  .begin(), dropped_params  .begin(), dropped_params  .end());
        closure.hidden_types   .insert(closure.hidden_types   .begin(), dropped_types   .begin(), dropped_types   .end());
        closure.hidden_defaults.insert(closure.hidden_defaults.begin(), dropped_defaults.begin(), dropped_defaults.end());
 
 

        // keyword-only params the type doesn't name
        for (size_t i{}; i < closure.kw_params.size(); ) {
            if (std::ranges::find(declared.kw_names, closure.type.kw_names[i]) != declared.kw_names.end()) {
                ++i;
                continue;
            }
 
            closure.hidden_params  .push_back(std::move(closure.kw_params[i]));
            closure.hidden_types   .push_back(std::move(closure.type.kw_params[i]));
            closure.hidden_defaults.push_back(std::move(closure.kw_defaults[i]));
 
            closure.kw_params     .erase(closure.kw_params     .begin() + i);
            closure.type.kw_params.erase(closure.type.kw_params.begin() + i);
            closure.type.kw_names .erase(closure.type.kw_names .begin() + i);
            closure.kw_defaults   .erase(closure.kw_defaults   .begin() + i);
        }
 
 
        // what's left
        for (size_t i{}; i < positional.size(); ++i) {
            if (i < closure.type.pos_params.size()) closure.type.pos_params[i] = positional[i];
            else closure.type.params[i - closure.type.pos_params.size()] = positional[i];
        }
 
        for (const auto& [name, type] : std::views::zip(declared.kw_names, declared.kw_params)) {
            const auto it = std::ranges::find(closure.type.kw_names, name);
            closure.type.kw_params[it - closure.type.kw_names.begin()] = type;
        }
 
        closure.type.ret = declared.ret;
    }




    static size_t argsSize(
        const std::vector<pie::expr::ExprPtr>& args,
        const std::vector<std::pair<size_t, std::vector<value::Value>>>& expand_at
    ) {
        return args.size()
        + std::ranges::fold_left( // plus the expansions
            expand_at, 
            size_t{}, 
            [] (const auto& acc, const auto& elt) { return acc + elt.second.size(); }
        ) 
        - expand_at.size(); // minus redundant packs (already expanded)
    }



    static bool isSyntaxParam(const expr::Closure::Param& sid) {
        return std::holds_alternative<expr::Closure::RegularParam>(sid)
            and get<expr::Closure::RegularParam>(sid).is_syntax;
    }



    // returns params that weren't passed by name, in declaration order,
    // and the variadic's index among them (nullopt if there isn't one, or it was passed by name)
    static auto positionalParams(
        const std::vector<expr::Closure::Param>& params,
        const std::vector<type::TypePtr>& params_types,
        const std::optional<size_t> variadic_index,
        auto named_args, // copy since we erase from it
        const size_t pos_only // the first `pos_only` params can't be named.
    ) {
        std::vector<std::pair<expr::Closure::Param, type::TypePtr>> pos_params;
        std::optional<size_t> pos_variadic;

        for (size_t i{}; i < params.size(); ++i) {
            const auto& param = params[i];

            // patterns are always positional
            if (i >= pos_only and std::holds_alternative<expr::Closure::RegularParam>(param)) {
                const auto name = get<expr::Closure::RegularParam>(param).expr->stringify();
                if (named_args.contains(name)) {
                    named_args.erase(name); // only the first param with this name is taken
                    continue;
                }
            }

            // apparently this is false when nullopt
            if (i == variadic_index) pos_variadic = pos_params.size();
            pos_params.emplace_back(param, params_types[i]);
        }

        return std::pair{std::move(pos_params), pos_variadic};
    }


    static bool findType(const expr::Closure& func, const size_t p, const type::TypePtr& type) {
        // it doesn't matter if there are multiple arguments with this name
        // `validateType` will choose the lastly-bounded one
        // we just need to proof that A parameter exists in order to call `validateType`
        for (size_t i{}; i <= p; ++i) {
            if (std::holds_alternative<expr::Closure::RegularParam>(func.params[i])) {
                const auto& param = get<expr::Closure::RegularParam>(func.params[i]);

                if (type->involvesT(type::Expr{std::make_shared<expr::Name>(param.expr->stringify(), util::SourceSpan{})}))
                    return true;
            }
            else { // unpackmeter: check every name the pattern binds, including inside packs
                bool involved = false;
                expr::unpack::forEachName(get<expr::unpack::PatternPtr>(func.params[i]).get(), [&] (const expr::ExprPtr& name) {
                    if (type->involvesT(type::Expr{std::make_shared<expr::Name>(name->stringify(), util::SourceSpan{})}))
                        involved = true;
                });

                if (involved) return true;
            }
        }

        // look in the arguments env (from a partially evaluated function that yielded this function)
        for (const auto& [_, obj] : func.envs.env.env) {
            const auto& [name, __, ___] = obj;
            if (type->involvesT(type::Expr{std::make_shared<expr::Name>(name.name, util::SourceSpan{})}))
                return true;
        }

        return false;
    }



    value::Value checkArg(value::Value val, const type::TypePtr& type, const expr::Closure::Param& param) {
        val = typeCheck(val, type,
            "Type mis-match! Parameter '" + stringifyParam(param) + "' expected type: " + type->text() +
            ", got: " + typeOf(val)->text()
        );

        if (std::holds_alternative<expr::Closure>(val))
            captureEnvForPassedClosure(get<expr::Closure>(val));

        return val;
    }



    void bindNamedArgs(const expr::Call* call, const expr::Closure& func, value::Environment& args_env) {
        for (const auto& [name, expr] : call->named_args) {
            type::TypePtr type;
            ssize_t id{};

            for (const auto& [p, t] : std::views::zip(func.params, func.type.params) | std::views::drop(func.pos_params.size())) {
                if (std::holds_alternative<expr::Closure::RegularParam>(p)) {
                    const auto& param = get<expr::Closure::RegularParam>(p);
                    if (param.expr->stringify() == name) {
                        type = t;
                        id = param.ID;
                        break;
                    }
                }
            }


            // if it wasn't found in the "either" params, look in the kw-only params
            if (not type) for (const auto& [p, t] : std::views::zip(func.kw_params, func.type.kw_params)) {
                if (std::holds_alternative<expr::Closure::RegularParam>(p)) {
                    const auto& param = get<expr::Closure::RegularParam>(p);
                    if (param.expr->stringify() == name) {
                        type = t;
                        id = param.ID;
                        break;
                    }
                }
            }


            // if still
            if (not type) util::error(); // should never happen anyway

            auto value = std::visit(*this, expr->variant()).value;


            if (type::isVariadic(type) and not std::holds_alternative<value::Pack>(value))
                util::error<except::TypeMismatch>(
                    "In call: " + call->stringify() +
                    "\nNamed argument for variadic parameter `" + name +
                    "` must be a pack, got: " + stringify(value)
                );

            value = typeCheck(value, type,
                "Type mis-match! Parameter '" + name + "' expected type: " + type->text() + ", got: " + typeOf(value)->text()
            );


            args_env[id] = {{name}, std::make_shared<value::Value>(std::move(value)), std::move(type)};
        }
    }



    // yields positional argument values one at a time, flattening `...` expansions
    auto makeArgCursor(
        const std::vector<pie::expr::ExprPtr>& args,
        std::vector<std::pair<size_t, std::vector<value::Value>>>& expand_at
    ) {
        return [
            this,
            &args,
            &expand_at,
            arg_index  = size_t{},
            curr       = size_t{},
            pack_index = size_t{}
        ]
        (const bool syntax = false) mutable -> value::Value {
            const auto at_expansion = [&] {
                return curr < expand_at.size() and arg_index == expand_at[curr].first;
            };


            // skip empty pack expansions
            for (; at_expansion() and expand_at[curr].second.empty(); ++arg_index, ++curr);


            // at a non-empty expansion
            if (at_expansion()) {
                auto& vals = expand_at[curr].second;
                value::Value val = std::move(vals[pack_index++]);
                if (pack_index == vals.size()) {
                    ++arg_index;
                    ++curr;
                    pack_index = 0;
                }

                return val;
            }
            // no expansion, just yield the value

            const auto& expr = args[arg_index++];
            return syntax ? expr->variant() : std::visit(*this, expr->variant()).value;
            // if (syntax) val = ;
            // else        val = ;
            // return val;
        };
    }



    void positionalCall(
        const expr::Closure& func,
        std::vector<std::pair<expr::Closure::Param, type::TypePtr>> pos_params,
        const std::optional<size_t>& pos_variadic_index,
        std::vector<expr::ExprPtr> defaults,
        std::vector<std::pair<size_t, std::vector<value::Value>>> expand_at,
        const std::vector<pie::expr::ExprPtr>& args,
        const size_t args_size,
        ScopeGuard& sg,
        value::Environment& args_env,
        [[maybe_unused]] const auto& expr_str,
        const bool currying = false
    ) {
        const size_t P = pos_params.size();
        const size_t F = P - defaults.size();  // first defaulted param
        const bool has_variadic = pos_variadic_index.has_value();
        const auto v = has_variadic ? *pos_variadic_index : P;
        // );

        const size_t slots         = P - has_variadic; // non-variadic params
        const size_t variadic_size = has_variadic and args_size > slots ? args_size - slots : 0;
        const size_t k             = args_size - variadic_size; // non-variadic params that get an arg
        const bool   variadic_uses_default =
            not currying and has_variadic and v >= F and variadic_size == 0 and k <= v;

        // assert(k <= slots && "too many arguments; closureCall should have caught this");
        // assert((not currying or variadic_size == 0) && "currying never reaches the variadic's pack");


        auto next = makeArgCursor(args, expand_at);


        auto resolveParamType = [this](const expr::Closure& func, const size_t p, type::TypePtr& type, value::Environment& args_env) {
            if (findType(func, p, type)) {
                ScopeGuard type_sg{this, func.envs.env.env, args_env};
                type = validateType(std::move(type));
            }
        };


        const auto bindAndAbide = [&] (const expr::Closure::Param& param, value::Value value, type::TypePtr type) {
            value::Environment param_env;
            bindParam(param, {std::move(value), std::move(type)}, param_env);

            sg.addEnv(param_env);

            // copy into args env
            for (auto& [id, entry] : param_env) args_env[id] = std::move(entry);
        };


        for (size_t i{}; i < P; ++i) {

            // when currying: does parameter `i` get bound now, or is it left for the curried closure?
            // args only ever land on required params when currying, so:
            //   - a non-variadic param is bound if it's among the first `args_size` non-variadic params
            //   - the variadic is bound (to an empty pack) if an argument landed past it
            // with no positional variadic, v == pos_params.size(), so `i == v` and `i > v` are never true
            const auto curry_binds = i == v ? args_size > v : i - (i > v) < args_size;
            if (currying and not curry_binds) continue; // left for the curried closure

            auto& [param, type] = pos_params[i];
            type = type->clone();
            resolveParamType(func, i, type, args_env);

            if (i == v) { // variadic call

                value::Value value;
                if (variadic_uses_default) {
                    value = checkArg(std::visit(*this, defaults[i - F]->variant()).value, type, param);

                    if (not std::holds_alternative<value::Pack>(value))
                        util::error(
                            "Default value of variadic parameter `" + stringifyParam(param) +
                            "` must be a pack, got: " + stringify(value)
                        );
                }
                else {
                    auto pack = value::makePack();

                    auto variadic_type = type::isVariadic(type);
                    if (not variadic_type) {
                        // util::error<except::TypeMismatch>("Parameter pack expected annotated with a non-pack type: " + type->text());

                        for (size_t j{}; j < variadic_size; ++j) {
                            pack->values.push_back(next());
                        }

                        value = checkArg(std::move(pack), type, param);
                    }
                    else {
                        for (size_t j{}; j < variadic_size; ++j) {
                            pack->values.push_back(checkArg(next(), variadic_type->type, param));
                        }

                        value = std::move(pack);
                    }
                }


                // bindAndAbide(param, std::move(value), std::move(type));

                if (std::holds_alternative<expr::unpack::PatternPtr>(param)) {
                    value::Environment param_env;
                    bindVariadicPattern(
                        expr_str,
                        get<expr::unpack::PatternPtr>(param).get(),
                        get<value::Pack>(value)->values,
                        param_env
                    );

                    sg.addEnv(param_env);
                    for (auto& [id, entry] : param_env) args_env[id] = std::move(entry);
                }
                else bindAndAbide(param, std::move(value), std::move(type));

                continue;
            }


            const size_t rank   = i - (i > v); // position among non-variadic params
            const bool   syntax = isSyntaxParam(param);

            value::Value value;
            if (rank < k) value = next(syntax);
            else {
                // assert(i >= F && "not enough arguments; currying check should have caught this");
                const auto& expr = defaults[i - F];
                if (syntax) value = expr->variant();
                else        value = std::visit(*this, expr->variant()).value;
            }

            if (not syntax) value = checkArg(std::move(value), type, param);

            bindAndAbide(param, std::move(value), std::move(type));
        }
    }




    ValueType partialApplication(
        const expr::Call *call,
        const expr::Closure& func,
        std::vector<expr::ExprPtr> defaults,
        std::vector<std::pair<size_t, std::vector<value::Value>>> expand_at,
        std::vector<expr::ExprPtr> args,
        const size_t args_size
    ) {
        ScopeGuard sg{this, value::EnvTag::FUNC, func.envs.env.env};
        value::Environment args_env = func.envs.env.env;

        bindNamedArgs(call, func, args_env);
        sg.addEnv(args_env); // so defaults can use the named args
        auto [pos_params, pos_variadic_index] = positionalParams(
            func.params,
            func.type.params,
            func.variadic_index,
            call->named_args,
            func.pos_params.size()
        );

        const size_t P = pos_params.size();
        const size_t F = P - defaults.size(); // first defaulted param
        const size_t v = pos_variadic_index.value_or(P);



        // params that won't be bound now go into the curried closure (in the same zone they came from)
        // positional-only params can't be passed by name, so they're still the first `func.pos_params.size()` of `pos_params`

        // this is getting rediculous, I know..:)
        std::vector<expr::Closure::Param> new_pos;
        std::vector<expr::Closure::Param> new_either;
        std::vector<expr::Closure::Param> new_kw;
 
        std::vector<type::TypePtr> new_pos_types;
        std::vector<type::TypePtr> new_either_types;
        std::vector<type::TypePtr> new_kw_types;
        std::vector<std ::string > new_kw_names;
 
        std::vector<expr::ExprPtr> new_pos_defaults;
        std::vector<expr::ExprPtr> new_either_defaults;
        std::vector<expr::ExprPtr> new_kw_defaults;


        std::optional<size_t> new_variadic_index;
        for (size_t i{}; i < P; ++i) {
            const auto curry_binds = i == v ? args_size > v : i - (i > v) < args_size;
            if (curry_binds) continue;
 
            if (i == v) new_variadic_index = new_pos.size() + new_either.size();
 
            const auto& [param, type] = pos_params[i];
            expr::ExprPtr def = i >= F ? defaults[i - F] : nullptr;
            // auto def = defaults[i - F];
 
            if (i < func.pos_params.size()) {
                new_pos.push_back(param);
                new_pos_types.push_back(type);
                new_pos_defaults.push_back(std::move(def));
            }
            else {
                new_either.push_back(param);
                new_either_types.push_back(type);
                new_either_defaults.push_back(std::move(def));
            }
        }



        for (const auto& [param, type, def] : std::views::zip(func.kw_params, func.type.kw_params, func.kw_defaults)) {
            if (
                std::holds_alternative<expr::Closure::RegularParam>(param)
                and // already bound by named arg?
                call->named_args.contains(get<expr::Closure::RegularParam>(param).expr->stringify())
            )
                continue;
 
            // else, curry it!
            new_kw.push_back(param);
            new_kw_types.push_back(type);
            new_kw_defaults.push_back(def);
            new_kw_names.push_back(
                std::holds_alternative<expr::Closure::RegularParam>(param) ?
                    get<expr::Closure::RegularParam>(param).expr->stringify() : ""
            );
        }
 

        expr::Closure closure{
            std::move(new_either),
            std::move(new_pos),
            std::move(new_kw),
            type::Func{
                std::move(new_either_types),
                std::move(new_pos_types),
                std::move(new_kw_types),
                func.type.ret,
                std::move(new_kw_names)
            },
            new_variadic_index,
            std::move(new_either_defaults),
            std::move(new_pos_defaults),
            std::move(new_kw_defaults),
            func.body
        };

        // propogate the hidden params
        closure.hidden_params   = func.hidden_params;
        closure.hidden_types    = func.hidden_types;
        closure.hidden_defaults = func.hidden_defaults;


        positionalCall(
            func,
            std::move(pos_params),
            std::move(pos_variadic_index),
            std::move(defaults),
            std::move(expand_at),
            args,
            args_size,
            sg,
            args_env,
            liftName(call),
            true // currying?
        );

        closure.capture(args_env);
        return {closure, std::make_shared<type::Func>(closure.type)};
    }




    ValueType closureCall(
        const expr::Call *call,
        expr::Closure func,
        std::vector<pie::expr::ExprPtr> args,
        std::vector<std::pair<size_t, std::vector<value::Value>>> expand_at
    ) {
        if (func.self) selves.push_back(*func.self);
        util::Deferred d1{[this, cond = static_cast<bool>(func.self)] { if (cond) selves.pop_back(); }};

        auto old_spaces = std::move(current_space);
        current_space = std::move(func.spaces);
        util::Deferred d2{[this, &old_spaces, &func] {
            func.spaces = std::move(current_space);
            current_space = std::move(old_spaces);
        }};


        for (const auto& [name, _] : call->named_args) {
            const auto is_named = [&name] (const auto& param) {
                return std::holds_alternative<expr::Closure::RegularParam>(param)
                   and get<expr::Closure::RegularParam>(param).expr->stringify() == name;
            };

            // check for this first, to allow having both kw and pos only args in the same func
            if (std::ranges::none_of(func.params, is_named) and std::ranges::none_of(func.kw_params, is_named)) {
                // only if it's not found, then inform the user that a pos-only param
                // can't be used with a named-arg. 
                if (std::ranges::any_of(func.pos_params, is_named))
                    util::error("Parameter `" + name + "` is positional-only, and can't be passed by name: " + call->stringify());
                else
                    util::error("Named argument `" + name + "` does not name a parameter name!");
            }
        }
 
 
        // the params that can be filled by position (positional-only, then either) as one list,
        // with only the defaults that exist. They're all at the end of it (parser checks that).
        // that's the layout the rest of the call code expects. keyword-only params are handled on their own.
        {
            std::vector<expr::Closure::Param> params = func.pos_params;
            params.insert(params.end(), func.params.begin(), func.params.end());
 
            std::vector<type::TypePtr> types = func.type.pos_params;
            types.insert(types.end(), func.type.params.begin(), func.type.params.end());
 
            // ugly af, i know
            std::vector<expr::ExprPtr> defaults;
            for (const auto& def : func.pos_defaults) if (def) defaults.push_back(def);
            for (const auto& def : func.defaults)     if (def) defaults.push_back(def);
 
            func.params      = std::move(params);
            func.type.params = std::move(types);
            func.defaults    = std::move(defaults);
        }

 

        const size_t args_size = argsSize(args, expand_at);

        const bool is_variadic = func.variadic_index.has_value();
        const size_t variadic_index = func.variadic_index.value_or(func.type.params.size());
        const bool variadic_is_named =
            is_variadic
            and variadic_index >= func.pos_params.size()
            and std::holds_alternative<expr::Closure::RegularParam>(func.params[variadic_index])
            and call->named_args.contains(get<expr::Closure::RegularParam>(func.params[variadic_index]).expr->stringify());

        const bool is_positional_variadic = is_variadic and not variadic_is_named;
        const bool variadic_is_defaulted  =
            is_variadic and variadic_index >= func.params.size() - func.defaults.size();



        size_t named_positional {};
        for (const auto& param : func.params | std::views::drop(func.pos_params.size()))
            named_positional +=
                std::holds_alternative<expr::Closure::RegularParam>(param)
                and call->named_args.contains(get<expr::Closure::RegularParam>(param).expr->stringify());


        //                                             vvvvvvvvvvvvvvvv was -> call->named_args.size()
        if (not is_positional_variadic and args_size + named_positional > func.params.size())
            util::error("Too many arguments passed to function: " + call->stringify());
 


        std::vector<expr::ExprPtr> new_defaults;
        {
            auto named_args = call->named_args;
            const auto args_before_defaults = func.params.size() - func.defaults.size();

            // removed named arguments that are before of default values (positional-only ones can't be named)
            for (size_t i = func.pos_params.size(); i < args_before_defaults; ++i) {
                if (not std::holds_alternative<expr::Closure::RegularParam>(func.params[i])) continue;
                named_args.erase(get<expr::Closure::RegularParam>(func.params[i]).expr->stringify());
            }

            for (size_t i = args_before_defaults; i < func.params.size(); ++i) {
                const auto& param = func.params[i];

                if (
                    i >= func.pos_params.size() and
                    std::holds_alternative<expr::Closure::RegularParam>(param) and
                    // erase returns how many it removed
                    named_args.erase(get<expr::Closure::RegularParam>(param).expr->stringify())
                ) continue;

                new_defaults.push_back(func.defaults[i - args_before_defaults]);
            }
        }


        const size_t required_positional =
              func.params.size()
            // - call->named_args.size()
            - named_positional                                        // covered by name
            - new_defaults.size()                                     // unnamed params with defaults
            - (is_positional_variadic and not variadic_is_defaulted); // a bare variadic can be empty



        bool missing_keyword = std::ranges::any_of(
            std::views::zip(func.kw_params, func.kw_defaults),
            [call] (const auto& p) {
                const auto& [param, def] = p;

                return not def and std::holds_alternative<expr::Closure::RegularParam>(param)
                    and not call->named_args.contains(get<expr::Closure::RegularParam>(param).expr->stringify());
            }
        );

        // if kw-only param was missing, then curry, otherwise, if a pos arg is missing, also curry
        if (missing_keyword or args_size < required_positional)
            return partialApplication(
                call,
                func,
                std::move(new_defaults),
                std::move(expand_at),
                std::move(args),
                args_size
            );




        // full call. Don't curry!
        ScopeGuard sg{this, value::EnvTag::FUNC, func.envs.env.env};
        value::Environment args_env; // in case the lambda needs to capture


        bindNamedArgs(call, func, args_env);
        sg.addEnv(args_env); // so defaults can use named args
        auto [pos_params, pos_variadic_index] = positionalParams(
            func.params,
            func.type.params,
            func.variadic_index,
            call->named_args,
            func.pos_params.size()
        );

        positionalCall(
            func,
            std::move(pos_params),
            pos_variadic_index,
            std::move(new_defaults),
            std::move(expand_at),
            args,
            args_size,
            sg,
            args_env,
            LAZY(call->stringify())
        );




        // binding in declaration order so a default can use any param declared before it.
        const auto declaredAt = [] (const expr::Closure::Param& param) {
            if (std::holds_alternative<expr::Closure::RegularParam>(param))
                return get<expr::Closure::RegularParam>(param).ID;


            // pattern case
            ssize_t id = -1;
            expr::unpack::forEachName(get<expr::unpack::PatternPtr>(param).get(), [&id] (const expr::ExprPtr& name) {
                if (id == -1) id = name->var_ID;
            });
            return id;
        };


        std::vector<std::tuple<ssize_t, const expr::Closure::Param*, type::TypePtr, expr::ExprPtr>> from_defaults;
        for (const auto& [param, type, def] : std::views::zip(func.kw_params, func.type.kw_params, func.kw_defaults)) {
            if (
                std::holds_alternative<expr::Closure::RegularParam>(param)
                and call->named_args.contains(get<expr::Closure::RegularParam>(param).expr->stringify())
            ) continue; // bound by name

            from_defaults.emplace_back(declaredAt(param), &param, type, def);
        }

        for (const auto& [param, type, def] : std::views::zip(func.hidden_params, func.hidden_types, func.hidden_defaults))
            from_defaults.emplace_back(declaredAt(param), &param, type, def);

        std::ranges::sort(from_defaults, {}, [] (const auto& entry) { return std::get<0>(entry); });

        for (const auto& [_, param, type, def] : from_defaults) {
            const bool syntax = isSyntaxParam(*param);

            value::Value value;
            if (syntax) value = def->variant();
            else        value = checkArg(std::visit(*this, def->variant()).value, type, *param);

            value::Environment param_env;
            bindParam(*param, {std::move(value), type->clone()}, param_env);

            sg.addEnv(param_env);
            for (auto& [id, entry] : param_env) args_env[id] = std::move(entry);
        }



        const auto involvesParam = [&type = func.type.ret](const auto& p) {
            return
                std::holds_alternative<expr::Closure::RegularParam>(p) and
                type->involvesT(
                    type::Expr{
                        std::make_shared<expr::Name>(
                            get<expr::Closure::RegularParam>(p).expr->stringify(),
                            util::SourceSpan{}
                        )
                    }
                );
        };


        if (
            std::ranges::any_of(func.params, involvesParam) or
            std::ranges::any_of(func.kw_params, involvesParam)
        ) {
            ScopeGuard ret_sg{this, func.envs.env.env, args_env};
            func.type.ret = validateType(std::move(func.type.ret));
        }


        // //* should I capture the env and bundle it with the function before returning it?
        // if (type::isSyntax(func.type.ret)) return {func.body->variant(), type::builtins::Syntax()};


        sg.addEnv(func.envs.returned_env.env);
        sg.addEnv(args_env);
        sg.addEnv(func.envs.env.env);
        sg.addEnv(func.envs.passed_env.env);
        sg.addOps(func.envs.env.nonpre_op_env);
        sg.addPrefixOps(func.envs.env.prefix_op_env);

        value::Value ret;
        if (not dynamic_cast<const expr::Block*>(func.body.get())) {
            ret = std::visit(*this, func.body->variant()).value;

            if (std::holds_alternative<expr::Closure>(ret))
                captureEnvForReturnedClosure(get<expr::Closure>(ret));
        }
        else ret = std::visit(*this, func.body->variant()).value;

        if (func.self and std::holds_alternative<expr::Closure>(ret)) {
            get<expr::Closure>(ret).captureThis(*func.self);
        }


        checkReturnType(ret, func.type.ret);

        return {ret, func.type.ret};
    }




    // since all variables are always alive, it there is no need to capture variables...for now at least
    void captureEnvForReturnedClosure(expr::Closure& c) {
        size_t found{};

        for (size_t i{}; i < env.size(); ++i)
            if (env[i]->tag == value::EnvTag::FUNC) found = i;

        for (; found < env.size(); ++found) {
            c.returnCapture(env[found]->env);
        }
    }


    void captureEnvForPassedClosure(expr::Closure& c) {
        // starting at one so we don't capture globals
        // of course, this is just a hack and not a fix
        // the proper fix would capture a reference to the variable instead...
        size_t found1 = 1;
        size_t found2 = 1;

        for (size_t i = 1; i < env.size(); ++i)
            if (env[i]->tag == value::EnvTag::FUNC) {
                found1 = found2;
                found2 = i;
            }


        for (; found1 < found2; ++found1) {
            c.passedCapture(env[found1]->env);
        }
    }



    void initializeRestOfMembers(
        std::vector<std::tuple<expr::Name, type::TypePtr, value::ValuePtr>>& members,
        const std::vector<std::tuple<pie::expr::Name, pie::type::TypePtr, pie::expr::ExprPtr>>& fields,
        const size_t starting_index
    ) {
        ScopeGuard sg{this};
        size_t index{};
        for (; index < starting_index; ++index) {
            const auto& [name, type, value] = members[index];

            addVar(name.name, name.var_ID, value, type);
        }

        for (; index < fields.size(); ++index) {
            const auto& [name, typ, expr] = fields[index];

            type::TypePtr type = typ;

            value::Value v;


            type = validateType(std::move(type));

            v = std::visit(*this, expr->variant()).value;

            typeCheck(v, type,
                "In class member assignment '" +
                name.stringify() + ": " + typ->text() + " = " + expr->stringify() +
                ": Type mis-match! Expected: " + type->text() + ", got: " + typeOf(v)->text()
            );


            // maybe not allowing the usage of previous members in the initializers of other members is the way? not sure
            const auto value = std::make_shared<value::Value>(v);
            addVar(name.name, name.var_ID, value, type);
            members.push_back({name, type, value});
        }
    }



    value::Value constructClass(const expr::Call *call, const type::TypePtr& type) {
        auto *cls = dynamic_cast<const type::Class*>(type.get())->cls.get();


        // if (call->args.size() > cls->blueprint->fields.size())
        //     util::error("Too many arguments passed to constructor of class: " + stringify(type) + "\nin constructor call:\n" + call->stringify());

        auto make_vec = [cls] {
            std::vector<std::tuple<expr::Name, type::TypePtr, value::ValuePtr>> vec;
            vec.reserve(cls->blueprint->fields.size());
            return vec;
        };

        value::Object obj{type, std::make_shared<value::Members>(make_vec())};


        auto old_spaces = std::move(current_space);
        current_space = std::move(cls)->spaces;
        util::Deferred d2{[this, &old_spaces, cls] {
            cls->spaces = std::move(current_space);
            current_space = std::move(old_spaces);
        }};


        // I woulda used a range for-loop but I need `arg` to be a reference and `value` cannot be a regular ref
        // const auto& [arg, value] : std::views::zip(call->args, obj->members)
        ScopeGuard sg{this, cls->env.env};
        sg.addOps(cls->env.nonpre_op_env);
        sg.addPrefixOps(cls->env.prefix_op_env);

        size_t field_idx{};
        for (const auto& arg : call->args) {

            if (field_idx >= cls->blueprint->fields.size())
                    util::error("Too many arguments passed to constructor of class: " + stringify(type) + "\nin constructor call:\n" + call->stringify());

            if (const auto expand = dynamic_cast<const expr::Expansion*>(arg.get())) {
                const value::Value pack = std::visit(*this, expand->pack->variant()).value;

                if (not std::holds_alternative<value::Pack>(pack))
                    util::error("Expansion applied on a non-pack variable: " + arg->stringify());


                for (const auto& v : get<value::Pack>(pack)->values) {
                    auto& [name, type, _] = cls->blueprint->fields[field_idx++];
                    auto new_type = validateType(type);

                    typeCheck(v, new_type,
                        "Type mis-match in constructor of:\n" + stringify(new_type) + "\nMember `" +
                        name.stringify() + "` expected: " + new_type->text() + "\n"
                        "but got: " + arg->stringify() + " which is " + typeOf(v)->text()
                    );

                    obj.second->members.push_back({name, new_type, std::make_shared<value::Value>(v)});
                }
            }
            else {
                const value::Value v = std::visit(*this, std::move(arg)->variant()).value;
                auto& [name, type, _] = cls->blueprint->fields[field_idx++];

                auto new_type = validateType(type); // is this.....fine??

                typeCheck(v, new_type,
                    "Type mis-match in constructor of:\n" + stringify(new_type) + "\nMember `" +
                    name.stringify() + "` expected: " + new_type->text() + "\n"
                    "but got: " + arg->stringify() + " which is " + typeOf(v)->text()
                );

                obj.second->members.push_back({name, new_type, std::make_shared<value::Value>(v)});
            }
        }


        initializeRestOfMembers(obj.second->members, cls->blueprint->fields, field_idx);
        return obj;
    }


    value::Value constructEnumVariant(const expr::Call *call, const type::TypePtr& type) {
        auto *var = dynamic_cast<type::EnumVariant*>(type.get());

        // if (call->args.size() > cls->blueprint->fields.size())
        //     util::error("Too many arguments passed to constructor of class: " + stringify(type) + "\nin constructor call:\n" + call->stringify());

        auto make_elts = [var] {
            std::vector<value::Value> vec;
            vec.reserve(var->types.size());
            return vec;
        };

        auto make_members = [var] {
            std::vector<std::tuple<expr::Name, type::TypePtr, value::ValuePtr>> vec;
            vec.reserve(var->fields->fields.size());
            return vec;
        };


        value::EnumObject obj{
            type,
            std::make_shared<value::Elements>(make_elts()),
            std::make_shared<value::Members>(make_members()),
        };


        auto old_spaces = std::move(current_space);
        current_space = std::move(var)->spaces;
        util::Deferred d2{[this, &old_spaces, var] {
            var->spaces = std::move(current_space);
            current_space = std::move(old_spaces);
        }};


        // I woulda used a range for-loop but I need `arg` to be a reference and `value` cannot be a regular ref
        // const auto& [arg, value] : std::views::zip(call->args, obj->members)
        ScopeGuard sg{this, var->env.env};
        sg.addOps(var->env.nonpre_op_env);
        sg.addPrefixOps(var->env.prefix_op_env);

        size_t type_idx{};
        for (const auto& arg : call->args) {
            if (type_idx >= var->types.size())
                    util::error("Too many arguments passed to constructor of enum: " + stringify(type) + "\nin constructor call:\n" + call->stringify());


            if (const auto expand = dynamic_cast<const expr::Expansion*>(arg.get())) {
                const value::Value pack = std::visit(*this, expand->pack->variant()).value;

                if (not std::holds_alternative<value::Pack>(pack))
                    util::error("Expansion applied on a non-pack variable: " + arg->stringify());


                for (const auto& v : get<value::Pack>(pack)->values) {
                    auto& type = var->types[type_idx++];
                    auto new_type = validateType(type);

                    typeCheck(v, new_type,
                        "Type mis-match in constructor of:\n" + stringify(new_type) +
                        "\nMember `" + std::to_string(type_idx) +
                        "` expected: " + new_type->text() + "\n"
                        "but got: " + arg->stringify() + " which is " + typeOf(v)->text()
                    );

                    obj.values->values.push_back(std::move(v));
                }
            }
            else {
                const value::Value v = std::visit(*this, std::move(arg)->variant()).value;
                auto& type = var->types[type_idx++];
                auto new_type = validateType(type); // is this.....fine??

                typeCheck(v, new_type,
                    "Type mis-match in constructor of:\n" + stringify(new_type) +
                    "\nMember `" + std::to_string(type_idx) +
                    "` expected: " + new_type->text() + "\n"
                    "but got: " + arg->stringify() + " which is " + typeOf(v)->text()
                );

                obj.values->values.push_back(std::move(v));
            }
        }

        if (type_idx != var->types.size())
            util::error("All variant's values must be initialized in enum constructor: " + call->stringify());


        // even though this function was meant for class object,
        // we can still use it to help construct the enum
        initializeRestOfMembers(obj.members->members, var->fields->fields, 0);
        return obj;
    }


    value::Value constructorCall(const expr::Call *call, value::Value var) {
        auto type = validateType(get<type::TypePtr>(var));

        if (type::isClass(type)) return constructClass(call, std::move(type));

        if (auto enm = type::isEnumVariant(type)) return constructEnumVariant(call, std::move(type));

        if (not call->args.empty()) util::error("Can't pass arguments to non-class types: " + call->stringify());
        if (type::isFunction(type)) util::error("Can't default-construct a function type: " + call->stringify());

        if (type::isBuiltin(type)) {
            auto type_name = type->text();

            if (type_name == "Bool"  ) return bool  {};
            if (type_name == "Int"   ) return int   {};
            if (type_name == "Double") return double{};
            if (type_name == "String") return std::string{};

            util::error("Can't default construct type '" + type_name + "': " + call->stringify());
        }

        if (type::isVariadic(type)) return value::makePack();
        if (type::isList    (type)) return value::makeList();
        if (type::isMap     (type)) return value::makeMap ();


        if (auto onion = type::isUnion(type)) {
            if (onion->types.empty()) util::error("Cannot default construct type 'Never', or 'union { }': " + call->stringify());

            return constructorCall(call, onion->types[0]); // construct the first type in the union
        }

        // std::unreachable();
        util::error();
    }



    ValueType operator()(const expr::Closure *c) {
        if (const auto& var = getVar(c->var_ID, liftName(c)); var) return *var;

        expr::Closure closure = *c; // copy to use for fix the types


        // shared vars for all three calls down bellow
        std::vector<const expr::Closure::Param*> seen;
        size_t v_index{};

        const auto handleTypes = [this, &c, &seen, &v_index] (
            const std::vector<expr::Closure::Param>& params,
            std::vector<type::TypePtr>& types
        ) {

            const size_t n = params.size();
            assert(n == types.size()); // should never fire
            for (const auto& [param, type] : std::views::zip(params, types)) {

                bool found{};
                for (const auto& seen_param : seen) {
                    if (std::holds_alternative<expr::Closure::RegularParam>(*seen_param)) {
                        const auto& param = get<expr::Closure::RegularParam>(*seen_param);

                        if (
                            type->involvesT(
                                type::Expr{std::make_shared<expr::Name>(param.expr->stringify(), util::SourceSpan{})}
                            )
                        ) {
                            found = true;
                            break;
                        }
                    }
                    else {
                        const auto& param = get<expr::unpack::PatternPtr>(*seen_param);
                        expr::unpack::forEachName(
                            param.get(),
                            [&type, &found] (const auto& expr) {
                                if (
                                    type->involvesT(
                                        type::Expr{std::make_shared<expr::Name>(expr->stringify(), util::SourceSpan{})}
                                    )
                                ) {
                                    found = true;
                                }
                            }
                        );
                    }
                }

                if (not found) {
                    type = validateType(std::move(type));

                    if (
                        c->variadic_index       and
                        v_index == *c->variadic_index and
                        not type::isVariadic(type)
                    )
                    util::error(
                        "In closure: " + c->stringify() +
                        "\nVariadic parameter must have a variadic type. Got: " + type->text()
                    );
                }

                seen.push_back(&param);

                ++v_index;
            }
        };


        handleTypes(closure.pos_params, closure.type.pos_params);
        handleTypes(closure.params    , closure.type.params    );
        handleTypes(closure.kw_params , closure.type.kw_params );



        const auto involves_param = [&type = closure.type.ret](const auto& p) {
            if (std::holds_alternative<expr::Closure::RegularParam>(p)) {
                const auto& param = get<expr::Closure::RegularParam>(p);

                if (type->involvesT(type::Expr{std::make_shared<expr::Name>(param.expr->stringify(), util::SourceSpan{})}))
                    return true;
            }
            return false;
        };

        if (
            std::ranges::none_of(closure.pos_params, involves_param) and
            std::ranges::none_of(closure.params,     involves_param) and
            std::ranges::none_of(closure.kw_params,  involves_param)
        )
            closure.type.ret = validateType(std::move(closure.type.ret));



        closure.inSpace(current_space);

        // capture all the operators now:
        for (const auto& e : env)
            closure.captureOps(e->nonpre_op_env);

        for (const auto& e : env)
            closure.capturePrefixOps(e->prefix_op_env);


        // THIS LINE HERE causes FPS to drop from around 4K to 250..
        // What gives???
        // for (const auto& [e, _, __, ___] : env)
        //     closure.capture(e);

        return {closure, std::make_shared<type::Func>(closure.type)};
    }



    ValueType evalBlock(const std::vector<expr::ExprPtr>& lines) {
        ScopeGuard sg{this};

        bool last_expr_is_block{};

        value::Value ret;
        type::TypePtr type;
        for (const auto& line : lines) {
            last_expr_is_block = dynamic_cast<const expr::Block*>(line.get());

            auto [v, t] = std::visit(*this, line->variant()); // a scope's value is the last expression
            ret  = std::move(v);
            type = std::move(t);

            // if any expression above breaks or continues, stop execution
            if (broken or continued) break;
        }



        if (not last_expr_is_block and std::holds_alternative<expr::Closure>(ret))
            captureEnvForReturnedClosure(get<expr::Closure>(ret));

        return {ret, type};

    }

    ValueType operator()(const expr::Block *block) {
        if (const auto& var = getVar(block->var_ID, liftName(block)); var) return *var;

        return evalBlock(block->lines);
    }


    ValueType operator()(const expr::Fix *fix) {
        if (const auto& var = getVar(fix->var_ID, liftName(fix)); var) return *var;

        if (const auto& var = getVar(fix->funcs[0]->var_ID, liftName(fix->funcs[0].get())); var)
            util::error("Can only assign operators to closure literals: " + fix->stringify());



        // auto func = dynamic_cast<expr::Closure*>(fix->funcs[0].get());
        auto func_copy = std::make_shared<expr::Closure>(*dynamic_cast<const expr::Closure*>(fix->funcs[0].get()));

        auto func = func_copy.get();


        if (not func->pos_params.empty() or not func->kw_params.empty())
            util::error("Operators can't have positional-only or keyword-only parameters (yet): " + fix->stringify());


        // this is needed in the case the operator is applied in another namespace (most likely)
        func->inSpace(current_space);

        for (auto& t : func->type.params) t = validateType(std::move(t));
        func->type.ret = validateType(std::move(func)->type.ret);

        const auto with = [&func_copy] (const auto& f) {
            auto copy = f->clone();
            copy->funcs[0] = func_copy;
            return copy;
        };


        const auto addOp = [&] (const std::string& name, const auto& fresh) {
            auto& ops = env.back()->nonpre_op_env;

            if (ops.contains(name)) { // same scope: extend it
                ops[name] = ops[name]->clone(); // may be shared, e.g. imported from a namespace
                ops[name]->funcs.push_back(func_copy);
            }
            else if (opsContain(name)) { // outer scope: shadow it
                auto shadow = findOp(name)->clone();
                shadow->funcs.push_back(func_copy);
                ops[name] = std::move(shadow);
            }
            else // new operator
                ops[name] = with(fresh);
        };

        const auto addPrefixOp = [&] (const std::string& name, const auto& fresh) {
            auto& ops = env.back()->prefix_op_env;

            if (ops.contains(name)) { // same scope: extend it
                ops[name] = ops[name]->clone(); // may be shared, e.g. imported from a namespace
                ops[name]->funcs.push_back(func_copy);
            }
            else if (prefixOpsContain(name)) { // outer scope: shadow it
                auto shadow = findPrefixOp(name)->clone();
                shadow->funcs.push_back(func_copy);
                ops[name] = std::move(shadow);
            }
            else // new operator
                ops[name] = with(fresh);
        };


        switch (fix->type()) {
            using enum token::TokenKind;

            case PREFIX:
                addPrefixOp(fix->name, fix);
                break;

            case EXFIX : {
                auto exfix = dynamic_cast<const expr::Exfix*>(fix);
                addPrefixOp(exfix->name , fix);
                addOp(exfix->name2, fix);

            }
            break;

            case INFIX :
            case SUFFIX:
                addOp(fix->name, fix);
                break;

            case MIXFIX: {
                auto mixfix = dynamic_cast<const expr::Operator*>(fix);

                if (mixfix->isPrefix()) addPrefixOp(mixfix->name, mixfix);
                else                    addOp      (mixfix->name, mixfix);

                for (const auto& sub_name : mixfix->rest) addOp(sub_name, mixfix);
            }

            default:;
        }

        return {*func, std::make_shared<type::Func>(func->type)};
    }


    [[nodiscard]] bool isBuiltin(const std::string_view func) const {
        for(const auto& builtin : builtins::NAMES | std::views::drop(7))
            if (builtin == func) return true;

        return false;
    }



    std::vector<value::Value> expandArgs(
        const std::vector<expr::ExprPtr>& args,
        std::vector<std::pair<size_t, std::vector<value::Value>>> expand_at
    ) {
        std::vector<value::Value> values;

        for(size_t i{}, curr{}; auto& arg : args) {
            if (curr < expand_at.size() and i++ == expand_at[curr].first) {
                for (auto& v : expand_at[curr++].second) {
                    values.push_back(std::move(v));
                }
            }
            else
                values.push_back(std::visit(*this, arg->variant()).value);
        }

        return values;
    }




    // the gate into the META operators!
    value::Value evaluateBuiltin(
        const expr::Call *call,
        std::vector<expr::ExprPtr> args,
        std::vector<std::pair<size_t, std::vector<value::Value>>> expand_at,
        std::unordered_map<std::string, expr::ExprPtr> named_args,
        value::BuiltinFunction func
    ) {
        using std::operator""sv;


        auto name = std::move(func).func_name.substr(10); // cutout the "__builtin_"

        const auto arity_check = [&name] (const size_t arity, const auto& args) {
            if (args.size() != arity) {
                // for (const auto& arg : args)
                //     std::cerr << "Arg: " << arg->stringify() << std::endl;
                util::error("Wrong arity with call to \"__builtin_" + name + "\": " + std::to_string(args.size()));
            }
        };



        if (name == "panic") {
            // for (const auto& arg : args) {
            //     std::print(std::cerr, "{} ", stringify(std::visit(*this, arg->variant()).value));
            // }
            std::println(
                std::cerr,
                "{}",
                std::accumulate(
                    args.cbegin(),
                    args.cend(),
                    std::string{},
                    [this] (const auto& acc, const auto& elt) {
                        return acc + " " + stringify(std::visit(*this, elt->variant()).value);
                    }
                )
            );
            util::error<except::Panic>("");
        }

        if (name == "id") {
            arity_check(1, args);
            return args[0]->var_ID;
        }

        if (name == "print_env") {
            for (const auto& e : env)
                printEnv(e->env);
            return 0;
        }


        if (name == "defer") {
            if (not expand_at.empty()) util::error("Cannot expand arguments inside call to `__builtin_defer`: " + call->stringify());

            return defer(call, std::move(args));
        }

        if (name == "parse_expr") {
            return std::visit(TreeMaker{}, args[0]->variant());
        }


        if (name == "create_class") {
            // auto arguments = expandArgs(std::move(args), std::move(expand_at));

            // std::vector<std::tuple<expr::Name, type::TypePtr, expr::ExprPtr>> fields;
            // value::Env vars;

            // for (ssize_t i{-10}; auto& arg : arguments) {
            //     if (not std::holds_alternative<value::List>(arg))
            //         util::error<except::InvalidArgument>("`__builtin_create_class` expects its arguments as lists. Got: " + stringify(arg));

            //     auto& list = get<value::List>(arg);
            //     if (list.elts->values.size() > 3)
            //         util::error<except::InvalidArgument>("`__builtin_create_class` expects its list to have at most size 3: " + stringify(arg));

            //     if (list.elts->values.size() < 2)
            //         util::error<except::InvalidArgument>("`__builtin_create_class` expects its list to have at least 2 elements {name, value}: " + stringify(arg));

            //     value::Value name = list.elts->values.front();
            //     type::TypePtr type;
            //     if (list.elts->values.size() == 3) {
            //         if (not std::holds_alternative<type::TypePtr>(list.elts->values[1]))
            //             util::error<except::InvalidArgument>(
            //                 "Second member `__builtin_create_class` list argument must be a type. Got: "
            //                 + stringify(list.elts->values[1])
            //                 + " which is: " + typeOf(list.elts->values[1])->text()
            //             );

            //         type = get<type::TypePtr>(list.elts->values[1]);
            //     }
            //     else type = type::builtins::Any();

            //     value::Value value = list.elts->values.back();

            //     if (not std::holds_alternative<std::string>(name))
            //         util::error<except::InvalidArgument>(
            //             "First member `__builtin_create_class` list argument must be a string. Got: "
            //             + stringify(name)
            //             + " which is: " + typeOf(name)->text()
            //         );

            //     std::string mangled_name = "__" + get<std::string>(name) + "__";
            //     vars.env.insert({
            //         --i,
            //         {
            //             value::SpaceRef{mangled_name},
            //             std::make_shared<value::Value>(value),
            //             type
            //         }}
            //     );


            //     auto expr = std::make_shared<expr::Name>(std::move(mangled_name));
            //     expr->var_ID = std::to_underlying(analysis::SemanticalAnalysis::ReservedIDs::DYNAMIC);
            //     fields.emplace_back(
            //         expr::Name{get<std::string>(std::move(name))},
            //         std::move(type),
            //         std::move(expr)
            //     );
            // }


            // return createClass(std::move(fields), std::move(vars)).value;
        }



        // for now, can only implement variadic functions inlined in this function
        // seems like functions with default named parameters can only be implmented this way for now
        // need a way to sepcify:
        /* // TODO
            {
                name: "print",
                arg_count: VARIADIC,
                code: [] () {},
                default named: {
                    {"end", "\n"},
                    {"sep", " "},
                }
            }
        */
        // would be nice if the system above could be done for member functions on premitive types (Int, Double, String, etc...)
        if (name == "print") {
            return builtinPrint(std::move(args), std::move(expand_at), std::move(named_args));
        }

        if (name == "concat") {
            return builtinConcat(std::move(args));
        }

        // // runs some text as code: {true, its value}, or {false, the error} when it doesn't parse or fails.
        // // for code that changes while the program runs, like a code box someone types into
        if (name == "run") {
            auto expanded = expandArgs(args, std::move(expand_at));
            arity_check(1, expanded);
            if (not std::holds_alternative<std::string>(expanded[0])) util::error("`__builtin_run_text` requires a string as input");

            // the operators in scope right now, inner ones over outer ones
            Operators prefix_ops, ops;
            for (const auto& e : env) {
                for (const auto& [op_name, op] : e->prefix_op_env) prefix_ops[op_name] = op;
                for (const auto& [op_name, op] : e->nonpre_op_env       ) ops       [op_name] = op;
            }

            try {
                Parser parser{lex::lex(get<std::string>(expanded[0]), true, "<text>"), ".", std::move(prefix_ops), std::move(ops)};
                auto code = std::make_shared<expr::Syntax>(std::make_shared<expr::Block>(parser.parse()));

                analysis::SemanticalAnalysis anal;
                std::visit(anal, code->variant());
                spliced_code.push_back(code);   // keeps it alive: values can point into it

                auto value = std::visit(*this, code->expr->variant()).value;
                return value::makeList({true, std::move(value)});
            }
            catch (const std::exception& e) {
                // without the terminal's colours
                std::string message;
                for (bool skipping = false; const char c : std::string_view{e.what()}) {
                    if      (c == '\033') skipping = true;
                    else if (not skipping) message += c;
                    else if (c == 'm'   ) skipping = false;
                }

                return value::makeTuple({false, message});
            }
        }


        #if not WEB_PIE
        if (name == "ffi_call") {
            return ffiCall(call, std::move(args), std::move(expand_at));
        }
        #endif




        const auto nullary_funcs = {
            "argv"                ,
            "server"              ,
            "input_str"           ,
            "input_int"           ,
            "statement_span"      ,
            "ffi_type_void"       ,
            "ffi_type_int"        ,
            "ffi_type_float"      ,
            "ffi_type_double"     ,
            "ffi_type_long_double",
            "ffi_type_uint8"      ,
            "ffi_type_sint8"      ,
            "ffi_type_uint16"     ,
            "ffi_type_sint16"     ,
            "ffi_type_uint32"     ,
            "ffi_type_sint32"     ,
            "ffi_type_uint64"     ,
            "ffi_type_sint64"     ,
            "ffi_type_struct"     ,
            "ffi_type_pointer"    ,
            "ffi_type_cstring"    ,
            "ffi_type_complex"    ,
        };

        if (std::ranges::find(nullary_funcs, name) != nullary_funcs.end()) {
            auto expanded = expandArgs(args, std::move(expand_at));
            arity_check(0, expanded);

            if (name == "argv") return value::makeList(
                argv
                | std::views::transform([] (const std::string_view sv) { return std::string{sv}; })
                | std::ranges::to<std::vector<value::Value>>()
            );

            if (name == "server") return execute(stdx::get<S<"server">>(functions).value, {}, this);


            if (name == "input_str"     ) return execute(stdx::get<S<"input_str"     >>(functions).value, {}, this);
            if (name == "input_int"     ) return execute(stdx::get<S<"input_int"     >>(functions).value, {}, this);
            if (name == "statement_span") return execute(stdx::get<S<"statement_span">>(functions).value, {}, this);

            #if not WEB_PIE
            if (name == "ffi_type_int"        ) return execute(stdx::get<S<"ffi_type_int"        >>(functions).value, {}, this);
            if (name == "ffi_type_pointer"    ) return execute(stdx::get<S<"ffi_type_pointer"    >>(functions).value, {}, this);
            if (name == "ffi_type_cstring"    ) return execute(stdx::get<S<"ffi_type_cstring"    >>(functions).value, {}, this);
            if (name == "ffi_type_void"       ) return execute(stdx::get<S<"ffi_type_void"       >>(functions).value, {}, this);
            if (name == "ffi_type_float"      ) return execute(stdx::get<S<"ffi_type_float"      >>(functions).value, {}, this);
            if (name == "ffi_type_double"     ) return execute(stdx::get<S<"ffi_type_double"     >>(functions).value, {}, this);
            if (name == "ffi_type_long_double") return execute(stdx::get<S<"ffi_type_long_double">>(functions).value, {}, this);
            if (name == "ffi_type_uint8"      ) return execute(stdx::get<S<"ffi_type_uint8"      >>(functions).value, {}, this);
            if (name == "ffi_type_sint8"      ) return execute(stdx::get<S<"ffi_type_sint8"      >>(functions).value, {}, this);
            if (name == "ffi_type_uint16"     ) return execute(stdx::get<S<"ffi_type_uint16"     >>(functions).value, {}, this);
            if (name == "ffi_type_sint16"     ) return execute(stdx::get<S<"ffi_type_sint16"     >>(functions).value, {}, this);
            if (name == "ffi_type_uint32"     ) return execute(stdx::get<S<"ffi_type_uint32"     >>(functions).value, {}, this);
            if (name == "ffi_type_sint32"     ) return execute(stdx::get<S<"ffi_type_sint32"     >>(functions).value, {}, this);
            if (name == "ffi_type_uint64"     ) return execute(stdx::get<S<"ffi_type_uint64"     >>(functions).value, {}, this);
            if (name == "ffi_type_sint64"     ) return execute(stdx::get<S<"ffi_type_sint64"     >>(functions).value, {}, this);
            if (name == "ffi_type_struct"     ) return execute(stdx::get<S<"ffi_type_struct"     >>(functions).value, {}, this);
            if (name == "ffi_type_complex"    ) return execute(stdx::get<S<"ffi_type_complex"    >>(functions).value, {}, this);
            #endif
        }


        if (name == "decltype") {
            if (args.size() != 1)
                util::error("`__builtin_decltype` takes in 1 argument only: "  + call->stringify());

            return declType({args.front()->stringify(), args.front()->var_ID});

            // const auto *name = dynamic_cast<expr::Name*>(args[0].get());
            // if (not name)
            //     util::error("`__builtin_decltype` takes in proper names ony: " + call->stringify());
            // return declType({name->name, name->var_ID});
        }


        // Since this is a meta function that operates on AST nodes rather than values
        // it gets its special treatment here..
        if (name == "reset") {
            auto value1 = std::visit(*this, args[0]->variant()).value;

            if (const auto& v = getVar(args[0]->var_ID, liftName(args[0].get())); not v) util::error("Reseting an unset value: " + args[0]->stringify());
            else removeVar(args[0]->var_ID);

            return value1;
        }



        const auto unary_funcs = {
            "parse",

            "next",
            "close_server",

            "wait",
            "type"         ,
            "len"          ,
            "reverse"      ,
            "into_pack"    ,
            "into_tuple"   ,
            "eval"         ,
            "abs"          ,
            "neg"          ,
            "not"          ,
            "pop"          ,
            "pop_front"    ,
            "to_int"       ,
            "to_double"    ,
            "to_string"    ,
            "as_pack"      ,
            "dlopen"       ,
            "ptr_to_string",
            "open_file"    ,
            "close_file"   ,
            "is_file_open",
            "read_file"    ,
            "read_line"    ,
            "read_word"    ,
        };



        if (std::ranges::find(unary_funcs, name) != unary_funcs.end()) {
            auto expanded = expandArgs(args, std::move(expand_at));
            arity_check(1, expanded);


            // evaluating arguments from left to right as needed
            // first argument is always evaluated
            // const value::Value value1 = std::visit(*this, args[0]->variant()).value;
            if (name == "parse") return execute(stdx::get<S<"parse">>(functions).value, {expanded[0]}, this);

            if (name == "wait"         ) return execute(stdx::get<S<"wait"      >>(functions).value, {expanded[0]}, this);
            if (name == "type"         ) return execute(stdx::get<S<"type"      >>(functions).value, {expanded[0]}, this);
            if (name == "len"          ) return execute(stdx::get<S<"len"       >>(functions).value, {expanded[0]}, this);
            if (name == "reverse"      ) return execute(stdx::get<S<"reverse"   >>(functions).value, {expanded[0]}, this);
            if (name == "into_pack"    ) return execute(stdx::get<S<"into_pack" >>(functions).value, {expanded[0]}, this);
            if (name == "into_tuple"   ) return execute(stdx::get<S<"into_tuple">>(functions).value, {expanded[0]}, this);
            if (name == "eval"         ) return execute(stdx::get<S<"eval"      >>(functions).value, {expanded[0]}, this);
            if (name == "abs"          ) return execute(stdx::get<S<"abs"       >>(functions).value, {expanded[0]}, this);
            if (name == "neg"          ) return execute(stdx::get<S<"neg"       >>(functions).value, {expanded[0]}, this);
            if (name == "not"          ) return execute(stdx::get<S<"not"       >>(functions).value, {expanded[0]}, this);
            if (name == "pop"          ) return execute(stdx::get<S<"pop"       >>(functions).value, {expanded[0]}, this);
            if (name == "pop_front"    ) return execute(stdx::get<S<"pop_front" >>(functions).value, {expanded[0]}, this);
            if (name == "to_int"       ) return execute(stdx::get<S<"to_int"    >>(functions).value, {expanded[0]}, this);
            if (name == "to_double"    ) return execute(stdx::get<S<"to_double" >>(functions).value, {expanded[0]}, this);
            if (name == "to_string"    ) return execute(stdx::get<S<"to_string" >>(functions).value, {expanded[0]}, this);
            if (name == "as_pack"      ) return execute(stdx::get<S<"as_pack"   >>(functions).value, {expanded[0]}, this);


            #if not WEB_PIE
            if (name == "open_file"    ) {

                // gotta normalize the file path first
                if (not std::holds_alternative<std::string>(expanded[0]))
                    util::error<except::InvalidArgument>(
                        "`__builtin_open_file` expected a string for the first argument, got `" +
                        stringify(expanded[0]) + "`:\n" + call->stringify()
                    );

                std::filesystem::path path = get<std::string>(expanded[0]);

                if (not path.is_absolute()) path = root / path;

                return execute(stdx::get<S<"open_file" >>(functions).value, {value::Value(path.string())}, this);
            }
            if (name == "close_file"  ) return execute(stdx::get<S<"close_file"  >>(functions).value, {expanded[0]}, this);
            if (name == "is_file_open") return execute(stdx::get<S<"is_file_open">>(functions).value, {expanded[0]}, this);
            if (name == "read_file"   ) return execute(stdx::get<S<"read_file"   >>(functions).value, {expanded[0]}, this);
            if (name == "read_line"   ) return execute(stdx::get<S<"read_line"   >>(functions).value, {expanded[0]}, this);
            if (name == "read_word"   ) return execute(stdx::get<S<"read_word"   >>(functions).value, {expanded[0]}, this);

            if (name == "dlopen"       ) return execute(stdx::get<S<"dlopen"       >>(functions).value, {expanded[0]}, this);
            if (name == "ptr_to_string") return execute(stdx::get<S<"ptr_to_string">>(functions).value, {expanded[0]}, this);
            #endif

            if (name == "next"        ) return execute(stdx::get<S<"next"        >>(functions).value, {expanded[0]}, this);
            if (name == "close_server") return execute(stdx::get<S<"close_server">>(functions).value, {expanded[0]}, this);
        }

        // all the rest of those funcs expect 2 arguments

        const auto binary_funcs = {
            "get",
            "push",
            "remove_at",
            "object_has",
            "str_split",
            "add",
            "sub",
            "mul",
            "div",
            "bit_and",
            "bit_or",
            "xor",
            "rand_int",
            "mod",
            "pow",
            "gt",
            "geq",
            "eq",
            "leq",
            "lt",
            "write_file",
            "dlsym",
        };

        if (std::ranges::find(binary_funcs, name) != binary_funcs.end()) {
            auto expanded = expandArgs(args, std::move(expand_at));
            arity_check(2, expanded);

            const auto& value1 = expanded[0];
            const auto& value2 = expanded[1];

            // this is disgusting..I know

            if (name == "get"       ) return execute(stdx::get<S<"get"       >>(functions).value, {value1, value2}, this);
            if (name == "push"      ) return execute(stdx::get<S<"push"      >>(functions).value, {value1, value2}, this);
            if (name == "remove_at" ) return execute(stdx::get<S<"remove_at" >>(functions).value, {value1, value2}, this);
            if (name == "object_has") return execute(stdx::get<S<"object_has">>(functions).value, {value1, value2}, this);
            if (name == "str_split" ) return execute(stdx::get<S<"str_split" >>(functions).value, {value1, value2}, this);
            if (name == "add"       ) return execute(stdx::get<S<"add"     >>(functions).value, {value1, value2}, this);
            if (name == "sub"       ) return execute(stdx::get<S<"sub"     >>(functions).value, {value1, value2}, this);
            if (name == "mul"       ) return execute(stdx::get<S<"mul"     >>(functions).value, {value1, value2}, this);
            if (name == "div"       ) return execute(stdx::get<S<"div"     >>(functions).value, {value1, value2}, this);
            if (name == "mod"       ) return execute(stdx::get<S<"mod"     >>(functions).value, {value1, value2}, this);
            if (name == "pow"       ) return execute(stdx::get<S<"pow"     >>(functions).value, {value1, value2}, this);
            if (name == "bit_and"   ) return execute(stdx::get<S<"bit_and" >>(functions).value, {value1, value2}, this);
            if (name == "bit_or"    ) return execute(stdx::get<S<"bit_or"  >>(functions).value, {value1, value2}, this);
            if (name == "xor"       ) return execute(stdx::get<S<"xor"     >>(functions).value, {value1, value2}, this);
            if (name == "rand_int"  ) return execute(stdx::get<S<"rand_int">>(functions).value, {value1, value2}, this);
            if (name == "gt"        ) return execute(stdx::get<S<"gt"      >>(functions).value, {value1, value2}, this);
            if (name == "geq"       ) return execute(stdx::get<S<"geq"     >>(functions).value, {value1, value2}, this);
            if (name == "eq"        ) return execute(stdx::get<S<"eq"      >>(functions).value, {value1, value2}, this);
            if (name == "leq"       ) return execute(stdx::get<S<"leq"     >>(functions).value, {value1, value2}, this);
            if (name == "lt"        ) return execute(stdx::get<S<"lt"      >>(functions).value, {value1, value2}, this);

            #if not WEB_PIE
            if (name == "write_file") return execute(stdx::get<S<"write_file">>(functions).value, {value1, value2}, this);
            if (name == "dlsym"     ) return execute(stdx::get<S<"dlsym"     >>(functions).value, {value1, value2}, this);
            #endif

            util::error();
        }

        const auto trinary_funcs = {
            "set"      ,
            "insert_at",
            "mount"    ,
            "listen"   ,
        };

        if (std::ranges::find(trinary_funcs, name) != trinary_funcs.end()) {
            auto expanded = expandArgs(args, std::move(expand_at));
            arity_check(3, expanded);

            if (name == "set"      ) return execute(stdx::get<S<"set"      >>(functions).value, {expanded[0], expanded[1], expanded[2]}, this);
            if (name == "insert_at") return execute(stdx::get<S<"insert_at">>(functions).value, {expanded[0], expanded[1], expanded[2]}, this);

            if (name == "mount"    ) return execute(stdx::get<S<"mount"    >>(functions).value, {expanded[0], expanded[1], expanded[2]}, this);
            if (name == "listen"   ) return execute(stdx::get<S<"listen"   >>(functions).value, {expanded[0], expanded[1], expanded[2]}, this);

            util::error();
        }




        if (name == "and") {
            arity_check(2, args);

            const auto value1 = std::visit(*this, args[0]->variant()).value;

            if (not std::holds_alternative<bool>(value1)) return value1; // return first falsy value
            if (not get<bool>(value1)) return value1; // first falsey value


            return std::visit(*this, args[1]->variant()).value; // last truthy value
        }

        if (name == "or" ) {
            arity_check(2, args);
            const auto value1 = std::visit(*this, args[0]->variant()).value;

            if (not std::holds_alternative<bool>(value1)) return std::visit(*this, args[1]->variant()).value; // last falsey value


            if(get<bool>(value1)) return value1; // first truthy value
            return std::visit(*this, args[1]->variant()).value; // last falsey value
        }


        if (name == "reply") {
            auto expanded = expandArgs(args, std::move(expand_at));
            arity_check(4, expanded);
            return execute(stdx::get<S<"reply"    >>(functions).value, {expanded[0], expanded[1], expanded[2], expanded[3]}, this);
        }


        if (name == "conditional") {
            arity_check(3, args);
            const auto value1 = std::visit(*this, args[0]->variant()).value;
            const auto& then      = args[1]->variant();
            const auto& otherwise = args[2]->variant();

            if (not std::holds_alternative<bool>(value1)) return std::visit(*this, otherwise).value;

            if(get<bool>(value1)) return std::visit(*this, then).value;


            return std::visit(*this, otherwise).value;
        }


        if (name == "str_slice") {
            auto expanded = expandArgs(args, std::move(expand_at));
            arity_check(4, expanded);
            const auto& value1   = expanded[0];
            const auto& start_v  = expanded[1];
            const auto& end_v    = expanded[2];
            const auto& stride_v = expanded[3];

            if (
                not std::holds_alternative<std::string>(value1  ) or
                not std::holds_alternative<     BigInt>( start_v) or
                not std::holds_alternative<     BigInt>(   end_v) or
                not std::holds_alternative<     BigInt>(stride_v)
            )
                util::error<pie::except::InvalidArgument>(
                    "__builtin_str_slice("
                    + args[0]->stringify() + ", "
                    + args[1]->stringify() + ", "
                    + args[2]->stringify() + ", "
                    + args[3]->stringify() + ")"
                );


            const auto& str = get<std::string>(value1);
            auto start_big = std::max<BigInt> (get<BigInt>(start_v), 0);

            if (start_big >= std::numeric_limits<size_t>::max() or start_big < 0)
                util::error("Index: " + start_big.str() + " is too large for slice!");

            auto start = start_big.convert_to<size_t>();

            const auto end = std::clamp<BigInt>(get<BigInt>(end_v), 0, (BigInt)(str.length()));
            const auto stride = get<BigInt>(stride_v);

            std::string ret;
            for (; start < end; ) {
                ret += str[start];

                constexpr auto max = std::numeric_limits<size_t>::max();
                const auto res = start + stride;
                if (res >= max) break;

                start = static_cast<size_t>(res);
            }

            return ret;
        }

        util::error("Calling a builtin fuction that doesn't exist!");
    }


    value::Value builtinPrint(
        std::vector<expr::ExprPtr> args,
        std::vector<std::pair<size_t, std::vector<value::Value>>> expand_at,
        std::unordered_map<std::string, expr::ExprPtr> named_args
    ) {
        // if (args.empty()) util::error("'print' requires at least 1 positional argument passed!");

        using std::operator""sv;
        const auto allowed_named_params = {"sep"sv, "end"sv, "show_hidden"sv};

        for (const auto& [name, _] : named_args)
            if (std::ranges::find(allowed_named_params, name) == allowed_named_params.end())
                util::error("Can only have the named argument `end`, `sep`, or `show_hidden` in call to '__builtin_print': found '" + name + "'!");


        const auto sep =
            named_args.contains("sep") ?
                std::visit(*this, named_args.at("sep")->variant()).value : " ";

        const auto show_hidden = [&] {
            if (not named_args.contains("show_hidden")) return false;

            auto flag = std::visit(*this, named_args.at("show_hidden")->variant()).value;
            if (not std::holds_alternative<bool>(flag))
                util::error("`__builtin_print` requires named argument `show_hidden` to be a boolean. Got: " + value::stringify(flag));

            return get<bool>(flag);
        }();

        constexpr bool no_newline = false;

        std::optional<value::Value> separator;
        value::Value ret;
        for(size_t i{}, curr{}; auto& arg : args) {
            if (curr < expand_at.size() and i++ == expand_at[curr].first) {
                for (const auto& e : expand_at[curr++].second) {
                    if (separator) print(*separator, no_newline);

                    print(e, no_newline, show_hidden);

                    if (not separator) separator = sep;
                }
            }
            else {
                if (separator) print(*separator, no_newline, show_hidden);

                ret = std::visit(*this, arg->variant()).value;
                print(ret, no_newline, show_hidden);

                if (not separator) separator = sep;
            }
        }

        if (named_args.contains("end"))
                print(std::visit(*this, named_args.at("end")->variant()).value, no_newline);
        else puts(""); // print the new line in the end.

        return ret;
    }


    value::Value builtinConcat(std::vector<expr::ExprPtr> args) {
        if (args.size() < 2) util::error("`__builtin_concat` requires at least 2 arguments!");


        // we try to avoid repetitive appends
        // so we reserve the space beforehand

        size_t size{};
        std::vector<std::string> strings(args.size());

        for(const auto& arg : args) {
            const value::Value& v = std::visit(*this, arg->variant()).value;

            // in the future, make this accept lists, (packs?), and maps
            if (not std::holds_alternative<std::string>(v)) util::error("`__builtin_concat` only accepts strings as arguments: " + stringify(v));

            auto& string = std::move(get<std::string>(v));
            size += string.size();
            strings.push_back(std::move(string));
        }

        std::string s;
        s.reserve(size);

        for (auto& string : strings)
            s.append(std::move(string));

        return s;
    }


    value::Value defer(const expr::Call *call, std::vector<expr::ExprPtr> args) {
        if (args.empty()    ) util::error("`__builtin_defer` requires at least 1 argument: " + call->stringify());
        if (args.size () > 2) util::error("`__builtin_defer` accepts at most 2 argument: " + call->stringify());

        // 
        BigInt depth{};

        if (args.size() == 2) {
            auto depth_value = std::visit(*this, args[1]->variant()).value;
            if (not std::holds_alternative<BigInt>(depth_value))
                util::error(
                    "At call: " + call->stringify() + 
                    ", `__builtin_defer` expected an integer for optional argument `depth`. "
                    "Got: " + stringify(depth_value) +
                    "\nwhich is: " + typeOf(depth_value)->text()
                );

            depth = get<BigInt>(depth_value);

            if (depth < 0)
                util::error("`__builtin_defer` called with a negative depth level: " + call->stringify());

            // depth won't underflow since it's guarunteed not to be negative (checked above)
            if (size_t(depth) >= deferred.size())
                util::error("`__builtin_defer` called with a depth greater than the current depth: " + call->stringify());
        }



        deferred[deferred.size() - 1 - depth.convert_to<size_t>()].emplace_back(args[0], env.back());

        return args.front()->variant();
    }



    #if not WEB_PIE
    value::Value ffiCall(
        const expr::Call *call,
        std::vector<expr::ExprPtr> args,
        std::vector<std::pair<size_t, std::vector<value::Value>>> expand_at
    ) {
        // const auto args_size = argsSize(args, expand_at);
        const auto expanded_args = expandArgs(std::move(args), std::move(expand_at));
        if (expanded_args.size() < 2) util::error("`__builtin_call` requires the symbol name and the CIF!");

        if (not std::holds_alternative<value::Address>(expanded_args[0]))
            util::error("`__builtin_call` requires the first argument to be the dl symbol. Got: " + value::stringify(expanded_args[0]));
        if (not std::holds_alternative<value::Object>(expanded_args[1]))
            util::error("`__builtin_call` requires the second argument to be the a CIF object. Got: " + value::stringify(expanded_args[1]));

        const auto sym = get<value::Address>(expanded_args[0]);
        const auto pie_cif = get<value::Object>(expanded_args[1]);

        const auto reserve_size = expanded_args.size() - 2;

        std::vector<ffi_type*> param_types;
        param_types.reserve(reserve_size);

        std::vector<void*> values_pointers;
        values_pointers.reserve(reserve_size);

        // to keep the bytes "alive" for the duration of the call
        std::deque<std::vector<std::byte>> payloads;


        // Owns the ffi_type shape (for structs, the heap-allocated ffi_type tree)
        // for every argument for the lifetime of the call
        std::vector<std::unique_ptr<ffi::FFI>> arg_ffis;


        // Pie has no pointer type: a `T*` parameter that receives an Object
        // (or a List of Objects) is understood as "pass this struct (or
        // contiguous array of structs) by reference" - the interpreter
        // builds the C-side buffer(s), and after the call writes any
        // changes the C function made back into the same Pie object(s).
        struct PointerWriteback {
            std::byte* buffer;
            ffi::FFI* elem_shape;
            // Pie Object, or ListValue, either carry a shared_ptr, so mutating through them reaches the caller's original value
            value::Value target;
            bool is_array;
            size_t count;
        };
        std::vector<PointerWriteback> writebacks;

        // `__return_type` is either a plain C type id (BigInt) for scalars,
        // or a Pie Object "template" describing a struct return value.
        value::Value return_type_desc;

        // look for `param_types` and `return_types`
        bool found_params{}, found_return{};
        for (const auto& [name, _, value_ptr] : pie_cif.second->members) {
            if (name.name == "__param_types") {
                found_params = true;

                if (not std::holds_alternative<value::List>(*value_ptr)) util::error();


                const auto& list = get<value::List>(*value_ptr);
                if (list.elts->values.size() != reserve_size) // `reserve_size` instead of `args_size` because `-2` to exclude the sym and cif
                    util::error("Wrong number of arguments passed to function: " + call->stringify());


                for (
                    size_t i{};
                    // skip the first 2 arguments
                    const auto& value : expanded_args | std::views::drop(2)
                    // size_t i{}, p{2}, curr{}, val_idx{};
                    // p < expanded_args.size();
                    // ++i
                ) {
                    const auto& type = list.elts->values[i++];

                    // if (curr < expand_at.size()) {
                    //     if (p == expand_at[curr].first) {
                    //         if (val_idx < expand_at[curr].second.size()) {
                    //             value = expand_at[curr].second[val_idx++];
                    //         }
                    //         else {
                    //             p += val_idx;
                    //             val_idx = {};
                    //             ++curr;
                    //             continue;
                    //         }
                    //     }
                    //     else {
                    //         value = std::visit(*this, arg->variant()).value;
                    //     }
                    // }
                    // else {
                    //     value = std::visit(*this, arg->variant()).value;
                    //     ++p;
                    // }


                    if (not std::holds_alternative<BigInt>(type))
                        util::error("Invalid C Type: " + stringify(type));

                    const auto type_id = get<BigInt>(type);

                    if (not (type_id >= 0 or type_id <= FFI_TYPE_LAST) and type_id != FFI_TYPE_CSTRING)
                        util::error("Invalid C Type: " + type_id.str());

                    // Pointer-to-struct(s): inferred from the shape of the
                    // Pie value actually passed, not from anything declared
                    // in the CIF. An Object means "pointer to one struct";
                    // a List means "pointer to a contiguous array of
                    // structs", sized and shaped by its elements. Either
                    // way the caller just passes the object/list like any
                    // other argument.
                    if (type_id == FFI_TYPE_POINTER and
                        (std::holds_alternative<value::Object>(value) or std::holds_alternative<value::List>(value)))
                    {
                        const bool is_array = std::holds_alternative<value::List>(value);
                        size_t count = 1;
                        const value::Value* template_elem = &value;

                        if (is_array) {
                            const auto& arr_list = get<value::List>(value);
                            count = arr_list.elts->values.size();

                            if (count == 0) {
                                // nothing to point at - pass a NULL pointer, nothing to write back
                                payloads.emplace_back(sizeof(void*));
                                std::memset(payloads.back().data(), 0, sizeof(void*));

                                param_types.push_back(&ffi_type_pointer);
                                values_pointers.push_back(payloads.back().data());
                                continue;
                            }

                            template_elem = &arr_list.elts->values[0];
                        }

                        if (not std::holds_alternative<value::Object>(*template_elem))
                            util::error(
                                "A `pointer` argument was given a List, but its elements aren't structs - "
                                "pointers to arrays of raw numbers aren't supported yet: " + stringify(value)
                            );

                        auto elem_shape = ffi::prepareFFI(*template_elem, FFI_TYPE_STRUCT);
                        const size_t elem_size = elem_shape->type->size;
                        auto* elem_shape_ptr = elem_shape.get();

                        payloads.emplace_back(elem_size * count);
                        auto* array_buf = payloads.back().data();

                        if (is_array) {
                            const auto& arr_list = get<value::List>(value);
                            for (size_t elt{}; elt < count; ++elt)
                                ffi::pack(array_buf + elt * elem_size, elem_shape_ptr, arr_list.elts->values[elt], payloads);
                        }
                        else {
                            ffi::pack(array_buf, elem_shape_ptr, value, payloads);
                        }

                        payloads.emplace_back(sizeof(void*)); // the actual pointer slot libffi dereferences
                        *reinterpret_cast<std::byte**>(payloads.back().data()) = array_buf;

                        param_types.push_back(&ffi_type_pointer);
                        values_pointers.push_back(payloads.back().data());

                        writebacks.push_back({array_buf, elem_shape_ptr, value, is_array, count});
                        arg_ffis.push_back(std::move(elem_shape));

                        continue;
                    }

                    // Build the C-level shape for this argument (scalar or
                    // struct, uniformly), pack the Pie value into raw bytes
                    // according to that shape, and hand libffi a pointer to
                    // those bytes. Every int width/signedness and both float
                    // widths are derived here purely from `type_id` - Pie
                    // itself only ever deals in BigInt/double.
                    auto node = ffi::prepareFFI(value, type_id);
                    param_types.push_back(node->type);

                    payloads.emplace_back(node->type->size);
                    auto* payload = payloads.back().data();
                    ffi::pack(payload, node.get(), value, payloads);

                    values_pointers.push_back(payload);
                    arg_ffis.push_back(std::move(node));
                }
            }
            else if (name.name == "__return_type") {
                found_return = true;
                return_type_desc = *value_ptr;

                if (not std::holds_alternative<BigInt>(return_type_desc) and
                    not std::holds_alternative<value::Object>(return_type_desc))
                    util::error("`__return_type` must be a C Type or a struct template Object: " + stringify(return_type_desc));
            }
        }

        if (not found_params) util::error("Pie CIF must have member named `__param_types`: " + stringify(pie_cif));
        if (not found_return) util::error("Pie CIF must have member named `__return_type`: " + stringify(pie_cif));

        const auto return_type_id =
            std::holds_alternative<value::Object>(return_type_desc) ?
                BigInt{FFI_TYPE_STRUCT} : get<BigInt>(return_type_desc);

        auto return_shape = ffi::prepareFFI(return_type_desc, return_type_id);

        ffi_cif cif{};
        const auto result = ffi_prep_cif(
            &cif,
            FFI_DEFAULT_ABI,
            values_pointers.size(),
            return_shape->type,
            param_types.data()
        );

        if (result != FFI_OK) util::error("Failed to prepare the FFI call for: " + call->stringify());

        const auto applyWritebacks = [&writebacks] {
            for (auto& wb : writebacks) {
                if (wb.is_array) {
                    auto& list = get<value::List>(wb.target);
                    for (size_t i{}; i < wb.count; ++i)
                        ffi::unpackInto(wb.buffer + i * wb.elem_shape->type->size, wb.elem_shape, list.elts->values[i]);
                }
                else {
                    ffi::unpackInto(wb.buffer, wb.elem_shape, wb.target);
                }
            }
        };

        if (return_shape->type->type == FFI_TYPE_VOID) {
            ffi_call(&cif, reinterpret_cast<void(*)()>(sym.pointer), nullptr, values_pointers.data());
            applyWritebacks();
            return BigInt{0};
        }

        // libffi requires the return buffer to be at least `sizeof(ffi_arg)`
        // for any integer type narrower than that (it always widens small
        // integer returns internally); struct/float/double returns are
        // unaffected by the requirement but sizing generously is harmless.
        std::vector<std::byte> ret_buffer(std::max(return_shape->type->size, sizeof(ffi_arg)), std::byte{0});

        ffi_call(&cif, reinterpret_cast<void(*)()>(sym.pointer), ret_buffer.data(), values_pointers.data());
        applyWritebacks();

        // `STR` is declared distinctly from `PTR` specifically so this can happen automatically
        // A function declared to return `STR` hands back a Pie String directly (read from the returned address)
        // while `PTR` keeps returning the raw address as a BigInt.
        // The binding author picks per-function once and every call site is seamless either way.
        if (return_type_id == FFI_TYPE_CSTRING) {
            void *cstr;
            memcpy(&cstr, ret_buffer.data(), sizeof cstr);

            if (not cstr) return "";

            return std::string{reinterpret_cast<const char*>(cstr)};
        }

        auto ret_value = ffi::unpack(ret_buffer.data(), return_shape.get(), return_type_desc);

        // convenience carried over from before: a `BYTE` (uint8) return of
        // exactly 0 or 1 is treated as a Pie Bool.
        if (return_shape->type->type == FFI_TYPE_UINT8 and std::holds_alternative<BigInt>(ret_value)) {
            const auto v = get<BigInt>(ret_value);
            if (v == 0 or v == 1) ret_value = bool(v);
        }

        return ret_value;
    }
    #endif


    ValueType pieCall(const expr::Closure& func) {
        expr::Call toString_call{std::make_shared<expr::Closure>(func)};
        return std::visit(*this, toString_call.variant());
    }


    std::string stringify(const value::Value& value, const size_t indent = {}, const bool show_hidden = false) {
        if (std::holds_alternative<value::Object>(value)) {
            const auto& object = get<value::Object>(value);

            for (const auto& [name, _, value_ptr] : object.second->members) {
                if (name.name == "toString" and std::holds_alternative<expr::Closure>(*value_ptr)) {
                    auto func = objectAccess(object, "toString").value;
                    if (not std::holds_alternative<expr::Closure>(func)) continue;

                    auto result = pieCall(get<expr::Closure>(func)).value;

                    if (not std::holds_alternative<std::string>(result))
                        util::error(
                            "`.toString()` method must yield a string, got: " +
                            stringify(result) + " which is " + typeOf(result)->text()
                        );


                    return get<std::string>(result);
                }
            }
        }

        return value::stringify(value, indent, show_hidden);
    }

    void print(const value::Value& value, const bool new_line = true, const bool show_hidden = false) {
        // fall back
        std::print("{}{}", stringify(value, {}, show_hidden), new_line? "\n" : "");
    }


    type::TypePtr validateType(const type::TypePtr& type) {
        if (type::shouldReassign(type)) return type::builtins::Any();
        // //* comment this if statement if you want builtin types to remain unchanged even when they're assigned to


        if (auto var = getVar(type->ID, [&type] { return type->text(); }); var) {
            if (auto t = typeOf(var->value); not type::isType(t)) {
                if (type::isFunction(t))
                    return std::make_shared<type::Concept>(std::make_shared<value::Value>(std::move(var)->value));

                return std::make_shared<type::ValueType>(std::make_shared<value::Value>(std::move(var)->value));
            }

            if (std::holds_alternative<type::TypePtr>(var->value))
                return get<type::TypePtr>(var->value);
        }

        // else
        if (type::isBuiltin(type)) return type;


        if (const auto var_type = dynamic_cast<type::Expr*>(type.get())) {
            // if (type::isBuiltin(type)) return type;
            value::Value value = std::visit(*this, var_type->t->variant()).value; // evaluate type expression

            if (std::holds_alternative<type::TypePtr>(value))
                return get<type::TypePtr>(value);

            return 
            std::make_shared<type::ValueType>(
                std::make_shared<value::Value>(std::move(value))
            );
        }

        else if (type::isClass(type) or type::isUnion(type) or type::isEnum(type) or type::isEnumVariant(type)) {
            return type;
        }

        // else if (const auto *onion = type::isUnion(type)) {
        //     return std::make_shared<type::Union>(
        //         onion->types | std::views::transform(std::bind_front(&Visitor::validateType, this)) | std::ranges::to<std::vector>()
        //     );
        // }

        else if (const auto *func_type = type::isFunction(type)) {
            std::vector<type::TypePtr> pos_params;
            std::vector<type::TypePtr> params;
            std::vector<type::TypePtr> kw_params;

            for (auto& param : func_type->pos_params) pos_params.push_back(validateType(param));
            for (auto& param : func_type->params    ) params    .push_back(validateType(param));
            for (auto& param : func_type->kw_params ) kw_params .push_back(validateType(param));

            return std::make_shared<type::Func>(
                std::move(params),
                std::move(pos_params),
                std::move(kw_params),
                validateType(func_type->ret),
                func_type->kw_names
            );
        }
        else if (const auto *variadic_type = type::isVariadic(type)) {
            return std::make_shared<type::Variadic>(validateType(std::move(variadic_type)->type));
        }
        else if (const auto *list_type = type::isList(type)) {
            return std::make_shared<type::List>(validateType(list_type->type));
        }
        else if (const auto *map_type = type::isMap(type)) {
            return std::make_shared<type::Map>(validateType(map_type->key_type), validateType(map_type->val_type));
        }
        else if (const auto* tuple_type = type::isTuple(type)) {
            std::vector<type::TypePtr> types;

            for (const auto& type : tuple_type->types)
                types.push_back(validateType(type));

            return type::TupleOf(std::move(types));
        }


        util::error("'" + type->text() + "' does not name a type!");
    }


    type::TypePtr validateValueType(const value::Value& value) {
        // do I wanna call validate here??
        if (std::holds_alternative<type::TypePtr>(value)) return get<type::TypePtr>(value);
        // if (std::holds_alternative<type::TypePtr>(value)) return validateType(get<type::TypePtr>(value));


        if (auto t = typeOf(value); not type::isType(t)) {
            if (type::isFunction(t))
                return std::make_shared<type::Concept>(std::make_shared<value::Value>(value));

            return std::make_shared<type::ValueType>(std::make_shared<value::Value>(value));
        }


        return std::make_shared<type::ValueType>(std::make_shared<value::Value>(std::move(value)));
    }



    type::TypePtr typeOf(const value::Value& value) {
        if (std::holds_alternative<expr::Node > (value)) return type::builtins::Syntax();
        if (std::holds_alternative<BigInt     > (value)) return type::builtins::Int();
        if (std::holds_alternative<double     > (value)) return type::builtins::Double();
        if (std::holds_alternative<bool       > (value)) return type::builtins::Bool();
        if (std::holds_alternative<std::string> (value)) return type::builtins::String();

        // Type types
        if (std::holds_alternative<type::TypePtr> (value)) return type::builtins::Type();

        if (std::holds_alternative<expr::Closure>(value)) {
            // just copy everything
            return std::make_shared<type::Func>(get<expr::Closure>(value).type);
        }

        if (std::holds_alternative<value::BuiltinFunction>(value)) {
            return type::builtins::BuiltinFunction();
        }

        if (std::holds_alternative<value::Object>(value)) {
            return std::make_shared<type::Class>(
                std::make_shared<value::ClassValue>(
                    *dynamic_cast<const type::Class*>(get<value::Object>(value).first.get())->cls
                )
            );
        }

        if (std::holds_alternative<value::EnumObject>(value)) {
            return get<value::EnumObject>(value).type;
        }

        if (std::holds_alternative<value::Pack>(value)) {
            auto values = std::ranges::fold_left(
                get<value::Pack>(value)->values,
                std::vector<type::TypePtr>{},
                [this] (auto acc, const auto& elt) {
                    acc.push_back(typeOf(elt));
                    return acc;
                }
            );


            if (values.empty()) return std::make_shared<type::Variadic>(type::builtins::_());

            const bool same = std::ranges::all_of(values, [tp = values[0]] (const auto& t) { return *t == *tp; });

            // if (same) return std::make_shared<type::VariadicType>(std::move(values)[0]);
            if (same) return type::VariadicOf(std::move(values)[0]);

            // return std::make_shared<type::VariadicType>(type::builtins::Any());
            return type::VariadicOf(type::builtins::Any());
            // return same ? std::make_shared<type::VariadicType>(values[0]) : non_typed_pack;
        }

        if (std::holds_alternative<value::List>(value)) {
            auto values = std::ranges::fold_left(
                get<value::List>(value).elts->values,
                std::vector<type::TypePtr>{},
                [this] (auto acc, const auto& elt) {
                    acc.push_back(typeOf(elt));
                    return acc;
                }
            );


            // if (values.empty()) return std::make_shared<type::ListType>(type::builtins::_());
            if (values.empty()) return type::ListOf(type::builtins::_());

            const bool same = std::ranges::all_of(values, [tp = values[0]] (const auto& t) { return *t == *tp; });

            // if (same) return std::make_shared<type::ListType>(std::move(values)[0]);
            if (same) return type::ListOf(std::move(values)[0]);


            return type::ListOf(type::UnionOf(std::move(values)));
        }

        if (std::holds_alternative<value::Map>(value)) {
            // auto values = std::ranges::fold_left(
            //     get<value::MapValue>(value).items->map,
            //     std::vector<std::pair<type::TypePtr, type::TypePtr>>{},
            //     [this] (auto acc, const auto& elt) {
            //         acc.push_back({typeOf(elt.first), typeOf(elt.second), });

            //         return acc;
            //     }
            // );
            auto keys = std::ranges::fold_left(
                get<value::Map>(value).items->map,
                std::vector<type::TypePtr>{},
                [this] (auto acc, const auto& elt) {
                    acc.push_back({typeOf(elt.first)});
                    return acc;
                }
            );
            // checking this here instead of wasting time checking the values too
            // if (keys.empty()) return std::make_shared<type::MapType>(type::builtins::_(), type::builtins::_());
            if (keys.empty()) return std::make_shared<type::Map>(type::builtins::Any(), type::builtins::Any());

            auto values = std::ranges::fold_left(
                get<value::Map>(value).items->map,
                std::vector<type::TypePtr>{},
                [this] (auto acc, const auto& elt) {
                    acc.push_back({typeOf(elt.second)});
                    return acc;
                }
            );

            // we know it ain't empty since we already check it up there


            const bool same_key = std::ranges::all_of(keys  , [tp = keys[0]  ] (const auto& t) { return *t== *tp; });
            const bool same_val = std::ranges::all_of(values, [tp = values[0]] (const auto& t) { return *t== *tp; });

            if (same_key and same_val)
                return std::make_shared<type::Map>(std::move(keys)[0], std::move(values)[0]);
                // return type::MapOf(std::move(keys)[0], std::move(values)[0]);

            if (same_key)
                return type::MapOf(std::move(keys)[0], type::builtins::Any());
                // return type::MapOf(std::move(keys)[0], type::UnionOf(std::move(values)));

            if (same_val)
                return type::MapOf(type::builtins::Any(), std::move(values)[0]);
                // return type::MapOf(type::UnionOf(std::move(keys)), std::move(values)[0]);


            return type::MapOf(type::builtins::Any(), type::builtins::Any());
            // return type::MapOf(type::UnionOf(std::move(keys)), type::UnionOf(std::move(values)));
        }

        if (std::holds_alternative<value::Tuple>(value)) {
            auto values = std::ranges::fold_left(
                get<value::Tuple>(value).elts->values,
                std::vector<type::TypePtr>{},
                [this] (auto acc, const auto& elt) {
                    acc.push_back(typeOf(elt));
                    return acc;
                }
            );


            return type::TupleOf(std::move(values));
        }


        if (std::holds_alternative<value::Address>(value)) {
            return type::builtins::Address();
        }


        util::error("Unknown Type for value: " + stringify(value));
    }


    type::TypePtr declType(const expr::StringID& name) const {
        if (const auto var = getVar(name.ID, [&name = name.name] { return name; }); var) {
            return var->type;
        }

        util::error("Name `" + name.name + "` not found inside `__builtin_decltype`!");
    }


    // value::Value eval(expr::ExprPtr& expr) { return std::visit(*this, expr->variant()).value; }


    struct ScopeGuard {
        Visitor* v;


        template <std::same_as<value::Environment>... E>
        ScopeGuard(Visitor* t, const E&... es) : v{t} {
            v->scope();

            (addEnv(es), ...);
        }

        template <std::same_as<value::Environment>... E>
        ScopeGuard(Visitor* t, value::EnvTag tag, const E&... es) : v{t} {
            v->scope(tag);

            (addEnv(es), ...);
        }

        void addEnv(const value::Environment& e) {
            for (const auto& [ID, var] : e) {
                const auto& [name, value, type] = var;
                v->addVar(name.name, ID, value, type);
            }
        }

        void addOps(const Operators& ops) {
            for (const auto& [name, op] : ops)
                v->env.back()->nonpre_op_env[name] = op->clone();
        }

        void addPrefixOps(const Operators& ops) {
            for (const auto& [name, op] : ops)
                v->env.back()->prefix_op_env[name] = op->clone();
        }


        ScopeGuard(const ScopeGuard&) = delete;
        ScopeGuard& operator=(const ScopeGuard&) = delete;

        ScopeGuard(ScopeGuard&& other) noexcept {
            v = other.v;
            other.v = nullptr;
        }

        ScopeGuard& operator=(ScopeGuard and other) noexcept {
            v = other.v;
            other.v = nullptr;
            return *this;
        }

        ~ScopeGuard() { if (v) v->unscope(); }
    };


    void scope(const value::EnvTag tag = value::EnvTag::NONE) {
        env.push_back(std::make_shared<value::Env>(value::Env{{}, {}, {}, tag}));
        deferred.emplace_back();
    }


    void unscope() {

        for (auto& [expr, env] : deferred.back() | std::views::reverse) {
            ScopeGuard sg{this, env->env};
            sg.addPrefixOps(env->prefix_op_env);
            sg.addOps(env->nonpre_op_env);

            std::visit(*this, expr->variant());
        }

        deferred.pop_back();
        env.pop_back();
    }


    value::Value addVar(
        const std::string& name,
        const size_t ID,
        const value::ValuePtr& v,
        const type::TypePtr& t = type::builtins::Any(),
        NameSpace* space = nullptr
    ) {
        env.back()->env[ID] = {{name, space}, v, t};
        return *v;
    }

    // void addEnv(const value::Environment& e) {
    //     for (const auto& [key, var] : e) {
    //         const auto& [name, value, type] = var;

    //         env.back().first[key] = {name, value, type};
    //     }
    // }


    bool isRef(const size_t ID) const {

        for (size_t i = env.size(); i-- > 0; ) {
            if (env[i]->env.contains(ID)) {
                const auto& [ref, _, __] = env[i]->env.at(ID);
                return ref.isRef();
            }

            if (env[i]->tag == value::EnvTag::FUNC) break;
        }

        if (env.front()->env.contains(ID)) {
            const auto& [ref, _, __] = env.front()->env.at(ID);
            return ref.isRef();
        }

        return false;


        // for (const auto& e : std::views::reverse(env)) {
        //     if (e->env.contains(ID)) {
        //         const auto& [named_ref, _, __] = e->env.at(ID);
        //         return named_ref.isRef();
        //     }
        // }


        // return false;
    }


    std::optional<ValueType> dynamicLookup(const std::string& name) const {
        for (const auto& e : std::views::reverse(env)) {
            for (const auto& [_, val] : e->env)
            if (get<value::SpaceRef>(val).name == name) {
                const auto& [_, value_ptr, type_ptr] = val;
                return {{*value_ptr, type_ptr}};
            }
        }

        if (const auto var = checkMemberInThisObject(name); var) return *var;


        for (const auto& ns : std::views::reverse(current_space)) {
            for (const auto& [_, val] : ns->members)
            if (get<value::SpaceRef>(val).name == name) {
                const auto& [_, value_ptr, type_ptr] = val;
                return {{*value_ptr, type_ptr}};
            }
        }


        return {};
    }


    std::optional<ValueType> localLookup(const size_t ID) const {
        // check scopes, but don't jump functions
        for (size_t i = env.size(); i-- > 0; ) {
            if (env[i]->env.contains(ID)) {
                const auto& [_, value_ptr, type] = env[i]->env.at(ID);
                return {{*value_ptr, type}};
            }

            if (env[i]->tag == value::EnvTag::FUNC) break;
        }

        // check globals only
        if (env.front()->env.contains(ID)) {
            const auto& [_, value_ptr, type] = env.front()->env.at(ID);
            return {{*value_ptr, type}};
        }

        return {};
    }



    std::optional<ValueType> getVar(const ssize_t id, auto name) const {
        if (id == -1) return {};

        if (id == std::to_underlying(analysis::SemanticalAnalysis::ReservedIDs::DYNAMIC))
            return dynamicLookup(name());

        if (const auto var = localLookup(id); var) return var;

        if (const auto var = checkMemberInThisObject(id); var) return *var;

        for (const auto& ns : std::views::reverse(current_space)) {
            if (ns->members.contains(id)) {
                const auto& [_, value_ptr, type_ptr] = ns->members.at(id);
                return {{*value_ptr, type_ptr}};
            }
        }

        // a variable from an enclosing call: readable, but never found by assignment
        // if constexpr (not STRICT)
        for (const auto& e : std::views::reverse(env)) {
            if (e->env.contains(id)) {
                const auto& [_, value_ptr, type_ptr] = e->env.at(id);
                return {{*value_ptr, type_ptr}};
            }
        }


        return {};
    }



    bool changeVar(const size_t ID, const value::Value& v) {
        // for (size_t i = env.size(); i-- > 0; ) {
        //     if (env[i]->env.contains(ID)) {
        //         // const auto& [_, value_ptr, type] = env[i]->env.at(ID);
        //         *get<1>(env[i]->env.at(ID)) = v;
        //         return true;
        //     }

        //     if (env[i]->tag == value::EnvTag::FUNC) break;
        // }

        // if (env.front()->env.contains(ID)) {
        //     // const auto& [_, value_ptr, type] = env.front()->env.at(ID);
        //     *get<1>(env.front()->env.at(ID)) = v;
        //     return true;
        // }

        // return false;

        for (auto rev_it = env.rbegin(); rev_it != env.rend(); ++rev_it)
            if ((*rev_it)->env.contains(ID)) {
                // const auto& t = rev_it->first.at(ID);
                // (*rev_it).first[name] = {std::make_shared<value::Value>(v), t};
                // get<1>(rev_it->first.at(ID)) = std::make_shared<value::Value>(v);
                *get<1>((*rev_it)->env.at(ID)) = v;

                return true;
            }

        return false;
    }

    // std::optional<std::pair<value::Value, type::TypePtr>> globalLookup(const std::string& name) const {
    //     if (env[0].first.contains(name)) {
    //         const auto& [value_ptr, type_ptr] = env[0].first.at(name);
    //         return {{*value_ptr, type_ptr}};
    //     }

    //     return {};
    // }


    void removeVar(const size_t ID) {
        for(auto& e : std::views::reverse(env)) {
            if (e->env.contains(ID)) {
                e->env.erase(ID);
                return;
            }
        }

        // env.erase(ID);
    }


    static value::Environment envStackToEnvMap(const std::vector<std::pair<value::Environment, value::EnvTag>>& env) {
        value::Environment e;
        for(const auto& curr_env : env)
            for(const auto& [key, value] : curr_env.first)
                e[key] = value; // I want the recent values (higher in the stack) to be the ones captured
        return e;
    }



    void printEnv(const value::Environment& e) noexcept {
        // const auto& e = envStackToEnvMap();

        for (const auto& [ID, v] : e) {
            const auto& [name, value, type] = v;

            if (name.isRef()) {
                std::println("[{}] {}::{}: {} = {}", ID, name.space->name, name.name, type->text(), stringify(*value));
            }
            else {
                std::println("[{}] {}: {} = {}", ID, name.name, type->text(), stringify(*value));
            }
        }
    }



    void addBuiltinGlobals(const size_t ID) {

        auto nextID = [ID = ID] mutable {
            auto index = ID++;
            // skip reserved IDs
            if (index == std::to_underlying(analysis::SemanticalAnalysis::ReservedIDs::UNNAMED)) {
                index += analysis::SemanticalAnalysis::RESERVED_IDS_SIZE;
                ID = index + 1;
            }

            return index;
        };


        auto& globals = env.front()->env;

        constexpr auto global_namespace = nullptr;

        globals.insert({
            nextID(),
            {
                {"Any", global_namespace},
                std::make_shared<value::Value>(type::builtins::Any()),
                type::builtins::Any()
            }
        });
        globals.insert({
            nextID(),
            {
                {"Int", global_namespace},
                std::make_shared<value::Value>(type::builtins::Int()),
                type::builtins::Any()
            }
        });
        globals.insert({
            nextID(),
            {
                {"Double", global_namespace},
                std::make_shared<value::Value>(type::builtins::Double()),
                type::builtins::Any()
            }
        });
        globals.insert({
            nextID(),
            {
                {"String", global_namespace},
                std::make_shared<value::Value>(type::builtins::String()),
                type::builtins::Any()
            }
        });
        globals.insert({
            nextID(),
            {
                {"Bool", global_namespace},
                std::make_shared<value::Value>(type::builtins::Bool()),
                type::builtins::Any()
            }
        });
        globals.insert({
            nextID(),
            {
                {"Syntax", global_namespace},
                std::make_shared<value::Value>(type::builtins::Syntax()),
                type::builtins::Any()
            }
        });
        globals.insert({
            nextID(),
            {
                {"Type", global_namespace},
                std::make_shared<value::Value>(type::builtins::Type()),
                type::builtins::Any()
            }
        });

        for (const auto& builtin : NAMES | std::views::drop(7)) // drop the first 7 names, which are the builtin types, not functions
            globals.insert({
                nextID(),
                {
                    {builtin, global_namespace},
                    std::make_shared<value::Value>(value::BuiltinFunction{builtin}),
                    type::builtins::Any()
                }
            });
    }

};


} // namespace interp
} // namespace pie

#undef LAZY
