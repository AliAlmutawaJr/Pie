#include "Expr.hxx"

#include <algorithm>
#include <ranges>

#include "../Utils/utils.hxx"
#include "../Declarations.hxx"
#include "../Lex/Token.hxx"

namespace pie::expr {


bool optionalMatches(const ExprPtr& mine, const ExprPtr& theirs, Captures& captures) {
    if (not mine or not theirs) return not mine and not theirs;
    return mine->matches(theirs.get(), captures);
}

bool sameType(const type::TypePtr& mine, const type::TypePtr& theirs) {
    if (not mine or not theirs) return not mine and not theirs; // if they're both null, I guess they're equal

    return *mine == *theirs;
}

ExprPtr fill(const ExprPtr& e, const Fillings& fillings) {
    if (not e) return e;

    auto spliced = e->fillWith(fillings);
    return spliced ? spliced : e;
}



Num::Num(std::string n, util::SourceSpan sp) noexcept : Expr{std::move(sp)}, num{std::move(n)} { }

std::string Num::stringify(const size_t) const { return num; }

bool Num::matches(Expr *code, Captures&) const {
    const auto* that = dynamic_cast<const Num*>(code);
    return that and num == that->num;
}

bool Num::involvesName(const std::string_view sv) const { return sv == stringify(); }

Node Num::variant() { return this; }




Bool::Bool(const bool b, util::SourceSpan sp) noexcept : Expr{std::move(sp)}, boolean{b} { }

std::string Bool::stringify(const size_t) const { return boolean ? "true" : "false"; }

bool Bool::matches(Expr *code, Captures&) const {
    const auto* that = dynamic_cast<const Bool*>(code);
    return that and boolean == that->boolean;
}

bool Bool::involvesName(const std::string_view sv) const { return sv == stringify(); }

Node Bool::variant() { return this; }




String::String(std::string s, util::SourceSpan sp) noexcept : Expr{std::move(sp)} , str{std::move(s)} {}

std::string String::stringify(const size_t) const { return '"' + str + '"'; }

bool String::matches(Expr *code, Captures&) const {
    const auto* that = dynamic_cast<const String*>(code);
    return that and str == that->str;
}

bool String::involvesName(const std::string_view sv) const { return sv == stringify(); }

Node String::variant() { return this; }




FString::FString(std::string s, std::vector<std::pair<size_t, ExprPtr>> es, util::SourceSpan sp) noexcept
: Expr{std::move(sp)}, str{std::move(s)}, exprs{std::move(es)} { }

std::string FString::stringify(const size_t indent) const {
    std::string s;


    for (size_t i{}, e{}; i < str.size() or e < exprs.size(); ++i) {
        for (; e < exprs.size() and exprs[e].first == i; ++e) {
            s += '{' + exprs[e].second->stringify(indent + 2) + '}';
        }

        if (i < str.size()) s.push_back(str[i]);
    }

    return '"' + s + '"';
}

bool FString::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const FString*>(code);
    if (not that or str != that->str or exprs.size() != that->exprs.size()) return false;

    for (const auto& [mine, theirs] : std::views::zip(exprs, that->exprs))
        if (mine.first != theirs.first or not mine.second->matches(theirs.second.get(), captures)) return false;

    return true;
}

bool FString::involvesName(const std::string_view sv) const {
    for (const auto& expr : exprs)
        if (expr.second->involvesName(sv)) return true;

    return sv == stringify();
}

ExprPtr FString::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<FString>(*this);
    for (auto& [_, e] : copy->exprs) e = fill(e, fillings);
    return copy;
}

Node FString::variant() { return this; }





Name::Name(std::string n, util::SourceSpan sp) noexcept : Expr{std::move(sp)}, name{std::move(n)} { }

std::string Name::stringify(const size_t) const { return name; }

bool Name::matches(Expr *code, Captures&) const {
    const auto* that = dynamic_cast<const Name*>(code);
    return that and name == that->name;
}

bool Name::involvesName(const std::string_view sv) const { return sv == stringify(); }

Node Name::variant() { return this; }





List::List(std::vector<ExprPtr> elts, util::SourceSpan sp) noexcept : Expr{std::move(sp)}, elements{std::move(elts)} { }

std::string List::stringify(const size_t indent) const {
    if (elements.empty()) return "{}";


    std::string s = "{";
    for (const auto& elt : elements) {
        s += elt->stringify(indent + 4) + ", ";
    }

    s.pop_back(); s.pop_back();

    return s + "}";
}

bool List::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const List*>(code);
    return that and sequenceMatches(elements, that->elements, captures);
}

bool List::involvesName(const std::string_view sv) const {
    return sv == stringify() or std::ranges::any_of(elements, [sv] (const auto& e) {
        return e->involvesName(sv);
    });
}

ExprPtr List::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<List>(*this);
    copy->elements = fillSequence(elements, fillings);
    return copy;
}

Node List::variant() { return this; }





Map::Map(std::vector<std::pair<ExprPtr, ExprPtr>> elts, util::SourceSpan sp) noexcept : Expr{std::move(sp)}, items{std::move(elts)} { }

std::string Map::stringify(const size_t indent) const {
    if (items.empty()) return "{:}";


    std::string s = "{";
    for (const auto& [key, value] : items) {
        s += key->stringify(indent + 4) + ": " + value->stringify(indent + 4) + ", ";
    }

    s.pop_back(); s.pop_back();

    return s + "}";
}

bool Map::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Map*>(code);
    if (not that or items.size() != that->items.size()) return false;

    for (const auto& [mine, theirs] : std::views::zip(items, that->items)) {
        if (not mine.first ->matches(theirs.first .get(), captures)) return false;
        if (not mine.second->matches(theirs.second.get(), captures)) return false;
    }

    return true;
}

bool Map::involvesName(const std::string_view sv) const {
    return sv == stringify() or std::ranges::any_of(items, [sv] (const auto& e) {
        const auto& [key, value] = e;
        return key->involvesName(sv) or value->involvesName(sv); 
    });
}

ExprPtr Map::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Map>(*this);
    for (auto& [key, value] : copy->items) {
        key   = fill(key  , fillings);
        value = fill(value, fillings);
    }
    return copy;
}

Node Map::variant() { return this; }





Tuple::Tuple(std::vector<ExprPtr> elts, util::SourceSpan sp) noexcept : Expr{std::move(sp)}, elts{std::move(elts)} { }

std::string Tuple::stringify(const size_t indent) const {
    if (elts.empty()) return "()";
    if (elts.size() == 1) return '(' + elts.front()->stringify(indent + 4) + ",)";


    std::string s = '(' + elts.front()->stringify(indent + 4);
    for (const auto& elt : elts | std::views::drop(1)) {
        s +=  + ", " + elt->stringify(indent + 4);
    }

    s += ')';

    return s;
}

bool Tuple::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Tuple*>(code);
    return that and sequenceMatches(elts, that->elts, captures);
}

bool Tuple::involvesName(const std::string_view sv) const {
    return sv == stringify()
        or std::ranges::any_of(
            elts, 
            [sv] (const auto& e) { return e->involvesName(sv); }
        );
}

ExprPtr Tuple::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Tuple>(*this);
    copy->elts = fillSequence(elts, fillings);
    return copy;
}

Node Tuple::variant() { return this; }





Expansion::Expansion(ExprPtr p, util::SourceSpan sp) noexcept : Expr{std::move(sp)}, pack{std::move(p)} { }

std::string Expansion::stringify(const size_t indent) const {
    return pack->stringify(indent) + "...";
}

bool Expansion::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Expansion*>(code);
    return that and pack->matches(that->pack.get(), captures);
}

bool Expansion::involvesName(const std::string_view sv) const {
    return sv == stringify() or pack->involvesName(sv);
}

ExprPtr Expansion::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Expansion>(*this);
    copy->pack = fill(pack, fillings);
    return copy;
}

Node Expansion::variant() { return this; }

UnaryFold::UnaryFold(ExprPtr p, std::string o, const bool l2r, util::SourceSpan sp) noexcept
: Expr{std::move(sp)}, pack{std::move(p)}, op{std::move(o)}, left_to_right{l2r}
{ }

std::string UnaryFold::stringify(const size_t indent) const {
    if (left_to_right)
        return '(' + pack->stringify(indent) + ' ' + op + " ...)";
    else
        return "(... " + op + ' ' + pack->stringify(indent) + ')';
}

bool UnaryFold::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const UnaryFold*>(code);
    return that and op == that->op and left_to_right == that->left_to_right and pack->matches(that->pack.get(), captures);
}

bool UnaryFold::involvesName(const std::string_view sv) const {
    return sv == stringify() or pack->involvesName(sv);
}

ExprPtr UnaryFold::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<UnaryFold>(*this);
    copy->pack = fill(pack, fillings);
    return copy;
}

Node UnaryFold::variant() { return this; }

SeparatedUnaryFold::SeparatedUnaryFold(ExprPtr l, ExprPtr r, std::string o1, std::string o2, util::SourceSpan sp) noexcept
: Expr{std::move(sp)}, lhs{std::move(l)}, rhs{std::move(r)}, op1{std::move(o1)}, op2{std::move(o2)}
{ }

std::string SeparatedUnaryFold::stringify(const size_t indent) const {
    return '(' + lhs->stringify(indent) + ' ' + op1 + " ... " + op2 + ' ' + rhs->stringify(indent) + ')';
}

bool SeparatedUnaryFold::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const SeparatedUnaryFold*>(code);
    return that
        and op1 == that->op1
        and op2 == that->op2
        and lhs->matches(that->lhs.get(), captures)
        and rhs->matches(that->rhs.get(), captures);
}

bool SeparatedUnaryFold::involvesName(const std::string_view sv) const {
    return sv == stringify() or lhs->involvesName(sv) or rhs->involvesName(sv);
}

ExprPtr SeparatedUnaryFold::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<SeparatedUnaryFold>(*this);
    copy->lhs = fill(lhs, fillings);
    copy->rhs = fill(rhs, fillings);
    return copy;
}

Node SeparatedUnaryFold::variant() { return this; }

BinaryFold::BinaryFold(ExprPtr p, ExprPtr i, std::string o, const bool l2r, ExprPtr s, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
pack{std::move(p)},
init{std::move(i)},
op{std::move(o)},
left_to_right{std::move(l2r)},
sep{std::move(s)}
{ }

std::string BinaryFold::stringify(const size_t indent) const {
    if (left_to_right and sep) 
        return '(' + init->stringify(indent) + ' ' + op + ' ' + pack->stringify(indent) + ' ' + op + " ... " + op + ' ' + sep->stringify(indent) + ')';

    if (left_to_right)
        return '(' + init->stringify(indent) + ' ' + op + ' ' + pack->stringify(indent) + ' ' + op + " ...)";

    if (sep)
        return '(' + sep->stringify(indent) + ' ' + op  + " ... " + op + ' ' + pack->stringify(indent) + ' ' + op + ' ' + init->stringify(indent) + ')';

    else // I know this else only attaches to the above if, but it looks aesthetically appealing
        return "(... " + op + ' ' + pack->stringify(indent) + ' ' + op + ' ' + init->stringify(indent) + ')';
}

bool BinaryFold::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const BinaryFold*>(code);
    return that
        and op == that->op
        and left_to_right == that->left_to_right
        and pack->matches(that->pack.get(), captures)
        and init->matches(that->init.get(), captures)
        and optionalMatches(sep, that->sep, captures);
}

bool BinaryFold::involvesName(const std::string_view sv) const {
    return sv == stringify() or pack->involvesName(sv) or init->involvesName(sv);
}

ExprPtr BinaryFold::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<BinaryFold>(*this);
    copy->pack = fill(pack, fillings);
    copy->init = fill(init, fillings);
    copy->sep = fill(sep, fillings);
    return copy;
}

Node BinaryFold::variant() { return this; }

Assignment::Assignment(ExprPtr l, type::TypePtr t, ExprPtr r, const bool s, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
lhs{std::move(l)},
type{std::move(t)},
rhs{std::move(r)},
is_syntax{s}
{ }

std::string Assignment::stringify(const size_t indent) const {
    if (auto name = dynamic_cast<const Name*>(lhs.get()); name and not type::shouldReassign(type)) {
        return name->stringify(indent) + ": " + type->text(indent + 4) + " = " + rhs->stringify(indent + 4);
    }

    return lhs->stringify(indent) + " = " + rhs->stringify(indent + 4);
}

bool Assignment::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Assignment*>(code);
    return that
        and is_syntax == that->is_syntax
        and rhs->matches(that->rhs.get(), captures)
        and typeMatches(type, that->type, captures)
        and lhs->matches(that->lhs.get(), captures);
}

bool Assignment::involvesName(const std::string_view sv) const {
    // todo: check the type
    return sv == stringify() or lhs->involvesName(sv) or rhs->involvesName(sv);
}

ExprPtr Assignment::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Assignment>(*this);
    copy->lhs = fill(lhs, fillings);
    copy->type = fillType(type, fillings);
    copy->rhs = fill(rhs, fillings);
    return copy;
}

Node Assignment::variant() { return this; }

InferredAssignment::InferredAssignment(std::string n, ExprPtr r, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
name{std::move(n)},
rhs{std::move(r)}
{ }

std::string InferredAssignment::stringify(const size_t indent) const {
    return name.name + " := " + rhs->stringify(indent + 4);
}

bool InferredAssignment::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const InferredAssignment*>(code);
    return that and name.name == that->name.name and rhs->matches(that->rhs.get(), captures);
}

bool InferredAssignment::involvesName(const std::string_view sv) const {
    return sv == stringify() or name.name == sv or rhs->involvesName(sv);
}

ExprPtr InferredAssignment::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<InferredAssignment>(*this);
    copy->rhs = fill(rhs, fillings);
    return copy;
}

Node InferredAssignment::variant() { return this; }

Hole::Hole(ExprPtr e, const bool p, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
expr{std::move(e)},
pack{p}
{ }

std::string Hole::stringify([[maybe_unused]] const size_t indent) const {
    auto name = expr->stringify();

    if (pack) return std::string{HOLE_PREFIX} + "..." + name;

    if (dynamic_cast<const Name*>(expr.get())) return std::string{HOLE_PREFIX} + name;

    return std::string{HOLE_PREFIX} + '{' + name + '}';
}

bool Hole::involvesName(const std::string_view sv) const {
    return sv == stringify() or expr->involvesName(sv);
}

bool Hole::matches(Expr *code, Captures& captures) const {
    // `sequenceMatches` handles rest holes..
    // getting here means one isn't in a list of things
    if (pack) util::error();


    auto name = expr->stringify();

    // the same hole twice (`\a + \a`) has to capture the same code both times
    if (const auto it = captures.find(name); it != captures.end()) {
        Captures none;
        return it->second->matches(code, none);
    }

    captures[name] = ExprPtr{ExprPtr{}, code};
    return true;
}

ExprPtr Hole::fillWith(const Fillings& fillings) const {
    // `fillSequence` handles rest holes..
    // getting here means one isn't in a list of things
    if (pack) util::error();

    auto name = expr->stringify();

    if (not fillings.contains(name)) util::error("Name '" + name + "' not found in fillings!");

    return fillings.at(name);
}

Node Hole::variant() { return this; }

bool sequenceMatches(const std::vector<ExprPtr>& mine, const std::vector<ExprPtr>& theirs, Captures& captures) {
    const auto isPack = [] (const ExprPtr& e) {
        const auto hole = dynamic_cast<const Hole*>(e.get());
        return hole and hole->pack;
    };


    std::string name;
    size_t rests{};

    for (const auto& e : mine | std::views::filter(isPack)) {
        const auto n = static_cast<const Hole&>(*e).expr->stringify();

        if (rests != 0 and n != name) util::error("Pack holes in the same list of things need to have the same name!");

        name = n;
        ++rests;
    }


    const size_t singles = mine.size() - rests;

    if (rests == 0 and theirs.size() != singles) return false;
    if (theirs.size() < singles) return false;

    // every copy of the pack hole captures the same things, so they all take the same number of them
    if (rests != 0 and (theirs.size() - singles) % rests != 0) return false;
    const size_t each = rests == 0 ? 0 : (theirs.size() - singles) / rests;


    size_t t{};
    for (const auto& m : mine) {
        if (not isPack(m)) {
            if (not m->matches(theirs[t++].get(), captures)) return false;
            continue;
        }

        auto taken = std::make_shared<List>();
        for (size_t k{}; k < each; ++k) taken->elements.push_back(ExprPtr{ExprPtr{}, theirs[t++].get()});

        // the same pack hole again has to capture the same things
        if (const auto it = captures.find(name); it != captures.end()) {
            Captures none;
            if (not it->second->matches(taken.get(), none)) return false;
        }
        else captures[name] = std::move(taken);
    }

    return true;
}

std::vector<ExprPtr> fillSequence(const std::vector<ExprPtr>& es, const Fillings& fillings) {
    std::vector<ExprPtr> spliced;

    for (const auto& e : es) {
        const auto hole = dynamic_cast<const Hole*>(e.get());

        if (not hole or not hole->pack) {
            spliced.push_back(fill(e, fillings));
            continue;
        }

        // a rest pack is filled with a `List` of everything that goes in its place
        const auto& filling = fillings.at(hole->expr->stringify());
        const auto list = dynamic_cast<const List*>(filling.get());
        if (not list) util::error("Pack hole `" + hole->stringify() + "` has to be filled with a list-like thing!");

        spliced.insert(spliced.end(), list->elements.begin(), list->elements.end());
    }

    return spliced;
}

Syntax::Syntax(ExprPtr e, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
expr{std::move(e)}
{ }

std::string Syntax::stringify(const size_t indent) const {
    return '`' + expr->stringify(indent + 4) + '`';
}

bool Syntax::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Syntax*>(code);
    return that and expr->matches(that->expr.get(), captures);
}

bool Syntax::involvesName(const std::string_view sv) const {
    return sv == stringify() or expr->involvesName(sv);
}

ExprPtr Syntax::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Syntax>(*this);
    copy->expr = fill(expr, fillings);
    return copy;
}

Node Syntax::variant() { return this; }

namespace unpack {

Pattern::Pattern(type::TypePtr type, ExprPtr value) noexcept
: type{std::move(type)}, value{std::move(value)} { }

// Expr::Expr(ExprPtr e, type::TypePtr type, ExprPtr value) noexcept
// : Pattern{std::move(type), std::move(value)}, expr{std::move(e)} { }

Expr::Expr(const bool d, ExprPtr e, type::TypePtr type, ExprPtr value) noexcept
: Pattern{std::move(type), std::move(value)}, dotted{d}, expr{std::move(e)} { }

List::List(Patterns p, type::TypePtr type, ExprPtr value) noexcept
: Pattern{std::move(type), std::move(value)}, patterns{std::move(p)} { }

Pack::Pack(PatternPtr pat) noexcept
: pattern{std::move(pat)} { }

Syntax::Syntax(ExprPtr e, std::vector<std::shared_ptr<Hole>> hs) noexcept
: expr{std::move(e)}, holes{std::move(hs)} { }

std::string stringifyPattern(const unpack::Pattern *pattern, const size_t indent) {
    std::string s;
    if (auto expr = dynamic_cast<const unpack::Expr*>(pattern)) {
        if (expr->expr) {
            if (expr->dotted) s = ".";
            s += expr->expr->stringify();
        }
    }
    else if (auto list = dynamic_cast<const unpack::List*>(pattern)) {
        s += '{';

        for (const auto& pat : list->patterns)
            s += stringifyPattern(pat.get(), indent + 4) + ", ";


        // removing the trailing comma
        if (not list->patterns.empty()) {
            s.pop_back();
            s.pop_back();
        }

        s += '}';
    }
    // else if (auto map = dynamic_cast<const unpack::Map*>(pattern)) {
    //     s += '{';
    //     for (const auto& [key, value] : map->patterns) {
    //         s +=
    //             stringifyPattern(key  .get(), indent + 4)
    //             + ": " +
    //             stringifyPattern(value.get(), indent + 4)
    //             + ", ";
    //     }

    //     // removing the trailing comma
    //     s.pop_back();
    //     s.pop_back();

    //     s += '}';
    // }
    else if (auto pack = dynamic_cast<const unpack::Pack*>(pattern)) {
        s += "...";

        // if (pack->expr) s += pack->expr->stringify(indent + 4);
        if (pack->pattern) s += stringifyPattern(pack->pattern.get(), indent + 4);
    }
    else if (auto syn = dynamic_cast<const unpack::Syntax*>(pattern)) {
        s = '`' + syn->expr->stringify(indent) + '`';
    }
    else util::error();


    if (pattern->type ) s += ": "  + pattern->type ->text     (indent + 4);
    if (pattern->value) s += " = " + pattern->value->stringify(indent + 4);

    return s;
}

bool patternMatches(const Pattern *mine, const Pattern *theirs, Captures& captures) {
    if (not mine or not theirs) return not mine and not theirs;

    if (not typeMatches(mine->type, theirs->type, captures)) return false;
    if (not optionalMatches(mine->value, theirs->value, captures)) return false;

    if (auto e = dynamic_cast<const Expr*>(mine)) {
        const auto t = dynamic_cast<const Expr*>(theirs);
        return t and optionalMatches(e->expr, t->expr, captures);
    }

    if (auto list = dynamic_cast<const List*>(mine)) {
        const auto t = dynamic_cast<const List*>(theirs);
        if (not t or list->patterns.size() != t->patterns.size()) return false;

        for (const auto& [p1, p2] : std::views::zip(list->patterns, t->patterns))
            if (not patternMatches(p1.get(), p2.get(), captures)) return false;

        return true;
    }

    if (auto pack = dynamic_cast<const Pack*>(mine)) {
        const auto t = dynamic_cast<const Pack*>(theirs);
        return t and patternMatches(pack->pattern.get(), t->pattern.get(), captures);
    }

    if (auto syn = dynamic_cast<const Syntax*>(mine)) {
        const auto t = dynamic_cast<const Syntax*>(theirs);
        return t and syn->expr->matches(t->expr.get(), captures);
    }

    return false;
}

PatternPtr splicePattern(const Pattern *pattern, const Fillings& fillings) {
    if (not pattern) return nullptr;

    PatternPtr copy;

    if (auto e = dynamic_cast<const Expr*>(pattern)) {
        auto c = std::make_shared<Expr>(*e);
        c->expr = fill(e->expr, fillings);
        copy = std::move(c);
    }
    else if (auto list = dynamic_cast<const List*>(pattern)) {
        auto c = std::make_shared<List>(*list);
        for (auto& sub : c->patterns) sub = splicePattern(sub.get(), fillings);
        copy = std::move(c);
    }
    else if (auto pack = dynamic_cast<const Pack*>(pattern)) {
        auto c = std::make_shared<Pack>(*pack);
        c->pattern = splicePattern(pack->pattern.get(), fillings);
        copy = std::move(c);
    }
    else if (auto code = dynamic_cast<const Syntax*>(pattern)) {
        copy = std::make_shared<Syntax>(*code); // its holes are its own
    }
    else util::error();

    copy->value = fill(pattern->value, fillings);
    copy->type  = fillType(pattern->type, fillings);

    return copy;
}

bool patternInvolves(const unpack::Pattern *pattern, const std::string_view sv) {

    if (auto expr = dynamic_cast<const unpack::Expr*>(pattern)) {
        return expr->expr->involvesName(sv);
    }
    else if (auto list = dynamic_cast<const unpack::List*>(pattern)) {
        for (const auto& pat : list->patterns)
            if (patternInvolves(pat.get(), sv)) return true;
    }
    // else if (auto map = dynamic_cast<const unpack::Map*>(pattern)) {
    //     for (const auto& [key, value] : map->patterns) {
    //         if (patternInvolves(key  .get(), sv)) return true;
    //         if (patternInvolves(value.get(), sv)) return true;
    //     }
    // }
    else if (auto pack = dynamic_cast<const unpack::Pack*>(pattern)) {
        // return pack->expr->involvesName(sv);
        if (pack->pattern) return patternInvolves(pack->pattern.get(), sv);
    }
    else if (auto syn = dynamic_cast<const unpack::Syntax*>(pattern)) {
        return syn->expr->involvesName(sv);
    }
    else util::error();

    return false;
}

}

Unpackment::Unpackment(unpack::PatternPtr p, type::TypePtr type, ExprPtr r, util::SourceSpan sp) noexcept
:
expr::Expr{std::move(sp)}, // `Expr : Pattern` shadows expr::Expr, hence the qualified name
pattern{std::move(p)},
type{std::move(type)},
rhs{std::move(r)}
{ }

std::string Unpackment::stringify(const size_t indent) const {
    std::string s = stringifyPattern(pattern.get(), indent + 4);

    if (not type::shouldReassign(type)) {
        s += ": " + type->text(indent + 4);
    }

    s += " = " + rhs->stringify(indent + 4);
    return s;
}

bool Unpackment::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Unpackment*>(code);
    return that
        and unpack::patternMatches(pattern.get(), that->pattern.get(), captures)
        and typeMatches(type, that->type, captures)
        and rhs->matches(that->rhs.get(), captures);
}

bool Unpackment::involvesName(const std::string_view sv) const {
    return sv == stringify()
        or patternInvolves(pattern.get(), sv)
        or rhs->involvesName(sv);
}

ExprPtr Unpackment::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Unpackment>(*this);
    copy->pattern = unpack::splicePattern(pattern.get(), fillings);
    copy->type = fillType(type, fillings);
    copy->rhs = fill(rhs, fillings);
    return copy;
}

Node Unpackment::variant() { return this; }

InferredUnpackment::InferredUnpackment(unpack::PatternPtr p, ExprPtr r, util::SourceSpan sp) noexcept
:
expr::Expr{std::move(sp)}, // `Expr : Pattern` shadows expr::Expr, hence the qualified name
pattern{std::move(p)},
rhs{std::move(r)}
{ }

std::string InferredUnpackment::stringify(const size_t indent) const {
    return stringifyPattern(pattern.get(), indent + 4)
        + " := "
        + rhs->stringify(indent + 4);
}

bool InferredUnpackment::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const InferredUnpackment*>(code);
    return that
        and unpack::patternMatches(pattern.get(), that->pattern.get(), captures)
        and rhs->matches(that->rhs.get(), captures);
}

bool InferredUnpackment::involvesName(const std::string_view sv) const {
    return sv == stringify()
        or patternInvolves(pattern.get(), sv)
        or rhs->involvesName(sv);
}

ExprPtr InferredUnpackment::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<InferredUnpackment>(*this);
    copy->pattern = unpack::splicePattern(pattern.get(), fillings);
    copy->rhs = fill(rhs, fillings);
    return copy;
}

Node InferredUnpackment::variant() { return this; }

Class::Class(std::vector<std::tuple<Name, type::TypePtr, ExprPtr>> f, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
fields{std::move(f)}
{ }

std::string Class::stringify(const size_t indent) const {

    std::string s = "class {\n";

    const std::string space(indent + 4, ' ');
    for (const auto& [name, type, expr] : fields) {
        s += space + name.stringify() + ": ";

        if (type::shouldReassign(type)) s += "Any";
        else                            s += type->text(indent + 4);

        s += " = " + expr->stringify(indent + 4) + ";\n";
    }


    return s + std::string(indent, ' ') + '}';
}

bool Class::involvesName(const std::string_view sv) const {
    return sv == stringify() or std::ranges::any_of(fields,
        [sv] (const auto& e) {
            const auto& [name, type, expr] = e;
            return name.involvesName(sv)
                or type->text() == sv
                or expr->involvesName(sv);
        }
    );
}

bool Class::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Class*>(code);
    if (not that or fields.size() != that->fields.size()) return false;


    for (const auto& [mine, theirs] : std::views::zip(fields, that->fields)) {
        const auto& [my_name, my_type, my_expr] = mine;
        const auto& [his_name, his_type, his_expr] = theirs;

        if (my_name.name != his_name.name)                  return false;
        if (not typeMatches(my_type, his_type, captures))   return false;
        if (not my_expr->matches(his_expr.get(), captures)) return false;
    }

    return true;
}

ExprPtr Class::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Class>(*this);

    for (auto& [_, type, value] : copy->fields) {
        type  = fillType(type , fillings);
        value = fill    (value, fillings);
    }

    return copy;
}

Node Class::variant() { return this; }

Union::Union(std::vector<type::TypePtr> ts, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
types{std::move(ts)}
{ }

std::string Union::stringify(const size_t indent) const {
    std::string s = "union {\n";

    const std::string space(indent + 4, ' ');
    for (const auto& type : types) {
        s += space + type->text(indent + 4) + ";\n";
    }

    return s + std::string(indent, ' ') + "}";
}

bool Union::involvesName(const std::string_view name) const {
    const type::Expr t{std::make_shared<expr::Name>(std::string{name}, util::SourceSpan{})};

    for (const auto& type : types)
        if (type->involvesT(t)) return true;

    return false;
}

bool Union::matches(Expr *code, [[maybe_unused]] Captures& captures) const {
    const auto* that = dynamic_cast<const Union*>(code);
    if (not that or types.size() != that->types.size()) return false;

    for (const auto& [mine, theirs] : std::views::zip(types, that->types))
        if (not typeMatches(mine, theirs, captures)) return false;
        // if (not mine->matches(theirs.get(), captures)) return false;

    return true;
}

ExprPtr Union::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Union>(*this);
    for (auto& type : copy->types) type = fillType(type, fillings);
    return copy;
}

Node Union::variant() { return this; }

Enum::Enum(std::vector<Variant> varis, std::vector<std::tuple<Name, type::TypePtr, ExprPtr>> fs, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
variants{std::move(varis)},
fields{std::move(fs)}
{ }

std::string Enum::stringify(const size_t indent) const {
    std::string s = "enum {\n";

    const auto stringifyVariant = [] (const Variant& var, const size_t indent) {
        std::string s = var.name + " {\n";
        const std::string space(indent + 4, ' ');
        for (std::string comma; const auto& member : var.members) {
            s += comma + space;

            if (not member.name.empty()) s += member.name + ": ";

            s += member.type->text(indent + 4);

            comma = ",\n";
        }

        return s + '}';
    };

    const std::string space(indent + 4, ' ');
    for (const auto& variant : variants) {

        s += space + stringifyVariant(variant, indent + 4) + ",\n";
    }

    if (variants.size()) { s.pop_back(); s.pop_back(); s.push_back('\n'); }



    if (fields.size()) {
        if (variants.size()) { s.pop_back(); s.push_back(';'); s.push_back('\n'); }

        for (const auto& [name, type, expr] : fields) {
            s += space + name.stringify() + ": ";
            s += type::shouldReassign(type) ? "Any" : type->text(indent + 4);
            s += " = " + expr->stringify(indent + 4) + ";\n";
        }
    }

    return s + std::string(indent, ' ') + '}';
}

bool Enum::involvesName(const std::string_view sv) const {
    return sv == stringify()
    or std::ranges::any_of(variants, [sv] (const auto& var) { return var.name == sv; })
    or std::ranges::any_of(fields,
        [sv] (const auto& e) {
            const auto& [name, type, expr] = e;
            return name.involvesName(sv)
                or type->text() == sv
                or expr->involvesName(sv);
        }
    );;
}

bool Enum::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Enum*>(code);
    if (
        not that or
        variants.size() != that->variants.size() or
        fields.size() != that->fields.size()
    ) return false;


    for (const auto& [mine, theirs] : std::views::zip(variants, that->variants)) {
        if (mine.name != theirs.name) return false;
        if (mine.members.size() != theirs.members.size()) return false;

        for (const auto& [m1, m2] : std::views::zip(mine.members, theirs.members)) {
            if (m1.name != m2.name or not typeMatches(m1.type, m1.type, captures)) return false;
        }
    }

    for (const auto& [mine, theirs] : std::views::zip(fields, that->fields)) {
        const auto& [my_name, my_type, my_expr] = mine;
        const auto& [his_name, his_type, his_expr] = theirs;

        if (my_name.name != his_name.name)                  return false;
        if (not typeMatches(my_type, his_type, captures))   return false;
        if (not my_expr->matches(his_expr.get(), captures)) return false;
    }

    return true;
}

ExprPtr Enum::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Enum>(*this);

    for (auto& var : copy->variants) {
        for (auto& [_, type] : var.members) {
            type = fillType(type, fillings);
        }
    }


    for (auto& [_, type, value] : copy->fields) {
        type  = fillType(type , fillings);
        value = fill    (value, fillings);
    }

    return copy;
}

Node Enum::variant() { return this; }

Match::Match(ExprPtr e, std::vector<Case> cs, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
expr{std::move(e)},
cases{std::move(cs)}
{ }

std::string Match::stringify(const size_t indent) const {
    std::string s = "match " + expr->stringify(indent) + " {\n";

    for (const std::string space(indent + 4, ' '); const auto& kase : cases) {
        s += space;

        s += unpack::stringifyPattern(kase.pattern.get(), indent + 4);

        if (kase.guard) s += " & " + kase.guard->stringify(indent + 4);
        s += " => " + kase.body->stringify(indent + 4) + ";\n";
    }


    return s + std::string(indent, ' ') + "}";
}

bool Match::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Match*>(code);
    if (not that or cases.size() != that->cases.size() or not expr->matches(that->expr.get(), captures)) return false;

    for (const auto& [mine, theirs] : std::views::zip(cases, that->cases)) {
        if (not unpack::patternMatches(mine.pattern.get(), theirs.pattern.get(), captures)) return false;
        if (not optionalMatches(mine.guard, theirs.guard, captures)) return false;
        if (not mine.body->matches(theirs.body.get(), captures)) return false;
    }

    return true;
}

ExprPtr Match::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Match>(*this);
    copy->expr = fill(expr, fillings);

    for (auto& kase : copy->cases) {
        kase.pattern = unpack::splicePattern(kase.pattern.get(), fillings);
        kase.guard   = fill(kase.guard, fillings);
        kase.body    = fill(kase.body , fillings);
    }

    return copy;
}

bool Match::involvesName(const std::string_view sv) const {
    return sv == stringify() or expr->involvesName(sv);
}

Node Match::variant() { return this; }

Type::Type(type::TypePtr t, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
type{std::move(t)}
{ }

std::string Type::stringify(const size_t indent) const { return type->text(indent); }

bool Type::involvesName(const std::string_view) const {
    return false; // false
}

bool Type::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Type*>(code);
    return that and typeMatches(type, that->type, captures);
}

ExprPtr Type::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Type>(*this);
    copy->type = fillType(type, fillings);
    return copy;
}

Node Type::variant() { return this; }

bool typeSequenceMatches(const std::vector<type::TypePtr>& mine, const std::vector<type::TypePtr>& theirs, Captures& captures) {
    constexpr auto typePack = [] (const type::TypePtr& t) {
        const auto e = type::isExpr(t);
        const auto hole = e ? dynamic_cast<const Hole*>(e->t.get()) : nullptr;
        return hole and hole->pack ? hole : nullptr;
    };

    const auto packs = std::ranges::count_if(mine, [typePack] (const auto& t) { return typePack(t) != nullptr; });
    if (packs > 1) util::error("Only one pack hole per list of types!");

    const size_t singles = mine.size() - packs;
    if (packs == 0 ? theirs.size() != singles : theirs.size() < singles) return false;

    size_t t{};
    for (const auto& m : mine) {
        const auto hole = typePack(m);
        if (not hole) {
            if (not typeMatches(m, theirs[t++], captures)) return false;
            continue;
        }

        auto taken = std::make_shared<List>();
        for (size_t k = singles; k < theirs.size(); ++k) taken->elements.push_back(std::make_shared<Type>(theirs[t++]));

        const auto name = hole->expr->stringify();
        if (const auto it = captures.find(name); it != captures.end()) {
            Captures none;
            if (not it->second->matches(taken.get(), none)) return false;
        }
        else captures[name] = std::move(taken);
    }

    return true;
}

type::TypePtr fillType(const type::TypePtr& t, const Fillings& fillings) {
    if (not t) return t;


    auto copy = t->clone();
    const auto each = [&fillings] (std::vector<type::TypePtr>& ts) {
        std::vector<type::TypePtr> filled;

        for (const auto& sub : ts) {
            const auto hole = [&sub] () {
                const auto e = type::isExpr(sub);
                const auto hole = e ? dynamic_cast<const Hole*>(e->t.get()) : nullptr;
                return hole and hole->pack ? hole : nullptr;
            }();

            if (not hole) {
                filled.push_back(fillType(sub, fillings));
                continue;
            }

            const auto list = dynamic_cast<const List*>(fillings.at(hole->expr->stringify()).get());
            if (not list) util::error("Pack hole `" + hole->stringify() + "` has to be filled with a list-like thing!");

            for (const auto& e : list->elements) {
                if (const auto t = dynamic_cast<const Type*>(e.get())) filled.push_back(t->type);
                else filled.push_back(std::make_shared<type::Expr>(e));
            }
        }

        ts = std::move(filled);
    };

    if      (auto e = dynamic_cast<type::Expr    *>(copy.get())) e->t    = fill    (e->t   , fillings);
    else if (auto l = dynamic_cast<type::List    *>(copy.get())) l->type = fillType(l->type, fillings);
    else if (auto v = dynamic_cast<type::Variadic*>(copy.get())) v->type = fillType(v->type, fillings);
    else if (auto m = dynamic_cast<type::Map     *>(copy.get())) {
        m->key_type = fillType(m->key_type, fillings);
        m->val_type = fillType(m->val_type, fillings);
    }
    else if (auto tu = dynamic_cast<type::Tuple  *>(copy.get())) each(tu->types);
    else if (auto u  = dynamic_cast<type::Union  *>(copy.get())) each(u->types);
    else if (auto f  = dynamic_cast<type::Func   *>(copy.get())) {
        each(f->pos_params);
        each(f->params);
        each(f->kw_params);
        f->ret = fillType(f->ret, fillings);
    }

    return copy;
}

bool typeMatches(const type::TypePtr& mine, const type::TypePtr& theirs, Captures& captures) {
    if (not mine or not theirs) return not mine and not theirs;


    if (const auto e = type::isExpr(mine)) {
        // `$t` on its own matches any type, and captures it
        if (const auto hole = dynamic_cast<const Hole*>(e->t.get()); hole and not hole->pack) {
            const auto name = hole->expr->stringify();
            auto captured = std::make_shared<Type>(theirs);

            if (const auto it = captures.find(name); it != captures.end()) {
                Captures none;
                return it->second->matches(captured.get(), none);
            }

            captures[name] = std::move(captured);
            return true;
        }

        const auto t = type::isExpr(theirs);
        return t ? e->t->matches(t->t.get(), captures) : sameType(mine, theirs);
    }

    if (const auto m = type::isList(mine)) {
        const auto t = type::isList(theirs);
        return t and typeMatches(m->type, t->type, captures);
    }

    if (const auto m = type::isVariadic(mine)) {
        const auto t = type::isVariadic(theirs);
        return t and typeMatches(m->type, t->type, captures);
    }

    if (const auto m = type::isMap(mine)) {
        const auto t = type::isMap(theirs);
        return t and typeMatches(m->key_type, t->key_type, captures) and typeMatches(m->val_type, t->val_type, captures);
    }

    if (const auto m = type::isTuple(mine)) {
        const auto t = type::isTuple(theirs);
        return t and typeSequenceMatches(m->types, t->types, captures);
    }

    if (const auto m = type::isUnion(mine)) {
        const auto t = type::isUnion(theirs);
        return t and typeSequenceMatches(m->types, t->types, captures);
    }

    if (const auto m = type::isFunction(mine)) {
        const auto t = type::isFunction(theirs);
        return t
            and m->kw_names == t->kw_names
            and typeSequenceMatches(m->pos_params, t->pos_params, captures)
            and typeSequenceMatches(m->params    , t->params    , captures)
            and typeSequenceMatches(m->kw_params , t->kw_params , captures)
            and typeMatches(m->ret, t->ret, captures);
    }

    return sameType(mine, theirs);
}

Loop::Loop(ExprPtr b, unpack::PatternPtr v, ExprPtr k, ExprPtr e, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
kind{std::move(k)},
var{std::move(v)},
body{std::move(b)},
els{std::move(e)}
{ }

std::string Loop::stringify(const size_t indent) const {
    std::string s = "loop ";

    if (var) s += unpack::stringifyPattern(var.get(), indent + 4) + (kind ? " : " : ": ");

    if (kind) s += kind->stringify(indent + 4) + ' ';

    // s += " {\n";

    s += body->stringify(indent + 4);

    // s += "\n" + std::string(indent, ' ') + "}";

    if (els) s += " => " + els->stringify();

    return s;
}

bool Loop::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Loop*>(code);

    return that
        and unpack::patternMatches(var.get(), that->var.get(), captures)
        and optionalMatches(kind, that->kind, captures)
        and body->matches(that->body.get(), captures)
        and optionalMatches(els, that->els, captures);

    // if (not that) return false;

    // if (not var  != not that->var ) return false;
    // if (not kind != not that->kind) return false;

    // // body can never be null!
    // // if (not body != not that->body) return false;

    // if (not els  != not that->els ) return false;


    // if (var  and not unpack::patternMatches(var.get(), that->var.get(), captures)) return false;

    // if (kind and not kind->matches(that->kind.get(), captures)) return false;
    // if (els  and not els ->matches(that->els .get(), captures)) return false;

    // return body->matches(that->body.get(), captures);
}

ExprPtr Loop::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Loop>(*this);
    copy->var  = unpack::splicePattern(var.get(), fillings);
    copy->kind = fill(kind, fillings);
    copy->body = fill(body, fillings);
    copy->els  = fill(els , fillings);
    return copy;
}

bool Loop::involvesName(const std::string_view sv) const {
    if (sv == stringify()) return true;
    if (var and unpack::patternInvolves(var.get(), sv)) return true;
    if (kind and kind->involvesName(sv)) return true;
    if (body->involvesName(sv)) return true;
    if (els and els->involvesName(sv)) return true;

    return false;
}

Node Loop::variant() { return this; }

Break::Break(ExprPtr e, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
expr{std::move(e)}
{ }

std::string Break::stringify(const size_t indent) const {
    if (expr) return "break " + expr->stringify(indent + 4);

    return "break";
}

bool Break::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Break*>(code);
    return that and optionalMatches(expr, that->expr, captures);
}

bool Break::involvesName(const std::string_view sv) const {
    return sv == stringify() or expr->involvesName(sv);
}

ExprPtr Break::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Break>(*this);
    copy->expr = fill(expr, fillings);
    return copy;
}

Node Break::variant() { return this; }

Continue::Continue(ExprPtr e, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
expr{std::move(e)}
{ }

std::string Continue::stringify(const size_t indent) const {
    if (expr) return "continue " + expr->stringify(indent + 4);

    return "continue";
}

bool Continue::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Continue*>(code);
    return that and optionalMatches(expr, that->expr, captures);
}

bool Continue::involvesName(const std::string_view sv) const {
    return sv == stringify() or expr->involvesName(sv);
}

ExprPtr Continue::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Continue>(*this);
    copy->expr = fill(expr, fillings);
    return copy;
}

Node Continue::variant() { return this; }

ListComp::ListComp(ExprPtr b, unpack::PatternPtr v, ExprPtr k, ExprPtr g, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
var{std::move(v)},
kind{std::move(k)},
guard{std::move(g)},
body{std::move(b)}
{ }

std::string ListComp::stringify(const size_t indent) const {
    std::string s = "{loop ";

    if (var ) s += unpack::stringifyPattern(var.get(), indent + 4);
    if (kind) s += ' ' + kind->stringify(indent + 4);
    if (guard) s += ", " + guard->stringify(indent + 4);

    return s + " => " + body->stringify(indent + 4) + "}";
}

bool ListComp::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const ListComp*>(code);

    return that
        and unpack::patternMatches(var.get(), that->var.get(), captures)
        and optionalMatches(kind , that->kind , captures)
        and optionalMatches(guard, that->guard, captures)
        and body->matches(that->body.get(), captures);

    // if (not that) return false;

    // if (not var   != not that->var  ) return false;
    // if (not kind  != not that->kind ) return false;
    // if (not guard != not that->guard) return false;


    // if (var  and not unpack::patternMatches(var.get(), that->var.get(), captures)) return false;

    // if (kind and not kind->matches(that->kind.get(), captures)) return false;

    // return body->matches(that->body.get(), captures);
}

ExprPtr ListComp::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<ListComp>(*this);
    copy->var   = unpack::splicePattern(var.get(), fillings);
    copy->kind  = fill(kind , fillings);
    copy->guard = fill(guard, fillings);
    copy->body  = fill(body , fillings);
    return copy;
}

bool ListComp::involvesName(const std::string_view sv) const {
    return sv == stringify()
        or (var and sv == unpack::stringifyPattern(var.get()))
        or (kind and kind->involvesName(sv))
        or (guard and guard->involvesName(sv))
        or body->involvesName(sv);
}

Node ListComp::variant() { return this; }

MapComp::MapComp(ExprPtr b1, ExprPtr b2, unpack::PatternPtr v, ExprPtr k, ExprPtr g, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
var{std::move(v)},
kind{std::move(k)},
guard{std::move(g)},
body1{std::move(b1)},
body2{std::move(b2)}
{ }

std::string MapComp::stringify(const size_t indent) const {
    std::string s = "{loop ";

    if (var  ) s += unpack::stringifyPattern(var.get(), indent + 4);
    if (kind ) s += ' ' + kind->stringify(indent + 4);
    if (guard) s += ", " + guard->stringify(indent + 4);

    return s + " => " + body1->stringify(indent + 4) + ": " + body2->stringify() + "}";
}

bool MapComp::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const MapComp*>(code);

    return that
        and unpack::patternMatches(var.get(), that->var.get(), captures)
        and optionalMatches(kind , that->kind , captures)
        and optionalMatches(guard, that->guard, captures)
        and body1->matches(that->body1.get(), captures)
        and body2->matches(that->body2.get(), captures);

    // if (not that) return false;

    // if (not var   != not that->var  ) return false;
    // if (not kind  != not that->kind ) return false;
    // if (not guard != not that->guard) return false;


    // if (var  and not unpack::patternMatches(var.get(), that->var.get(), captures)) return false;

    // if (kind and not kind->matches(that->kind.get(), captures)) return false;

    // return body1->matches(that->body1.get(), captures) and body2->matches(that->body2.get(), captures);
}

bool MapComp::involvesName(const std::string_view sv) const {
    return sv == stringify()
        or (var and sv == unpack::stringifyPattern(var.get()))
        or (kind and kind->involvesName(sv))
        or (guard and guard->involvesName(sv))
        or body1->involvesName(sv)
        or body2->involvesName(sv);
}

ExprPtr MapComp::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<MapComp>(*this);
    copy->var   = unpack::splicePattern(var.get(), fillings);
    copy->kind  = fill(kind , fillings);
    copy->guard = fill(guard, fillings);
    copy->body1 = fill(body1, fillings);
    copy->body2 = fill(body2, fillings);
    return copy;
}

Node MapComp::variant() { return this; }

Access::Access(ExprPtr v, ExprPtr m, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
var{std::move(v)},
member{std::move(m)}
{ }

std::string Access::stringify(const size_t indent) const {
    return var->stringify(indent) + '.' + member->stringify(indent + 4);
}

bool Access::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Access*>(code);
    return that
    and var->matches(that->var.get(), captures)
    and member->matches(that->member.get(), captures);
}

bool Access::involvesName(const std::string_view sv) const {
    return sv == stringify() or var->involvesName(sv);
}

ExprPtr Access::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Access>(*this);
    copy->var = fill(var, fillings);
    return copy;
}

Node Access::variant() { return this; }




Namespace::Namespace(std::string n, std::vector<ExprPtr> exprs, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
name{std::move(n)},
space{std::move(exprs)}
{ }

std::string Namespace::stringify(const size_t indent) const {
    std::string s = "space " + name + " {\n";

    for (const std::string spacing(indent + 4, ' '); const auto& expr : space) {
        s += spacing + expr->stringify(indent + 4) + ";\n";
    }

    return s + std::string(indent, ' ') + "}";
}

bool Namespace::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Namespace*>(code);
    return that and name == that->name and sequenceMatches(space, that->space, captures);
}

bool Namespace::involvesName(const std::string_view) const {
    return false; // temp
}

ExprPtr Namespace::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Namespace>(*this);
    copy->space = fillSequence(space, fillings);
    return copy;
}

Node Namespace::variant() { return this; }




Use::Use(bool g, std::vector<std::string> ns, ExprPtr e, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
global{g},
spaces{std::move(ns)},
expr{std::move(e)}
{ }

std::string Use::stringify(const size_t) const {
    std::string s;

    for (const auto& space : spaces)
        s += space + "::";

    return (global ? "use ::" : "use " ) + s + expr->stringify();
}

bool Use::matches(Expr *code, Captures&) const {
    const auto* that = dynamic_cast<const Use*>(code);
    return that and global == that->global and expr->stringify() == that->expr->stringify() and spaces == that->spaces;
}

bool Use::involvesName(const std::string_view sv) const {
    return sv == stringify();
}

Node Use::variant() { return this; }



UseSpace::UseSpace(const bool g, std::vector<std::string> ns, const bool ops, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
global{g},
spaces{std::move(ns)},
pull_ops{ops}
{ }

std::string UseSpace::stringify(const size_t) const {
    std::string s = "use space ";

    if (global) {
        for (const auto& space : spaces)
            s += "::" + space;
    }
    else {
        s += spaces[0];
        for (const auto& space : spaces | std::views::drop(1))
            s += "::" + space;
    }

    return s + (pull_ops ? "::" : "");
}

bool UseSpace::matches(Expr *code, Captures&) const {
    const auto* that = dynamic_cast<const UseSpace*>(code);
    return that
        and global == that->global
        and pull_ops == that->pull_ops
        and spaces == that->spaces;
}

bool UseSpace::involvesName(const std::string_view sv) const {
    return sv == stringify();
}

Node UseSpace::variant() { return this; }

UseFix::UseFix(bool g, std::vector<std::string> ns, const token::TokenKind f, std::string op, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
global{g},
spaces{std::move(ns)},
filter{f},
op_name{std::move(op)}
{ }

std::string UseFix::stringify(const size_t) const {
    std::string s = "use ";
    if (filter != token::TokenKind::NONE) {
        for (const char c : std::string_view{token::stringify(filter)})
            s += tolower(c);

        s += ' ';
    }



    if (global) {
        for (const auto& space : spaces)
            s += "::" + space;
    }
    else {
        s += spaces[0];
        for (const auto& space : spaces | std::views::drop(1))
            s += "::" + space;
    }

    return s + "::" + op_name;
}

bool UseFix::matches(Expr *code, Captures&) const {
    const auto* that = dynamic_cast<const UseFix*>(code);
    return that
        and global == that->global
        and op_name == that->op_name
        and filter == that->filter
        and spaces == that->spaces;
}

bool UseFix::involvesName(const std::string_view sv) const {
    return sv == stringify();
}

Node UseFix::variant() { return this; }

Import::Import(std::filesystem::path p, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
path{std::move(p)}
{ }

std::string Import::stringify(const size_t) const {
    std::string s = path.begin()->c_str();
    if (s == "/") s = "::";

    for (const auto& p : path | std::views::drop(1)) {
        if (s == "::") s +=        p.string();
        else           s += "::" + p.string();
    }


    return "import " + s;
}

bool Import::matches(Expr *code, Captures&) const {
    const auto* that = dynamic_cast<const Import*>(code);
    return that and path == that->path;
}

bool Import::involvesName(const std::string_view) const { return false; }

Node Import::variant() { return this; }



SpaceAccess::SpaceAccess(bool g, std::vector<std::string> s, ExprPtr e, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
global{g},
spaces{std::move(s)},
expr{std::move(e)}
{ }

std::string SpaceAccess::stringify(const size_t indent) const {

    std::string s;

    for (const auto& sp : spaces)
        s += sp + "::";

    return (global ? "::" : "") + s + expr->stringify(indent + 4);
}

bool SpaceAccess::matches(Expr *code, Captures&) const {
    const auto* that = dynamic_cast<const SpaceAccess*>(code);
    return that and global == that->global and spaces == that->spaces and expr->stringify() == that->expr->stringify();
}

bool SpaceAccess::involvesName(const std::string_view) const {
    return false; // qualified names don't involve other names!
}

Node SpaceAccess::variant() { return this; }



Grouping::Grouping(ExprPtr e, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
expr{std::move(e)}
{ }

std::string Grouping::stringify(const size_t indent) const {
    // return '(' + expr->stringify(indent) + ')';
    return expr->stringify(indent);
}

bool Grouping::matches(Expr *code, Captures& captures) const {
    return code and expr->matches(code, captures); // skip the parens
    // const auto* that = dynamic_cast<const Grouping*>(code);
    // return that and expr->matches(that->expr.get(), captures);
}

bool Grouping::involvesName(const std::string_view sv) const {
    return sv == stringify() or expr->involvesName(sv);
}

ExprPtr Grouping::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Grouping>(*this);
    copy->expr = fill(expr, fillings);
    return copy;
}

Node Grouping::variant() { return this; }

UnaryOp::UnaryOp(std::string o, ExprPtr e, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
op{std::move(o)},
expr{std::move(e)}
{ }

std::string UnaryOp::stringify(const size_t indent) const {
    return '(' + op + ' ' + expr->stringify(indent) + ')';
}

bool UnaryOp::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const UnaryOp*>(code);
    return that and op == that->op and expr->matches(that->expr.get(), captures);
}

bool UnaryOp::involvesName(const std::string_view sv) const {
    return sv == stringify() or expr->involvesName(sv);
}

ExprPtr UnaryOp::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<UnaryOp>(*this);
    copy->expr = fill(expr, fillings);
    return copy;
}

Node UnaryOp::variant() { return this; }

BinOp::BinOp(ExprPtr e1, std::string o, ExprPtr e2, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
lhs{std::move(e1)},
op{std::move(o)},
rhs{std::move(e2)}
{ }

std::string BinOp::stringify(const size_t indent) const {
    return '(' + lhs->stringify(indent) + ' ' + op + ' ' + rhs->stringify(indent) + ')';
}

bool BinOp::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const BinOp*>(code);
    return that and op == that->op and lhs->matches(that->lhs.get(), captures) and rhs->matches(that->rhs.get(), captures);
}

bool BinOp::involvesName(const std::string_view sv) const {
    return sv == stringify() or lhs->involvesName(sv) or rhs->involvesName(sv);
}

ExprPtr BinOp::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<BinOp>(*this);
    copy->lhs = fill(lhs, fillings);
    copy->rhs = fill(rhs, fillings);
    return copy;
}

Node BinOp::variant() { return this; }



PostOp::PostOp(std::string o, ExprPtr e, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
op{std::move(o)},
expr{std::move(e)}
{ }

std::string PostOp::stringify(const size_t indent) const {
    return '(' + expr->stringify(indent) + ' ' + op + ')';
}

bool PostOp::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const PostOp*>(code);
    return that and op == that->op and expr->matches(that->expr.get(), captures);
}

bool PostOp::involvesName(const std::string_view sv) const {
    return sv == stringify() or expr->involvesName(sv);
}

ExprPtr PostOp::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<PostOp>(*this);
    copy->expr = fill(expr, fillings);
    return copy;
}

Node PostOp::variant() { return this; }

CircumOp::CircumOp(std::string o1, std::string o2, ExprPtr e, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
op1{std::move(o1)},
expr{std::move(e)},
op2{std::move(o2)}
{ }

std::string CircumOp::stringify(const size_t indent) const {
    return '(' + op1 + ' ' + expr->stringify(indent) + ' ' + op2 + ')';
}

bool CircumOp::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const CircumOp*>(code);
    return that and op1 == that->op1 and op2 == that->op2 and expr->matches(that->expr.get(), captures);
}

bool CircumOp::involvesName(const std::string_view sv) const {
    return sv == stringify() or expr->involvesName(sv);
}

ExprPtr CircumOp::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<CircumOp>(*this);
    copy->expr = fill(expr, fillings);
    return copy;
}

Node CircumOp::variant() { return this; }

OpCall::OpCall(
    std::string f, std::vector<std::string> ops, std::vector<ExprPtr> ex,
    std::vector<bool> pos,
    util::SourceSpan sp
) noexcept
:
Expr{std::move(sp)},
first{std::move(f)},
rest{std::move(ops)},
exprs{std::move(ex)},
op_pos{std::move(pos)}
{ }

std::string OpCall::stringify(const size_t indent) const {

    std::string s;
    for (ssize_t op = -1, i{}; const auto& field : op_pos) {
        if (field) {
            if (op == -1) s += first;
            else s += ' ' + rest[op];
            ++op;
        }
        else if (op == -1) s += exprs[i++]->stringify(indent) + ' ';
        else s += ' ' + exprs[i++]->stringify(indent);
    }

    return '(' + s + ')';
}

bool OpCall::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const OpCall*>(code);
    if (not that or first != that->first or rest != that->rest or op_pos != that->op_pos) return false;

    for (const auto& [mine, theirs] : std::views::zip(exprs, that->exprs))
        if (not mine->matches(theirs.get(), captures)) return false;

    return true;
}

bool OpCall::involvesName(const std::string_view sv) const {
    return sv == stringify() or std::ranges::any_of(exprs,
        [sv] (const auto& e) {
            return e->involvesName(sv);
        }
    );
}

ExprPtr OpCall::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<OpCall>(*this);
    for (auto& e : copy->exprs) e = fill(e, fillings);
    return copy;
}

Node OpCall::variant() { return this; }





Call::Call(ExprPtr function, std::vector<std::pair<std::string, ExprPtr>> named, std::vector<ExprPtr> pos, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
func{std::move(function)},
named_args{std::move(named)},
args{std::move(pos)}
{ }

std::string Call::stringify(const size_t indent) const {
    std::string s;
    s = func->stringify(indent) + '(';


    std::string_view comma = "";

    for (auto&& [name, arg] : named_args) {
        s += comma;
        s += name + '=' + arg->stringify(indent);
        comma = ", ";
    }

    for (const auto& arg : args) {
        s += comma;
        s += arg->stringify(indent);
        comma = ", ";
    }

    return s + ')';
}

bool Call::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Call*>(code);

    // not checking positional args because a \...pack hole may be present
    if (not that or named_args.size() != that->named_args.size()) return false;

    if (not func->matches(that->func.get(), captures)) return false;

    if (not sequenceMatches(args, that->args, captures)) return false;


    // for (const auto& [name, mine] : named_args) {
    //     const auto it = that->named_args.find(name);
    //     if (it == that->named_args.end() or not mine->matches(it->second.get(), captures)) return false;
    // }
    for (const auto& [mine, theirs] : std::views::zip(named_args, that->named_args)) {
        if (
            mine.first != theirs.first or
            not mine.second->matches(theirs.second.get(), captures)
        )
            return false;
    }


    return true;
}

bool Call::involvesName(const std::string_view sv) const {
    return sv == stringify() or func->involvesName(sv)
        or std::ranges::any_of(named_args,
            [sv] (const auto& e) {
                const auto& [_, expr] = e;
                return expr->involvesName(sv);
            }
        )
        or std::ranges::any_of(args,
            [sv] (const auto& e) {
                return e->involvesName(sv);
            }
        );
}

ExprPtr Call::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Call>(*this);
    copy->func = fill(func, fillings);
    copy->args = fillSequence(args, fillings);
    for (auto& e : copy->args) e = fill(e, fillings);
    for (auto& [_, e] : copy->named_args) e = fill(e, fillings);
    return copy;
}

Node Call::variant() { return this; }



bool Closure::paramMatches(const Param& p1, const Param& p2, Captures &captures) {
    const bool regular1 = std::holds_alternative<RegularParam>(p1);
    const bool regular2 = std::holds_alternative<RegularParam>(p2);

    if (regular1 != regular2) return false;

    if (not regular1) { // implied (and not regular2)
        const auto& pat1 = get<unpack::PatternPtr>(p1);
        const auto& pat2 = get<unpack::PatternPtr>(p2);

        return unpack::patternMatches(pat1.get(), pat2.get(), captures);
    }

    const auto& param1 = get<RegularParam>(p1);
    const auto& param2 = get<RegularParam>(p2);

    return param1.is_syntax == param2.is_syntax and param1.expr->matches(param2.expr.get(), captures);
}




Closure::Closure(
    std::vector<Param> ps,
    std::vector<Param> pos,
    std::vector<Param> kw,
    type::Func t,
    std::optional<size_t> v_index,
    std::vector<ExprPtr> defaults,
    std::vector<ExprPtr> pos_defaults,
    std::vector<ExprPtr> kw_defaults,
    ExprPtr b,
    util::SourceSpan sp
) noexcept :
Expr{std::move(sp)},
params{std::move(ps)},
pos_params{std::move(pos)},
kw_params{std::move(kw)},
type{std::move(t)},
variadic_index{std::move(v_index)},
defaults{std::move(defaults)},
pos_defaults{std::move(pos_defaults)},
kw_defaults{std::move(kw_defaults)},
body{std::move(b)}
{ }

void Closure::inSpace(const std::vector<interp::NameSpace*>& sps) {
    spaces = sps;
}

void Closure::capture(const value::Environment& e) {
    for (const auto& [key, value] : e) {
        envs.env.env[key] = value;
    }
}

void Closure::returnCapture(const value::Environment& e) {
    for (const auto& [key, value] : e) {
        envs.returned_env.env[key] = value;
    }
}

void Closure::passedCapture(const value::Environment& e) {
    for (const auto& [key, value] : e) {
        envs.passed_env.env[key] = value;
    }
}

void Closure::captureOps(const Operators& ops) {
    for (const auto& [key, value] : ops) {
        envs.env.nonpre_op_env[key] = value;
    }
}

void Closure::capturePrefixOps(const Operators& ops) {
    for (const auto& [key, value] : ops) {
        envs.env.prefix_op_env[key] = value;
    }
}

void Closure::captureThis(const This& obj) {
    selfs.push_back(obj);
}


std::string Closure::stringifyParam(
    const Param& param,
    const type::TypePtr& type,
    const ExprPtr& def,
    const size_t indent
) {

    std::string s;

    if (std::holds_alternative<RegularParam>(param)) {
        const auto& p = get<RegularParam>(param);
        s += p.is_syntax ? '`' + p.expr->stringify(indent + 4) + '`' : p.expr->stringify(indent + 4);
    }
    else s = unpack::stringifyPattern(get<unpack::PatternPtr>(param).get());


    if (not type::shouldReassign(type)) s += ": " + type->text();
    if (def) s += " = " + def->stringify();

    return s;
}



std::string Closure::stringify(const size_t indent) const {
    // 0: (a, b)
    // 1: (a; b), (a, b;), (; a, b)
    // 2: (a; b; c), (a; b;), (; a; b)
    const int walls = pos_params.empty() and kw_params.empty() ? 0 : params.empty() ? 1 : 2;


    std::string s = "(";

    size_t v_index {};
    for (
        std::string comma = "";
        const auto& [param, type, def] : std::views::zip(pos_params, type.pos_params, pos_defaults)
    ) {
        s += comma + (variadic_index == v_index++ ? "..." : "") + stringifyParam(param, type, def, indent);
        comma = ", ";
    }

    if (walls >= 1) s += "; ";

    for (
        std::string comma = "";
        const auto& [param, type, def] : std::views::zip(params, type.params, defaults)
    ) {
        s += comma + (variadic_index == v_index++ ? "..." : "") + stringifyParam(param, type, def, indent);
        comma = ", ";
    }

    if (walls >= 2) s += "; ";

    for (
        std::string comma = "";
        const auto& [param, type, def] : std::views::zip(kw_params, type.kw_params, kw_defaults)
    ) {
        s += comma + (variadic_index == v_index++ ? "..." : "") + stringifyParam(param, type, def, indent);
        comma = ", ";
    }


    if (s.ends_with(' ')) s.pop_back();

    s += ")" + (type::shouldReassign(type.ret) ? "" : ": " + type.ret->text()) + " => " + body->stringify(indent);

    return s;
}

bool Closure::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Closure*>(code);

    if (not that) return false;

    // do the fast checks first
    if (variadic_index != that->variadic_index) return false;

    if (pos_params.size() != that->pos_params.size()) return false;
    if (params    .size() != that->params    .size()) return false;
    if (kw_params .size() != that->kw_params .size()) return false;

    // sorta implied. Should I keep it? Same thign for type.params
    // if (pos_defaults.size() != that->pos_defaults.size()) return false;
    // if (defaults    .size() != that->defaults    .size()) return false;
    // if (kw_defaults .size() != that->kw_defaults .size()) return false;

    // if (hidden_params  .size() != that->hidden_params  .size()) return false;
    // if (hidden_types   .size() != that->hidden_types   .size()) return false;
    // if (hidden_defaults.size() != that->hidden_defaults.size()) return false;



    // then go in order so that captures happen in order!
    for (
        const auto& [
            mine, his,
            my_def, his_def,
            my_param_type, his_param_type
        ]
        :
        std::views::zip(
            pos_params, that->pos_params,
            pos_defaults, that->pos_defaults,
            type.pos_params, that->type.pos_params
        )
    ) {
        // quick checks!
        if (not my_def != not his_def) return false;
        if (not my_param_type != not his_param_type) return false;

        if (not paramMatches(mine, his, captures)) return false;
        if (my_def /* and his_def */ and not my_def->matches(his_def.get(), captures)) return false;
        if (not typeMatches(my_param_type, his_param_type, captures)) return false;
    }


    for (
        const auto& [
            mine, his,
            my_def, his_def,
            my_param_type, his_param_type
        ]
        :
        std::views::zip(
            params, that->params,
            defaults, that->defaults,
            type.params, that->type.params
        )
    ) {
        // quick checks!
        if (not my_def != not his_def) return false;
        if (not my_param_type != not his_param_type) return false;

        if (not paramMatches(mine, his, captures))
            return false;

        if (my_def /* and his_def */ and not my_def->matches(his_def.get(), captures))
            return false;

        if (not typeMatches(my_param_type, his_param_type, captures))
            return false;
    }


    for (
        const auto& [
            mine, his,
            my_def, his_def,
            my_param_type, his_param_type
        ]
        :
        std::views::zip(
            kw_params, that->kw_params,
            kw_defaults, that->kw_defaults,
            type.kw_params, that->type.kw_params
        )
    ) {
        // quick checks!
        if (not my_def != not his_def) return false;
        if (not my_param_type != not his_param_type) return false;

        if (not paramMatches(mine, his, captures)) return false;
        if (my_def /* and his_def */ and not my_def->matches(his_def.get(), captures)) return false;
        if (not typeMatches(my_param_type, his_param_type, captures)) return false;
    }


    if (not typeMatches(type.ret, that->type.ret, captures)) return false;

    return body->matches(that->body.get(), captures);
}

ExprPtr Closure::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Closure>(*this);

    for (auto* zone : {&copy->pos_params, &copy->params, &copy->kw_params}) {
        for (auto& param : *zone) {
            if (std::holds_alternative<RegularParam>(param)) {
                auto& p = get<RegularParam>(param);
                const auto before = p.expr;
                p.expr = fill(p.expr, fillings);

                // a param that came from a hole is named by the code that filled it, so it takes that name's ID.
                // that way, the rest of that code (usually the body) finds the param
                if (p.expr != before and p.expr->var_ID != -1) p.ID = p.expr->var_ID;
            }
            else
                get<unpack::PatternPtr>(param) = unpack::splicePattern(get<unpack::PatternPtr>(param).get(), fillings);
        }
    }


    for (auto* types : {&copy->type.pos_params, &copy->type.params, &copy->type.kw_params}) {
        for (auto& t : *types) t = fillType(t, fillings);
    }
    copy->type.ret = fillType(copy->type.ret, fillings);

    for (auto* zone : {&copy->pos_defaults, &copy->defaults, &copy->kw_defaults})
        for (auto& def : *zone) def = fill(def, fillings);

    copy->body = fill(body, fillings);
    return copy;
}

bool Closure::involvesName(const std::string_view sv) const {
    if (sv == stringify()) return true;

    for (const auto& [param, type] : std::views::zip(params, type.params)) {

        if (std::holds_alternative<RegularParam>(param)) {
            if (get<RegularParam>(param).expr->stringify() == sv) return true;
        }
        // else {
        //     // ???
        // }


        if (type->text() == sv) return true;
    }

    return body->involvesName(sv);
}



Node Closure::variant() { return this; }

Block::Block(std::vector<ExprPtr> l, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
lines{std::move(l)}
{ }

std::string Block::stringify(const size_t indent) const {
    std::string s = "{\n";

    // std::ranges::for_each(lines, &Expr::stringify);
    for(std::string space(indent + 4, ' '); const auto& line : lines) {
        s += space + line->stringify(indent + 4) + ";\n";
    }

    return s + std::string(indent, ' ') + "}";
}

bool Block::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Block*>(code);
    return that and sequenceMatches(lines, that->lines, captures);
}

bool Block::involvesName(const std::string_view sv) const {
    return sv == stringify() or std::ranges::any_of(lines,
        [sv] (const auto& e) {
            return e->involvesName(sv);
        }
    );
}

ExprPtr Block::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Block>(*this);
    copy->lines = fillSequence(lines, fillings);
    return copy;
}

Node Block::variant() { return this; }

Cascade::Cascade(std::vector<ExprPtr> l, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
lines{std::move(l)}
{ }

std::string Cascade::stringify(const size_t indent) const {
    std::string s = dynamic_cast<expr::Assignment*>(lines.front().get())->rhs->stringify();

                                        // skip first and last elements
    for (const auto& cascader : lines | std::views::take(lines.size() - 1) | std::views::drop(1)) {
        if (auto acc = dynamic_cast<expr::Access*>(cascader.get())) {
            s += ".." + acc->member->stringify(indent + 4);
        }
        else if (auto call = dynamic_cast<expr::Call*>(cascader.get())) {
            auto copy = *call;
            if (auto acc = dynamic_cast<expr::Access*>(call->func.get())) {
                copy.func = std::make_shared<Name>(acc->member->stringify(indent + 4));
                s += ".." + copy.stringify(indent + 4);
            }
            else util::error();
        }
        else util::error();
    }

    return s;
}


bool Cascade::involvesName(const std::string_view sv) const {
    return sv == stringify();
}


bool Cascade::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Cascade*>(code);
    if (not that or lines.size() != that->lines.size()) return false;

    for (const auto& [mine, theirs] : std::views::zip(lines, that->lines))
        if (not mine->matches(theirs.get(), captures)) return false;

    return true;
}

ExprPtr Cascade::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<Cascade>(*this);
    for (auto& e : copy->lines) e = fill(e, fillings);
    return copy;
}

Node Cascade::variant() { return this; }




OpRef::OpRef(token::Token k, const Fix *o, ExprPtr c, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
kind{std::move(k)}, op{std::move(o)},
closure{std::move(c)}
{ }


std::string OpRef::stringify(const size_t) const {
    return token::stringify(kind) + ("::{" + op->OpName() + '}');
}

bool OpRef::involvesName(const std::string_view sv) const {
    return sv == stringify(); // not checking "infix" or the "op" name
}

bool OpRef::matches(Expr *code, Captures&) const {
    const auto* that = dynamic_cast<const OpRef*>(code);
    return that and kind == that->kind and op == that->op;
}

ExprPtr OpRef::fillWith(const Fillings& fillings) const {
    auto copy = std::make_shared<OpRef>(*this);
    copy->closure->fillWith(fillings);
    return copy;
    // return std::make_shared<OpRef>(kind, op);
}

Node OpRef::variant() { return this; }





Fix::Fix(std::string n, std::string up, std::string down, const int s, util::SourceSpan sp) noexcept
:
Expr{std::move(sp)},
name{std::move(n)},
high{std::move(up)},
low{std::move(down)},
shift{s}
{ }

bool Fix::matches(Expr *code, Captures& captures) const {
    const auto* that = dynamic_cast<const Fix*>(code);
    if (
        not that or
        type()   != that->type()   or
        OpName() != that->OpName() or
        high     != that->high     or
        low      != that->low      or
        shift    != that->shift    or
        funcs.size() != that->funcs.size()
    ) return false;

    for (const auto& [mine, theirs] : std::views::zip(funcs, that->funcs))
        if (not mine->matches(theirs.get(), captures)) return false;

    return true;
}

bool Fix::involvesName(const std::string_view sv) const {
    return sv == stringify() or std::ranges::any_of(funcs,
        [sv] (const auto& e) {
            return e->involvesName(sv);
        }
    );
}

ExprPtr Fix::fillWith(const Fillings& fillings) const {
    std::shared_ptr<Fix> copy = clone();
    for (auto& f : copy->funcs) f = fill(f, fillings);
    return copy;
}



std::string Prefix::stringify(const size_t indent) const {
    const auto [c, token] = [this] -> std::pair<char, std::string> {
        if (shift < 0) return {'-', high};
        if (shift > 0) return {'+', low};
        return {'\0', high}; // or low. it doesn't matter since high == low
    }();

    // const std::string shifts(size_t(std::abs(shift)), c);
    std::string shifts;
    if (shift) shifts.append(" ").push_back(c);


    return "prefix(" + token + shifts + ") " + name + " = " + funcs[0]->stringify(indent);
}

std::unique_ptr<Fix> Prefix::clone() const { return std::make_unique<Prefix>(*this); }

std::string Prefix::OpName() const { return name; }

token::TokenKind Prefix::type() const { return token::TokenKind::PREFIX; }

bool Prefix::isPrefix() const { return true; }

Node Prefix::variant() { return this; }



std::string Infix::stringify(const size_t indent) const {
    const auto [c, token] = [this] -> std::pair<char, std::string> {
        if (shift < 0) return {'-', high};
        if (shift > 0) return {'+', low};
        return {'\0', high}; // it doesn't matter. high == low
    }();

    // const std::string shifts(size_t(std::abs(shift)), c);
    std::string shifts;
    if (shift) shifts.append(" ").push_back(c);


    return "infix(" + token + shifts + ") " + name + " = " + funcs[0]->stringify(indent);
}

std::unique_ptr<Fix> Infix::clone() const { return std::make_unique<Infix>(*this); }

std::string Infix::OpName() const { return name; }

token::TokenKind Infix::type() const { return token::TokenKind::INFIX; }

bool Infix::isPrefix() const { return false; }

Node Infix::variant() { return this; }

std::string Suffix::stringify(const size_t indent) const {
    const auto [c, token] = [this] -> std::pair<char, std::string> {
        if (shift < 0) return {'-', high};
        if (shift > 0) return {'+', low};
        return {'\0', high}; // it doesn't matter. high == low
    }();

    // const std::string shifts(size_t(std::abs(shift)), c);
    std::string shifts;
    if (shift) shifts.append(" ").push_back(c);


    return "suffix(" + token + shifts + ") " + name + " = " + funcs[0]->stringify(indent);
}

std::unique_ptr<Fix> Suffix::clone() const { return std::make_unique<Suffix>(*this); }

std::string Suffix::OpName() const { return name; }

token::TokenKind Suffix::type() const { return token::TokenKind::SUFFIX; }

bool Suffix::isPrefix() const { return false; }

Node Suffix::variant() { return this; }

Exfix::Exfix(std::string n1, std::string n2, std::string up, std::string down, const int s, util::SourceSpan sp) noexcept
:
Fix{std::move(n1), std::move(up), std::move(down), s, std::move(sp)},
name2{std::move(n2)}
{ }

std::string Exfix::stringify(const size_t indent) const {
    const auto [c, token] = [this] -> std::pair<char, std::string> {
        if (shift < 0) return {'-', high};
        if (shift > 0) return {'+', low};
        return {'\0', high}; // it doesn't matter. high == low
    }();

    // const std::string shifts(size_t(std::abs(shift)), c);
    std::string shifts;
    if (shift) shifts.append(" ").push_back(c);


    return "exfix(" + token + shifts + ") " + name + ':' + name2 + " = " + funcs[0]->stringify(indent);
}

std::unique_ptr<Fix> Exfix::clone() const { return std::make_unique<Exfix>(*this); }

std::string Exfix::OpName() const { return name + ':' + name2; }

token::TokenKind Exfix::type() const { return token::TokenKind::EXFIX; }

bool Exfix::isPrefix() const { return true; }

Node Exfix::variant() { return this; }

Operator::Operator(
    std::string first, std::vector<std::string> rst, std::vector<bool> pos,
    std::string up, std::string down,
    const int s,
    util::SourceSpan sp
)
: Fix{
    std::move(first),
    std::move(up), std::move(down),
    s,
    std::move(sp)
},
rest{std::move(rst)}, op_pos{std::move(pos)}
// begin_expr{begin}, end_expr{end}
{
    if (size_t(std::ranges::count(op_pos, true)) != rest.size() + 1)// + 1 for first
        util::error();
}

std::string Operator::stringify(const size_t indent) const {
    const auto [c, token] = [this] -> std::pair<char, std::string> {
        if (shift < 0) return {'-', high};
        if (shift > 0) return {'+', low};
        return {'\0', high}; // it doesn't matter. high == low
    }();

    // const std::string shifts(size_t(std::abs(shift)), c);
    std::string shifts;
    if (shift) shifts.append(" ").push_back(c);


    return "mixfix (" + token + shifts + ") " + OpName() + " = " + funcs[0]->stringify(indent);
}

std::string Operator::OpName() const {
    std::string op_name;
    for (ssize_t i = -1; const auto& field : op_pos) {
        if (field) {
            op_name += i == -1 ? name : rest[i];
            ++i;
        }
        else op_name += ':';
    }
    return op_name;
}

std::unique_ptr<Fix> Operator::clone() const { return std::make_unique<Operator>(*this); }

token::TokenKind Operator::type() const { return token::TokenKind::MIXFIX; }

bool Operator::isPrefix() const { return op_pos[0]; }

Node Operator::variant() { return this; }


} // namespace pie::expr

