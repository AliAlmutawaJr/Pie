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



struct ExprType : Type {
    expr::ExprPtr t;

    explicit ExprType(expr::ExprPtr s) noexcept : t{std::move(s)} {}

    std::string text(const size_t indent = 0) const override;
    bool involvesT(const Type& T) const override;
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override { return *this >= *other; }

    bool operator>(const Type& other) const override;
    bool operator>=(const Type& other) const override;


    TypePtr clone() const override { return std::make_shared<ExprType>(*this); }
};


struct BuiltinType : Type {
    std::string t;

    explicit BuiltinType(std::string s) noexcept : t{std::move(s)} { }

    std::string text(const size_t = 0) const override { return t; };
    bool involvesT(const Type& T) const override { return T == *this; }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override { return *this >= *other; }

    bool operator> (const Type& other) const override;
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<BuiltinType>(*this); }
};


struct BuiltinFunctionType : Type {

    explicit BuiltinFunctionType() noexcept { }

    std::string text(const size_t = 0) const override { return "BuiltinFunction"; }
    bool involvesT(const Type& T) const override { return T == *this; }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override { return *this >= *other; }

    bool operator> (const Type& other) const override;
    bool operator>=(const Type&) const override;

    TypePtr clone() const override { return std::make_shared<BuiltinFunctionType>(*this); }
};


struct AddressType : Type {

    explicit AddressType() noexcept { }

    std::string text(const size_t = 0) const override { return "Address"; }
    bool involvesT(const Type& T) const override { return T == *this; }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override { return *this >= *other; }

    bool operator> (const Type& other) const override;
    bool operator>=(const Type&) const override;

    TypePtr clone() const override { return std::make_shared<AddressType>(*this); }
};


struct ValueType : Type {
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


struct ConceptType : Type {
    value::ValuePtr func; // should this be std::shared_ptr<expr::Closure>?? or 

    explicit ConceptType(value::ValuePtr v) noexcept : func{std::move(v)} {}

    std::string text(const size_t indent = 0) const override;
    bool involvesT(const Type& T) const override { return T == *this; }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr&) const override;


    // No concept is greater than another type...
    // or at least, that can't really be checked here
    bool operator>(const Type&) const override { return false; }
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<ConceptType>(*this); }
};


struct LiteralType : Type {
    std::shared_ptr<value::ClassValue> cls;

    explicit LiteralType(std::shared_ptr<pie::value::ClassValue> c) noexcept : cls{std::move(c)} {}

    std::string text(const size_t indent = 0) const override;
    bool involvesT(const Type& T) const override { return T == *this; }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override {
        return *this >= *other; // not checking value...for now at least to see how things go
    }

    bool operator>(const Type& other) const override;
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<LiteralType>(*this); }
};


struct UnionType : Type {
    std::vector<TypePtr> types;

    explicit UnionType(std::vector<TypePtr> ts) noexcept : types{std::move(ts)} {}


    std::optional<TypePtr> whichType(interp::Visitor *v, const value::Value& value, const TypePtr& type) const {
        for (const auto& t : types) {
            if (t->typeCheck(v, value, type)) return t;
        }

        return {};
    }

    std::string text(const size_t indent = 0) const override;
    bool involvesT(const Type& T) const override;
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr&) const override;

    bool operator>(const Type& other) const override;
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<UnionType>(*this); }
};


struct Enum : Type {
    struct EnumValue { std::string name;                                   };
    struct EnumType  { std::string name; std::vector<type::TypePtr> types; };
    using Variant = std::variant<EnumValue, EnumType>;

    std::vector<Variant> variants;
    std::shared_ptr<value::Fields> fields;

    // captured environment
    value::Env env;
    // the namespace the class was declared in
    std::vector<interp::NameSpace*> spaces;

    Enum(
        std::vector<Variant> varis,
        std::shared_ptr<value::Fields> flds,
        value::Env e,
        std::vector<interp::NameSpace*> sp
    ) noexcept :
    variants{std::move(varis)},
    fields{std::move(flds)},
    env{std::move(e)},
    spaces{std::move(sp)}
    { }


    static std::string stringifyVariant(const Variant& variant, const size_t indent = 0) {
        if (std::holds_alternative<EnumValue>(variant)) return get<EnumValue>(variant).name;
        const auto& type_variant = get<EnumType>(variant);

        std::string s = type_variant.name + " {\n";
        for (const std::string space(indent + 4, ' '); const auto& type : type_variant.types) {
            s += space + type->text(indent + 4) + ",\n";
        }

        s.pop_back(); s.pop_back(); s.push_back('\n');

        return s + std::string(indent, ' ') + '}';
    }


    std::string text(const size_t indent = 0) const override;
    bool involvesT(const Type& T) const override;
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr&) const override;

    bool operator>(const Type& other) const override;
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<Enum>(*this); }
};


struct TupleType final : Type {
    std::vector<TypePtr> types;

    explicit TupleType(std::vector<TypePtr> ts) : types{std::move(ts)} {}

    std::string text(const size_t = 0) const override;
    bool involvesT(const Type& T) const override;
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override;

    bool operator>(const Type&) const override;
    bool operator>=(const Type&) const override;

    TypePtr clone() const override { return std::make_shared<TupleType>(*this); }
};



struct FuncType final : Type {
    std::vector<TypePtr> params;
    std::vector<TypePtr> pos_params;
    std::vector<TypePtr> kw_params;
    TypePtr ret;

    std::vector<std::string> kw_names;     // in step with kw_params

    FuncType(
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

    TypePtr clone() const override { return std::make_shared<FuncType>(*this); }
};



struct VariadicType final : Type {
    TypePtr type;

    explicit VariadicType(TypePtr t) : type{std::move(t)} {}

    std::string text(const size_t = 0) const override;
    bool involvesT(const Type& T) const override { return type->involvesT(T); }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override { return *this >= *other; }

    bool operator>(const Type& other) const override;
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<VariadicType>(*this); }
};


struct ListType final : Type {
    TypePtr type;

    explicit ListType(TypePtr t) : type{std::move(t)} {}

    std::string text(const size_t = 0) const override;
    bool involvesT(const Type& T) const override { return type->involvesT(T); }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr& other) const override;


    bool operator>(const Type& other) const override;
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<ListType>(*this); }
};

struct MapType final : Type {
    TypePtr key_type;
    TypePtr val_type;

    MapType(TypePtr t1, TypePtr t2) : key_type{std::move(t1)}, val_type{std::move(t2)} {}

    std::string text(const size_t indent = 0) const override;
    bool involvesT(const Type& T) const override { return key_type->involvesT(T) or val_type->involvesT(T); }
    bool typeCheck(interp::Visitor*, const value::Value&, const TypePtr&) const override; // return *this >= *other; 

    bool operator>(const Type& other) const override;
    bool operator>=(const Type& other) const override;

    TypePtr clone() const override { return std::make_shared<MapType>(*this); }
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
    inline TypePtr Int    () { return std::make_shared<BuiltinType>("Int"   ); }
    inline TypePtr Double () { return std::make_shared<BuiltinType>("Double"); }
    inline TypePtr Bool   () { return std::make_shared<BuiltinType>("Bool"  ); }
    inline TypePtr String () { return std::make_shared<BuiltinType>("String"); }
    inline TypePtr Any    () { return std::make_shared<BuiltinType>("Any"   ); }
    inline TypePtr Syntax () { return std::make_shared<BuiltinType>("Syntax"); }
    inline TypePtr Type   () { return std::make_shared<BuiltinType>("Type"  ); }

    inline TypePtr BuiltinFunction() { return std::make_shared<BuiltinFunctionType>(); }

    inline TypePtr Address() { return std::make_shared<AddressType>(); }

    inline TypePtr _      () { return std::make_shared<TryReassign>(); };
}



// `T >= union { A; B; }` holds when T accepts every member: T >= A and T >= B.
// Every non-union operator>= should start with this
// so a union on the right is never compared by its text.
inline bool acceptsEvery(const Type& self, const UnionType& u) {
    return std::ranges::all_of(u.types, [&self](const TypePtr& member) { return self >= *member; });
}

// "strictly greater" means "accepts everything the other does, and the other doesn't accept all of mine"
inline bool strictlyGreater(const Type& self, const Type& other) {
    return self >= other and not (other >= self);
}

inline TypePtr VariadicOf(TypePtr type) {
    return std::make_shared<VariadicType>(std::move(type));
}

inline TypePtr ListOf(TypePtr type) {
    return std::make_shared<ListType>(std::move(type));
}

inline TypePtr MapOf(TypePtr type1, TypePtr type2) {
    return std::make_shared<MapType>(std::move(type1), std::move(type2));
}

template <std::same_as<TypePtr>... Ts>
inline TypePtr UnionOf(Ts... types) {
    return std::make_shared<UnionType>(std::vector<TypePtr>{std::move(types)...});
}

inline TypePtr UnionOf(std::vector<TypePtr> types) {
    return std::make_shared<UnionType>(std::move(types));
}

template <std::same_as<TypePtr>... Ts>
inline TypePtr TupleOf(Ts... types) {
    return std::make_shared<TupleType>(std::vector<TypePtr>{std::move(types)...});
}

inline TypePtr TupleOf(std::vector<TypePtr> types) {
    return std::make_shared<TupleType>(std::move(types));
}

inline TypePtr Unit() {
    return std::make_shared<TupleType>(std::vector<TypePtr>{});
}




inline ExprType* isExpr(const TypePtr& t) noexcept {
    return dynamic_cast<ExprType*>(t.get());
}

inline const FuncType* isFunction(const TypePtr& t) noexcept {
    return dynamic_cast<FuncType*>(t.get());
}

inline const LiteralType* isClass(const TypePtr& t) noexcept {
    return dynamic_cast<LiteralType*>(t.get());
}

inline const ValueType* isValue(const TypePtr& t) noexcept {
    return dynamic_cast<ValueType*>(t.get());
}
inline const ValueType* isValue(const Type& t) noexcept {
    return dynamic_cast<const ValueType*>(&t);
}

inline const UnionType* isUnion(const TypePtr& t) noexcept {
    return dynamic_cast<UnionType*>(t.get());
}

inline const UnionType* isUnion(const Type& t) noexcept {
    return dynamic_cast<const UnionType*>(&t);
}

inline const VariadicType* isVariadic(const TypePtr& t) noexcept {
    return dynamic_cast<VariadicType*>(t.get());
}

inline const TupleType* isTuple(const TypePtr& t) noexcept {
    return dynamic_cast<TupleType*>(t.get());
}

inline bool isUnit(const TypePtr& t) noexcept {
    if (const auto* tuple = isTuple(t)) return tuple->types.empty();
    return false;
}

inline const ListType* isList(const TypePtr& t) noexcept {
    return dynamic_cast<ListType*>(t.get());
}

inline const MapType* isMap(const TypePtr& t) noexcept {
    return dynamic_cast<MapType*>(t.get());
}

inline BuiltinType* isBuiltin(const TypePtr& t) noexcept {
    return dynamic_cast<BuiltinType*>(t.get());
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