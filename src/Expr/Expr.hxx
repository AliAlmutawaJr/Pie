#pragma once

#include <cctype>
#include <concepts>
#include <string>
#include <string_view>
#include <filesystem>
#include <type_traits>
#include <vector>
#include <utility>
#include <tuple>
#include <variant>
#include <optional>
#include <memory>

#include <cctype>


#include "../Lex/Token.hxx"
#include "../Declarations.hxx"
#include "../Type/Type.hxx"



namespace pie:: expr {

struct StringID {
    std::string name;
    ssize_t ID = -1;
};



bool optionalMatches(const ExprPtr& mine, const ExprPtr& theirs, Captures& captures);


bool sameType(const type::TypePtr& mine, const type::TypePtr& theirs);



ExprPtr fill(const ExprPtr& e, const Fillings& fillings);

// types can hold code too (`{$T}`, `($A) -> $B`), so their holes get filled like any other
type::TypePtr fillType(const type::TypePtr& t, const Fillings& fillings);
bool sequenceMatches(const std::vector<ExprPtr>& mine, const std::vector<ExprPtr>& theirs, Captures& captures);
bool typeMatches    (const type::TypePtr       & mine, const type::TypePtr       & theirs, Captures& captures);
std::vector<ExprPtr> fillSequence(const std::vector<ExprPtr>& es, const Fillings& fillings);


struct Num : Expr {
    std::string num;

    explicit Num(std::string n, util::SourceSpan sp) noexcept;

    std::string stringify(const size_t = 0) const override;



    bool matches(Expr* code, Captures&) const override;

    bool involvesName(const std::string_view sv) const override;

    Node variant() override;
};


struct Bool : Expr {
    bool boolean;

    explicit Bool(const bool b, util::SourceSpan sp) noexcept;

    std::string stringify(const size_t = 0) const override;

    bool matches(Expr* code, Captures&) const override;

    bool involvesName(const std::string_view sv) const override;

    Node variant() override;
};


struct String : Expr {
    std::string str;

    explicit String(std::string s, util::SourceSpan sp) noexcept;

    std::string stringify(const size_t = 0) const override;

    bool matches(Expr* code, Captures&) const override;

    bool involvesName(const std::string_view sv) const override;

    Node variant() override;
};


struct FString : Expr {
    std::string str;
    std::vector<std::pair<size_t, ExprPtr>> exprs;

    FString(std::string s, std::vector<std::pair<size_t, ExprPtr>> es, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};


struct Name : Expr {
    std::string name;

    explicit Name(std::string n, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t = 0) const override;

    bool matches(Expr* code, Captures&) const override;

    bool involvesName(const std::string_view sv) const override;

    Node variant() override;
};


// struct Pack : Expr {
//     std::vector<ExprPtr> values;

//     explicit Pack(std::vector<ExprPtr> vs) : values{std::move(vs)} {}


//     std::string stringify(const size_t indent = 0) const override {
//         std::string s;
//         std::string comma;

//         for (auto&& v : values) {
//             s += comma + v->stringify(indent);
//             comma = ", ";
//         }

//         return s;
//     }

//     Node variant() override { return this; }
// };


struct List : Expr {
    std::vector<ExprPtr> elements;

    explicit List(std::vector<ExprPtr> elts = {}, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};


struct Map : Expr {
    std::vector<std::pair<ExprPtr, ExprPtr>> items;

    explicit Map(std::vector<std::pair<ExprPtr, ExprPtr>> elts = {}, util::SourceSpan sp = {}) noexcept;
    // explicit Map(std::unordered_map<ExprPtr, ExprPtr> elts = {}) noexcept : elements{std::move(elts)} {}

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};



struct Tuple : Expr {
    std::vector<ExprPtr> elts;

    explicit Tuple(std::vector<ExprPtr> elts = {}, util::SourceSpan sp = {}) noexcept;
    // explicit Map(std::unordered_map<ExprPtr, ExprPtr> elts = {}) noexcept : elements{std::move(elts)} {}

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};


struct Expansion : Expr {
    ExprPtr pack;

    explicit Expansion(ExprPtr p, util::SourceSpan sp = {}) noexcept;


    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};


struct UnaryFold : Expr {
    ExprPtr pack;
    std::string op;
    bool left_to_right;

    UnaryFold(ExprPtr p, std::string o, const bool l2r, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};


struct SeparatedUnaryFold : Expr {
    ExprPtr lhs;
    ExprPtr rhs;
    std::string op1;
    std::string op2;

    SeparatedUnaryFold(ExprPtr l, ExprPtr r, std::string o1, std::string o2, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};


struct BinaryFold : Expr {
    ExprPtr pack;
    ExprPtr init;
    std::string op;
    bool left_to_right;

    ExprPtr sep;


    explicit BinaryFold(ExprPtr p, ExprPtr i, std::string o, const bool l2r, ExprPtr s = nullptr, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};


struct Assignment : Expr {
    ExprPtr lhs;
    type::TypePtr type;
    ExprPtr rhs;

    bool is_syntax;
    bool declares = false;


    Assignment(ExprPtr l, type::TypePtr t, ExprPtr r, const bool s = false, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};


struct InferredAssignment : Expr {
    StringID name; // only proper names are allowed to have a type, hence not using ExprPtr
    ExprPtr rhs;


    InferredAssignment(std::string n, ExprPtr r, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};



struct Hole : Expr {
    ExprPtr expr;
    bool pack;

    explicit Hole(ExprPtr e, const bool p = false, util::SourceSpan sp = {}) noexcept;


    std::string stringify([[maybe_unused]] const size_t indent = 0) const override;

    bool involvesName(const std::string_view sv) const override;

    bool matches(Expr* code, Captures& captures) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};



// these need to be defined here since they need the full definition of expr::Hole
bool sequenceMatches(const std::vector<ExprPtr>& mine, const std::vector<ExprPtr>& theirs, Captures& captures);



std::vector<ExprPtr> fillSequence(const std::vector<ExprPtr>& es, const Fillings& fillings);



struct Syntax : Expr {
    ExprPtr expr;
    std::vector<std::shared_ptr<Hole>> holes;

    struct {
        value::Env env{};
        value::Env returned_env{};
        value::Env passed_env{};
    } envs;

    Syntax(ExprPtr e, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};



namespace unpack {

struct Pattern {
    type::TypePtr type;
    ExprPtr value;

    Pattern() noexcept = default;
    Pattern(type::TypePtr type, ExprPtr value) noexcept;

    virtual ~Pattern() = default;
};
using PatternPtr = std::shared_ptr<Pattern>;
using Patterns = std::vector<PatternPtr>;

struct Expr : Pattern {
    bool dotted;
    ExprPtr expr;
    // Expr(ExprPtr e, type::TypePtr type = nullptr, ExprPtr value = nullptr) noexcept;
    Expr(const bool d, ExprPtr e, type::TypePtr type = nullptr, ExprPtr value = nullptr) noexcept;
};

struct List : Pattern {
    Patterns patterns;
    List(Patterns p, type::TypePtr type = nullptr, ExprPtr value = nullptr) noexcept;

    template <typename... Ts>
    requires (std::same_as<std::remove_cvref_t<Ts>, PatternPtr> and ...)
    static std::shared_ptr<List> with(Ts&&... members) {
        Patterns patterns;
        (..., patterns.push_back(std::forward<Ts>(members)));
        return std::make_unique<List>(std::move(patterns));
    }
};

// struct Map : Pattern {
//     std::vector<std::pair<PatternPtr, PatternPtr>> patterns;
//     Map(std::vector<std::pair<PatternPtr, PatternPtr>> p, type::TypePtr type = nullptr, ExprPtr value = nullptr) noexcept
//     : Pattern{std::move(type), std::move(value)}, patterns{std::move(p)} { }


//     template <typename... Ts>
//     requires (std::same_as<std::remove_cvref_t<Ts>, std::pair<PatternPtr, PatternPtr>> and ...)
//     static std::shared_ptr<Map> with(Ts&&... members) {
//         std::vector<std::pair<PatternPtr, PatternPtr>> patterns;
//         (..., patterns.push_back(std::forward<Ts>(members)));
//         return std::make_unique<Map>(std::move(patterns));
//     }
// };

struct Pack : Pattern {
    // ExprPtr expr;
    // Pack() = default;
    // Pack(ExprPtr e, type::TypePtr type = nullptr, ExprPtr value = nullptr) noexcept
    // : Pattern{std::move(type), std::move(value)}, expr{std::move(e)} { }

    PatternPtr pattern;
    Pack(PatternPtr pat = nullptr) noexcept;
};



struct Syntax : Pattern {
    ExprPtr expr;
    std::vector<std::shared_ptr<Hole>> holes;

    Syntax(ExprPtr e, std::vector<std::shared_ptr<Hole>> hs) noexcept;
};


std::string stringifyPattern(const unpack::Pattern *pattern, const size_t indent = 0);




bool patternMatches(const Pattern *mine, const Pattern *theirs, Captures& captures);


PatternPtr splicePattern(const Pattern *pattern, const Fillings& fillings);


bool patternInvolves(const unpack::Pattern *pattern, const std::string_view sv);


inline void forEach(const Pattern *pattern, const auto& fn) {
    fn(pattern);

    if (auto list = dynamic_cast<const unpack::List*>(pattern))
        for (const auto& sub : list->patterns) forEach(sub.get(), fn);
}

inline void forEachName(const Pattern *pattern, const auto& fn) {
    if (auto e = dynamic_cast<const unpack::Expr*>(pattern)) {
        if (e->expr) fn(e->expr);
        return;
    }

    if (auto p = dynamic_cast<const unpack::Pack*>(pattern)) {
        if (p->pattern) forEachName(p->pattern.get(), fn);
        return;
    }

    if (auto l = dynamic_cast<const unpack::List*>(pattern))
        for (const auto& sub : l->patterns) forEachName(sub.get(), fn);
}

} // namespace unpack



struct Unpackment : Expr {
    // guranteed to have at leats one element
    unpack::PatternPtr pattern;
    type::TypePtr type;
    ExprPtr rhs;

    Unpackment(unpack::PatternPtr p, type::TypePtr type, ExprPtr r, util::SourceSpan sp = {}) noexcept;


    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};



// Unpack Assignment
struct InferredUnpackment : Expr {
    // guranteed to have at leats one element
    unpack::PatternPtr pattern;
    ExprPtr rhs;

    InferredUnpackment(unpack::PatternPtr p, ExprPtr r, util::SourceSpan sp = {}) noexcept;


    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};



struct Class : Expr {
    std::vector<std::tuple<Name, type::TypePtr, ExprPtr>> fields;

    explicit Class(std::vector<std::tuple<Name, type::TypePtr, ExprPtr>> f, util::SourceSpan sp = {}) noexcept;


    std::string stringify(const size_t indent = 0) const override;

    bool involvesName(const std::string_view sv) const override;


    bool matches(Expr* code, Captures& captures) const override;


    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};


struct Union : Expr {
    std::vector<type::TypePtr> types;

    Union(std::vector<type::TypePtr> ts, util::SourceSpan sp = {}) noexcept;


    std::string stringify(const size_t indent = 0) const override;

    bool involvesName(const std::string_view name) const override;


    bool matches(Expr* code, [[maybe_unused]] Captures& captures) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};


struct Enum : Expr {
    struct Variant {
        struct Memebr { std::string name; type::TypePtr type; };
        std::string name;
        std::vector<Memebr> members;
        ssize_t ID = -1;
    };


    std::vector<Variant> variants;
    std::vector<std::tuple<Name, type::TypePtr, ExprPtr>> fields;


    Enum(std::vector<Variant> varis, std::vector<std::tuple<Name, type::TypePtr, ExprPtr>> fs = {}, util::SourceSpan sp = {}) noexcept;


    std::string stringify(const size_t indent = 0) const override;


    bool involvesName(const std::string_view sv) const override;


    bool matches(Expr* code, Captures& captures) const override;


    ExprPtr fillWith(const Fillings& fillings) const override;


    Node variant() override;
};


struct Match : Expr {
    struct Case {
        unpack::PatternPtr pattern;
        ExprPtr guard;
        ExprPtr body;
    };

    ExprPtr expr;
    std::vector<Case> cases;

    Match(ExprPtr e, std::vector<Case> cs, util::SourceSpan sp = {}) noexcept;


    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;


    // todo: fix this by checking every expression. Even inside Single
    bool involvesName(const std::string_view sv) const override;

    Node variant() override;
};


struct Type : Expr {
    type::TypePtr type;

    explicit Type(type::TypePtr t, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool involvesName(const std::string_view) const override;

    bool matches(Expr* code, Captures& captures) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};




bool typeSequenceMatches(const std::vector<type::TypePtr>& mine, const std::vector<type::TypePtr>& theirs, Captures& captures);


type::TypePtr fillType(const type::TypePtr& t, const Fillings& fillings);


// a type pattern can hold holes (`: $t`), so it's matched like code before falling back to comparing text
// types can also hold holes too (`: $t`, `{$t}`, `($a) -> $b`), so they're matched like code
bool typeMatches(const type::TypePtr& mine, const type::TypePtr& theirs, Captures& captures);


struct Loop : Expr {
    ExprPtr kind;

    // changes of `var` over the years...lol
    // ExprPtr var;
    // StringID var;
    unpack::PatternPtr var;

    ExprPtr body;
    ExprPtr els;

    Loop(ExprPtr b, unpack::PatternPtr v = nullptr, ExprPtr k = nullptr, ExprPtr e = nullptr, util::SourceSpan sp = {}) noexcept;


    std::string stringify(const size_t indent = 0) const override;


    bool matches(Expr* code, Captures& captures) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;


    bool involvesName(const std::string_view sv) const override;

    Node variant() override;
};


struct Break : Expr {
    ExprPtr expr;

    explicit Break(ExprPtr e = nullptr, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};


struct Continue : Expr {
    ExprPtr expr;

    explicit Continue(ExprPtr e = nullptr, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};


struct ListComp : Expr {
    unpack::PatternPtr var;
    ExprPtr kind;
    ExprPtr guard;
    ExprPtr body;

    ListComp(ExprPtr b, unpack::PatternPtr v = nullptr, ExprPtr k = nullptr, ExprPtr g = nullptr, util::SourceSpan sp = {}) noexcept;


    std::string stringify(const size_t indent = 0) const override;


    bool matches(Expr* code, Captures& captures) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;



    bool involvesName(const std::string_view sv) const override;

    Node variant() override;
};

struct MapComp : Expr {
    unpack::PatternPtr var;
    ExprPtr kind;
    ExprPtr guard;
    ExprPtr body1;
    ExprPtr body2;

    MapComp(ExprPtr b1, ExprPtr b2, unpack::PatternPtr v = nullptr, ExprPtr k = nullptr, ExprPtr g = nullptr, util::SourceSpan sp = {}) noexcept;


    std::string stringify(const size_t indent = 0) const override;


    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};


struct Access : Expr {
    ExprPtr var;
    ExprPtr member;

    Access(ExprPtr v, ExprPtr m, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};




struct Namespace : Expr {
    std::string name;
    std::vector<ExprPtr> space;


    explicit Namespace(std::string n, std::vector<ExprPtr> exprs, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};


struct Use : Expr {
    bool global;
    // last name is not a space
    std::vector<std::string> spaces;
    ExprPtr expr;

    Use(bool g, std::vector<std::string>, ExprPtr, util::SourceSpan sp = {}) noexcept;


    std::string stringify(const size_t = 0) const override;

    bool matches(Expr* code, Captures&) const override;

    bool involvesName(const std::string_view sv) const override;

    Node variant() override;
};


struct UseSpace : Expr {
    bool global;
    std::vector<std::string> spaces;
    ssize_t last_item_id;
    bool pull_ops;


    UseSpace(const bool g, std::vector<std::string> ns, const bool ops, util::SourceSpan sp = {}) noexcept;


    std::string stringify(const size_t = 0) const override;

    bool matches(Expr* code, Captures&) const override;

    bool involvesName(const std::string_view sv) const override;

    Node variant() override;
};


struct UseFix : Expr {
    bool global;
    std::vector<std::string> spaces;
    token::TokenKind filter;
    std::string op_name;


    UseFix(bool g, std::vector<std::string> ns, const token::TokenKind f = token::TokenKind::NONE, std::string op = "", util::SourceSpan sp = {}) noexcept;


    std::string stringify(const size_t = 0) const override;


    bool matches(Expr* code, Captures&) const override;


    bool involvesName(const std::string_view sv) const override;

    Node variant() override;
};


struct Import : Expr {
    std::filesystem::path path;

    explicit Import(std::filesystem::path p, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t = 0) const override;

    bool matches(Expr* code, Captures&) const override;

    bool involvesName(const std::string_view) const override;

    Node variant() override;
};


struct SpaceAccess : Expr {
    bool global;
    std::vector<std::string> spaces;
    ExprPtr expr;


    SpaceAccess(bool global, std::vector<std::string>, ExprPtr, util::SourceSpan = {}) noexcept;

    std::string stringify(const size_t = 0) const override;

    bool matches(Expr* code, Captures&) const override;

    bool involvesName(const std::string_view) const override;

    Node variant() override;
};


struct Grouping : Expr {
    ExprPtr expr;
    Grouping(ExprPtr e, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};



struct UnaryOp : Expr {
    std::string op;
    ExprPtr expr;


    UnaryOp(std::string o, ExprPtr e, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};



struct BinOp : Expr {
    ExprPtr lhs;
    std::string op;
    ExprPtr rhs;


    BinOp(ExprPtr e1, std::string o, ExprPtr e2, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};


struct PostOp : Expr {
    std::string op;
    ExprPtr expr;


    PostOp(std::string o, ExprPtr e, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};



struct CircumOp : Expr {
    std::string op1;
    ExprPtr expr;
    std::string op2;

    CircumOp(std::string o1, std::string o2, ExprPtr e, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};



struct OpCall : Expr {
    std::string first;
    std::vector<std::string> rest;
    std::vector<ExprPtr> exprs;
    std::vector<bool> op_pos;

    OpCall(
        std::string f,
        std::vector<std::string> ops,
        std::vector<ExprPtr> ex,
        std::vector<bool> pos,
        util::SourceSpan sp = {}
    ) noexcept;


    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};



struct Call : Expr {
    ExprPtr func;

    // std::unordered_map<std::string, ExprPtr> named_args;
    std::vector<std::pair<std::string, ExprPtr>> named_args;
    std::vector<ExprPtr> args;


    Call(ExprPtr function, std::vector<std::pair<std::string, ExprPtr>> named = {}, std::vector<ExprPtr> pos = {}, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};



struct Closure : Expr {
    struct RegularParam {
        // std::string name;
        ExprPtr expr;
        bool is_syntax = false;
        ssize_t ID = -1;
    };

    using Param = std::variant<RegularParam, unpack::PatternPtr>;

    static bool paramMatches(const Param& p1, const Param& p2, Captures &captures);


    std::vector<Param> params;
    std::vector<Param> pos_params;
    std::vector<Param> kw_params;
    type::Func type;
    std::optional<size_t> variadic_index;

    // invariant: these are the same length as the vecs above, respectively!
    std::vector<ExprPtr> defaults;
    std::vector<ExprPtr> pos_defaults;
    std::vector<ExprPtr> kw_defaults;


    std::vector<Param>         hidden_params;
    std::vector<type::TypePtr> hidden_types;
    std::vector<ExprPtr>       hidden_defaults;


    ExprPtr body;

    // vm::Chunk compiled_body;


    struct {
        value::Env env{};
        value::Env returned_env{};
        value::Env passed_env{};
    } envs;

    // whether it's a member function or not
    using This = std::variant<value::Object, value::EnumObject>;
    std::vector<This> selfs{};

    std::vector<interp::NameSpace*> spaces;


    Closure(
        std::vector<Param> ps,
        std::vector<Param> pos,
        std::vector<Param> kw,
        type::Func t,
        std::optional<size_t> v_index,
        std::vector<ExprPtr> defaults,
        std::vector<ExprPtr> pos_defaults,
        std::vector<ExprPtr> kw_defaults,
        ExprPtr b,
        util::SourceSpan sp = {}
    ) noexcept;


    Closure(const Closure&) = default;
    Closure(Closure&&) = default;
    Closure& operator=(const Closure&) = default;
    Closure& operator=(Closure&&) = default;
    ~Closure() = default;


    void inSpace(const std::vector<interp::NameSpace*>& sps);

    // const as in doesn't change params or body.
    void capture(const value::Environment& e);
    void returnCapture(const value::Environment& e);
    void passedCapture(const value::Environment& e);

    void captureOps(const Operators& ops);

    void capturePrefixOps(const Operators& ops);


    // void captureThis(const value::Object& obj) { self = obj; }
    // void captureThis(const value::EnumObject& obj) { self = obj }
    void captureThis(const This& obj);


    static std::string stringifyParam(
        const Param& param,
        const type::TypePtr& type,
        const ExprPtr& def,
        const size_t = 0
    );

    std::string stringify(const size_t indent = 0) const override;


    bool matches(Expr* code, Captures& captures) const override;


    ExprPtr fillWith(const Fillings& fillings) const override;


    bool involvesName(const std::string_view sv) const override;

    Node variant() override;
};



struct Block : Expr {
    std::vector<ExprPtr> lines;

    explicit Block(std::vector<ExprPtr> l, util::SourceSpan sp = {}) noexcept;


    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};




struct Cascade : Expr {
    std::vector<ExprPtr> lines;

    explicit Cascade(std::vector<ExprPtr> l, util::SourceSpan sp = {}) noexcept;


    std::string stringify(const size_t indent = 0) const override;

    bool matches(Expr* code, Captures& captures) const override;

    bool involvesName(const std::string_view sv) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};




// defintions of operators. Usage is BinOp or UnaryOp
struct Fix : Expr {
    std::string name;

    // precedence level:
    std::string high; 
    std::string low; 

    int shift; // needed for printing

    std::vector<ExprPtr> funcs;
    // ExprPtr func;


    Fix(std::string n, std::string up, std::string down, const int s, util::SourceSpan sp = {}) noexcept;

    bool involvesName(const std::string_view sv) const override;

    bool matches(Expr* code, Captures& captures) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    virtual std::unique_ptr<Fix> clone() const = 0;
    virtual std::string OpName() const = 0;
    virtual token::TokenKind type() const = 0;
    virtual bool isPrefix() const = 0;
};


struct OpRef : Expr {
    token::Token kind;
    const Fix *op;
    ExprPtr closure; // should always be a Closure


    OpRef(const token::Token, const Fix *op, ExprPtr c, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t = 0) const override;

    bool involvesName(const std::string_view sv) const override;

    bool matches(Expr* code, Captures& captures) const override;

    ExprPtr fillWith(const Fillings& fillings) const override;

    Node variant() override;
};



struct Prefix : Fix {
    // Prefix(Token t, const int s, ExprPtr c)
    // : Fix{std::move(t), s, std::move(c)} {}
    using Fix::Fix;

    std::string stringify(const size_t indent = 0) const override;
    std::unique_ptr<Fix> clone() const override;
    std::string OpName() const override;
    token::TokenKind type() const override;
    bool isPrefix() const override;

    Node variant() override;
};

struct Infix : Fix {
    using Fix::Fix;

    std::string stringify(const size_t indent = 0) const override;

    std::unique_ptr<Fix> clone() const override;
    std::string OpName() const override;
    token::TokenKind type() const override;
    bool isPrefix() const override;

    Node variant() override;
};

struct Suffix : Fix {
    using Fix::Fix;

    std::string stringify(const size_t indent = 0) const override;

    std::unique_ptr<Fix> clone() const override;
    std::string OpName() const override;
    token::TokenKind type() const override;
    bool isPrefix() const override;

    Node variant() override;
};

struct Exfix : Fix {
    std::string name2;


    Exfix(std::string n1, std::string n2, std::string up, std::string down, const int s, util::SourceSpan sp = {}) noexcept;

    std::string stringify(const size_t indent = 0) const override;

    std::unique_ptr<Fix> clone() const override;
    std::string OpName() const override;
    token::TokenKind type() const override;
    bool isPrefix() const override;

    Node variant() override;
};



struct Operator : Fix {
    std::vector<std::string> rest;
    std::vector<bool> op_pos;

    Operator(
        std::string first, std::vector<std::string> rst, std::vector<bool> pos,
        std::string up, std::string down,
        const int s,
        util::SourceSpan sp = {}
    );


    std::string stringify(const size_t indent = 0) const override;


    std::string OpName() const override;
    std::unique_ptr<Fix> clone() const override;
    token::TokenKind type() const override;
    bool isPrefix() const override;

    Node variant() override;
};

template <typename T>
T* is(Expr* e) { return dynamic_cast<T*>(e); }


// inline Expr* toExpr(const Node& node) {
//     return std::visit([] (auto* n) -> Expr* { return n; }, node);
// }


} // namespace pie::expr

