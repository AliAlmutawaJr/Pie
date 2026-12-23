#pragma once

#include <algorithm>
#include <concepts>
#include <string>
#include <vector>
#include <memory>

#include "../Declarations.hxx"



namespace pie::type {

using TypePtr = std::shared_ptr<struct Type>;

struct Type {

    ssize_t ID = -1;
    virtual std::string text(const size_t = 0) const = 0;

    virtual bool involvesT(const Type&) const = 0;
    virtual bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr&) const = 0;

    virtual bool operator==(const Type& other) const { return text() == other.text(); }
    virtual bool operator> (const Type&) const = 0;
    virtual bool operator>=(const Type&) const = 0;

    virtual TypePtr clone() const = 0;

    virtual ~Type() = default;
};



struct Expr final : Type {
    expr::ExprPtr t;

    explicit Expr(expr::ExprPtr s) noexcept : t{std::move(s)} {}

    std::string text(const size_t indent = 0) const override;
    bool involvesT(const Type& T) const override;
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override { return *this >= *other; }

    bool operator>(const Type& other) const override;
    bool operator>=(const Type& other) const override;


    TypePtr clone() const override { return std::make_shared<Expr>(*this); }
};


struct Builtin final : Type {
    std::string t;

    explicit Builtin(std::string s) noexcept : t{std::move(s)} { }

    std::string text(const size_t = 0) const override { return t; };
    bool involvesT(const Type& T) const override { return T == *this; }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override { return *this >= *other; }

    bool operator> (const Type& other) const override;
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<Builtin>(*this); }
};


struct BuiltinFunc final : Type {

    explicit BuiltinFunc() noexcept { }

    std::string text(const size_t = 0) const override { return "BuiltinFunction"; }
    bool involvesT(const Type& T) const override { return T == *this; }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override { return *this >= *other; }

    bool operator> (const Type& other) const override;
    bool operator>=(const Type&) const override;

    TypePtr clone() const override { return std::make_shared<BuiltinFunc>(*this); }
};


struct Pointer final : Type {

    explicit Pointer() noexcept { }

    std::string text(const size_t = 0) const override { return "Address"; }
    bool involvesT(const Type& T) const override { return T == *this; }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override { return *this >= *other; }

    bool operator> (const Type& other) const override;
    bool operator>=(const Type&) const override;

    TypePtr clone() const override { return std::make_shared<Pointer>(*this); }
};


struct ValueType final : Type {
    std::shared_ptr<pie::value::Value> val;

    explicit ValueType(std::shared_ptr<pie::value::Value> v) noexcept : val{std::move(v)} {}

    std::string text(const size_t indent = 0) const override;
    bool involvesT(const Type& T) const override { return T == *this; }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr&) const override;

    // no value is greater than another type
    bool operator>(const Type&) const override { return false; }

    // since no value is greater than another, >= checks for equality only
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<ValueType>(*this); }
};


struct Concept final : Type {
    value::ValuePtr func; // should this be std::shared_ptr<expr::Closure>?? or 

    explicit Concept(value::ValuePtr v) noexcept : func{std::move(v)} {}

    std::string text(const size_t indent = 0) const override;
    bool involvesT(const Type& T) const override { return T == *this; }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr&) const override;


    // No concept is greater than another type...
    // or at least, that can't really be checked here
    bool operator>(const Type&) const override { return false; }
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<Concept>(*this); }
};


struct Class final : Type {
    std::shared_ptr<value::ClassValue> cls;

    explicit Class(std::shared_ptr<pie::value::ClassValue> c) noexcept : cls{std::move(c)} {}

    std::string text(const size_t indent = 0) const override;
    bool involvesT(const Type& T) const override { return T == *this; }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override {
        return *this >= *other; // not checking value...for now at least to see how things go
    }

    bool operator>(const Type& other) const override;
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<Class>(*this); }
};


struct Union final : Type {
    std::vector<TypePtr> types;

    explicit Union(std::vector<TypePtr> ts) noexcept : types{std::move(ts)} {}


    std::optional<TypePtr> whichType(interp::Visitor *v, const value::Value& value, const TypePtr& type) const {
        // for (const auto& t : types) {
        //     if (t->typeCheck(v, value, type)) return t;
        // }
        // return {};

        std::vector<TypePtr> fits;
        for (const auto& t : types) if (t->typeCheck(v, value, type)) fits.push_back(t);

        if (fits.empty()) return {};

        // pick the most specfic
        for (const auto& t : fits)
            if (std::ranges::all_of(fits, [&t](const TypePtr& u) { return *u >= *t; })) return t;


        // pick the first one that fit
        return fits.front();
    }

    std::string text(const size_t indent = 0) const override;
    bool involvesT(const Type& T) const override;
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr&) const override;

    bool operator>(const Type& other) const override;
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<Union>(*this); }
};


// struct EnumValue final : Type {
//     std::string name;

//     explicit EnumValue(std::string n) : name{std::move(n)} { }

//     std::string text(const size_t = 0) const override { return name; }

//     bool involvesT(const Type& T) const override;
//     bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override;

//     bool operator>(const Type&) const override;
//     bool operator>=(const Type&) const override;

//     TypePtr clone() const override { return std::make_shared<EnumValue>(*this); }
// };



struct EnumVariant final : Type {
    std::string name;
    struct Member { std::string name; TypePtr type; };
    std::vector<Member> members;
    std::shared_ptr<value::Fields> fields;

    std::vector<TypePtr> siblings; // (and self)

    // captured environment
    value::Env env;
    // the namespace the class was declared in
    std::vector<interp::NameSpace*> spaces;

    EnumVariant(
        std::string n,
        std::vector<Member> ms,
        std::shared_ptr<value::Fields> flds,
        std::vector<TypePtr> sb,
        value::Env e,
        std::vector<interp::NameSpace*> sp
    ) noexcept :
    name{std::move(n)},
    members{std::move(ms)},
    fields{std::move(flds)},
    siblings{std::move(sb)},
    env{std::move(e)},
    spaces{std::move(sp)}
    { }

    std::string text(const size_t = 0) const override;
    bool involvesT(const Type& T) const override;
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override;

    bool operator>(const Type&) const override;
    bool operator>=(const Type&) const override;

    TypePtr clone() const override { return std::make_shared<EnumVariant>(*this); }
};



struct Enum final : Type {
    std::vector<EnumVariant> variants;
    std::shared_ptr<value::Fields> fields;

    Enum(
        std::vector<EnumVariant> varis,
        std::shared_ptr<value::Fields> flds
    ) noexcept :
    variants{std::move(varis)},
    fields{std::move(flds)}
    { }


    std::string text(const size_t indent = 0) const override;
    bool involvesT(const Type& T) const override;
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr&) const override;

    bool operator>(const Type& other) const override;
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<Enum>(*this); }
};


struct Tuple final : Type {
    std::vector<TypePtr> types;

    explicit Tuple(std::vector<TypePtr> ts) : types{std::move(ts)} {}

    std::string text(const size_t = 0) const override;
    bool involvesT(const Type& T) const override;
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override;

    bool operator>(const Type&) const override;
    bool operator>=(const Type&) const override;

    TypePtr clone() const override { return std::make_shared<Tuple>(*this); }
};



struct Func final : Type {
    std::vector<TypePtr> params;
    std::vector<TypePtr> pos_params;
    std::vector<TypePtr> kw_params;
    TypePtr ret;

    std::vector<std::string> kw_names; // in step with kw_params

    Func(
        std::vector<TypePtr> ps,
        std::vector<TypePtr> pos,
        std::vector<TypePtr> kw,
        TypePtr r,
        std::vector<std::string> kwargs = {}
    ) noexcept :
    params{std::move(ps)},
    pos_params{std::move(pos)},
    kw_params{std::move(kw)},
    ret{std::move(r)},
    kw_names{std::move(kwargs)}
    { }

    std::string text(const size_t = 0) const override;
    bool involvesT(const Type& T) const override;
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override;

    bool operator>(const Type& other) const override;
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<Func>(*this); }
};



struct Variadic final : Type {
    TypePtr type;

    explicit Variadic(TypePtr t) : type{std::move(t)} {}

    std::string text(const size_t = 0) const override;
    bool involvesT(const Type& T) const override { return type->involvesT(T); }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override { return *this >= *other; }

    bool operator>(const Type& other) const override;
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<Variadic>(*this); }
};


struct List final : Type {
    TypePtr type;

    explicit List(TypePtr t) : type{std::move(t)} {}

    std::string text(const size_t = 0) const override;
    bool involvesT(const Type& T) const override { return type->involvesT(T); }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override;


    bool operator>(const Type& other) const override;
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<List>(*this); }
};


struct Map final : Type {
    TypePtr key_type;
    TypePtr val_type;

    Map(TypePtr t1, TypePtr t2) : key_type{std::move(t1)}, val_type{std::move(t2)} {}

    std::string text(const size_t indent = 0) const override;
    bool involvesT(const Type& T) const override { return key_type->involvesT(T) or val_type->involvesT(T); }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr&) const override; // return *this >= *other; 

    bool operator>(const Type& other) const override;
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<Map>(*this); }
};


struct TryReassign : Type {
    std::string text(const size_t = 0) const override { return ""; }
    bool involvesT(const Type&) const override { return false; }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr&) const override { return true; };

    bool operator> (const Type& other) const override {
        if (dynamic_cast<const TryReassign*>(&other)) return true;

        return false;
    };
    bool operator>=(const Type& other) const override {
        if (dynamic_cast<const TryReassign*>(&other)) return true;

        return false;
    };

    TypePtr clone() const override { return std::make_shared<TryReassign>(*this); }
};


//* these builtins could be their own types!
namespace builtins {
    inline TypePtr Int    () { return std::make_shared<Builtin>("Int"   ); }
    inline TypePtr Double () { return std::make_shared<Builtin>("Double"); }
    inline TypePtr Bool   () { return std::make_shared<Builtin>("Bool"  ); }
    inline TypePtr String () { return std::make_shared<Builtin>("String"); }
    inline TypePtr Any    () { return std::make_shared<Builtin>("Any"   ); }
    inline TypePtr Syntax () { return std::make_shared<Builtin>("Syntax"); }
    inline TypePtr Type   () { return std::make_shared<Builtin>("Type"  ); }

    inline TypePtr BuiltinFunction() { return std::make_shared<BuiltinFunc>(); }

    inline TypePtr Address() { return std::make_shared<Pointer>(); }

    inline TypePtr _      () { return std::make_shared<TryReassign>(); };
}



// `T >= union { A; B; }` holds when T accepts every member: T >= A and T >= B.
// Every non-union operator>= should start with this
// so a union on the right is never compared by its text.
inline bool acceptsEvery(const Type& self, const Union& u) {
    return std::ranges::all_of(u.types, [&self](const TypePtr& member) { return self >= *member; });
}

// "strictly greater" means "accepts everything the other does, and the other doesn't accept all of mine"
inline bool strictlyGreater(const Type& self, const Type& other) {
    return self >= other and not (other >= self);
}

inline TypePtr VariadicOf(TypePtr type) {
    return std::make_shared<Variadic>(std::move(type));
}

inline TypePtr ListOf(TypePtr type) {
    return std::make_shared<List>(std::move(type));
}

inline TypePtr MapOf(TypePtr type1, TypePtr type2) {
    return std::make_shared<Map>(std::move(type1), std::move(type2));
}

template <std::same_as<TypePtr>... Ts>
inline TypePtr UnionOf(Ts... types) {
    return std::make_shared<Union>(std::vector<TypePtr>{std::move(types)...});
}

inline TypePtr UnionOf(std::vector<TypePtr> types) {
    return std::make_shared<Union>(std::move(types));
}

template <std::same_as<TypePtr>... Ts>
inline TypePtr TupleOf(Ts... types) {
    return std::make_shared<Tuple>(std::vector<TypePtr>{std::move(types)...});
}

inline TypePtr TupleOf(std::vector<TypePtr> types) {
    return std::make_shared<Tuple>(std::move(types));
}

inline TypePtr Unit() {
    return std::make_shared<Tuple>(std::vector<TypePtr>{});
}

inline TypePtr functionOf(std::vector<TypePtr> params, TypePtr ret) {
    return std::make_shared<Func>(
        std::move(params),
        std::vector<TypePtr>{},
        std::vector<TypePtr>{},
        std::move(ret   )
    );
}




inline Expr* isExpr(const TypePtr& t) noexcept {
    return dynamic_cast<Expr*>(t.get());
}

inline const Func* isFunction(const TypePtr& t) noexcept {
    return dynamic_cast<Func*>(t.get());
}

inline const Class* isClass(const TypePtr& t) noexcept {
    return dynamic_cast<Class*>(t.get());
}

inline const Enum* isEnum(const TypePtr& t) noexcept {
    return dynamic_cast<Enum*>(t.get());
}

inline const EnumVariant* isEnumVariant(const TypePtr& t) noexcept {
    return dynamic_cast<EnumVariant*>(t.get());
}

inline const ValueType* isValue(const TypePtr& t) noexcept {
    return dynamic_cast<ValueType*>(t.get());
}
inline const ValueType* isValue(const Type& t) noexcept {
    return dynamic_cast<const ValueType*>(&t);
}

inline const Union* isUnion(const TypePtr& t) noexcept {
    return dynamic_cast<Union*>(t.get());
}

inline const Union* isUnion(const Type& t) noexcept {
    return dynamic_cast<const Union*>(&t);
}

inline const Variadic* isVariadic(const TypePtr& t) noexcept {
    return dynamic_cast<Variadic*>(t.get());
}

inline const Tuple* isTuple(const TypePtr& t) noexcept {
    return dynamic_cast<Tuple*>(t.get());
}

inline bool isUnit(const TypePtr& t) noexcept {
    if (const auto* tuple = isTuple(t)) return tuple->types.empty();
    return false;
}

inline const List* isList(const TypePtr& t) noexcept {
    return dynamic_cast<List*>(t.get());
}

inline const Map* isMap(const TypePtr& t) noexcept {
    return dynamic_cast<Map*>(t.get());
}

inline Builtin* isBuiltin(const TypePtr& t) noexcept {
    return dynamic_cast<Builtin*>(t.get());
}

inline bool isAny(const TypePtr& t) noexcept {
    return isBuiltin(t) && t->text() == "Any";
}

inline bool isSyntax(const TypePtr& t) noexcept {
    return isBuiltin(t) && t->text() == "Syntax";
}

inline bool isType(const TypePtr& t) noexcept {
    return isBuiltin(t) && t->text() == "Type";
}

inline bool shouldReassign(const TypePtr& t) {
    return dynamic_cast<const TryReassign*>(t.get());
}
inline bool shouldReassign(const Type& t) noexcept {
    return dynamic_cast<const TryReassign*>(&t);
}

} // namespace pie::type