#pragma once

#include <memory>
#include <string>
#include <vector>
#include <variant>
#include <unordered_map>
#include <utility>


#include "../Expr/Expr.hxx"
#include "../Type/Type.hxx"
#include "../Declarations.hxx"



namespace pie {
namespace value {

struct Variants;
struct Fields;
struct Members;
struct Elements;
struct Items;


// todo: clean this up. ClassValue doesn't need to exist
// idealy, should be defined in Type.cxx/hxx
struct ClassValue {
    std::shared_ptr<Fields> blueprint;
    // captured environment
    value::Env env;
    // the namespace the class was declared in
    std::vector<interp::NameSpace*> spaces;
};



using  Pack  = std::shared_ptr<Elements>;
using Object = std::pair<type::TypePtr, std::shared_ptr<Members>>;
struct List  { std::shared_ptr<Elements> elts; };
struct Tuple { std::shared_ptr<Elements> elts; };
struct Map   { std::shared_ptr<Items> items;   };

struct BuiltinFunction { std::string func_name; };

// represents any C pointer
struct Address {
    std::string name;
    void *pointer;
};

struct Code {
    expr::ExprPtr expr;
    expr::Node node;


    // capturing surrounding enovronment for deffered evaluation
    // i mean, this is basically a thunk
    struct {
        value::Env env{};
        value::Env returned_env{};
        value::Env passed_env{};
    } envs;

    using This = std::variant<value::Object, value::EnumObject>;
    std::vector<This> selfs{};

    std::vector<interp::NameSpace*> spaces;


    explicit Code(expr::ExprPtr e) noexcept : expr{std::move(e)}, node{expr->variant()} { }



    void inSpace(const std::vector<interp::NameSpace*>& sps) { spaces = sps; }

    void capture(const value::Environment& e) {
        for (const auto& [key, value] : e) {
            envs.env.env[key] = value;
        }
    }

    void returnCapture(const value::Environment& e) {
        for (const auto& [key, value] : e) {
            envs.returned_env.env[key] = value;
        }
    }

    void passedCapture(const value::Environment& e) {
        for (const auto& [key, value] : e) {
            envs.passed_env.env[key] = value;
        }
    }

    void captureOps(const Operators& ops) {
        for (const auto& [key, value] : ops) {
            envs.env.nonpre_op_env[key] = value;
        }
    }

    void capturePrefixOps(const Operators& ops) {
        for (const auto& [key, value] : ops) {
            envs.env.prefix_op_env[key] = value;
        }
    }

    void captureThis(const This& obj) { selfs.push_back(obj); }
};
[[maybe_unused]] inline Code borrow(expr::Expr* e) noexcept { return Code{expr::ExprPtr{expr::ExprPtr{}, e}}; }


using VariantType = std::variant<
    // ssize_t,
    BigInt,
    double,
    bool,
    std::string,
    expr::Closure,
    BuiltinFunction,
    type::TypePtr,
    Object,
    EnumObject,
    Code,
    Pack,
    List,
    Map,
    Tuple,
    Address
>;

struct Value final : public VariantType {
    using VariantType::variant;
    using VariantType::operator=;
};

using ValuePtr = std::shared_ptr<Value>;


std::string stringify(const Value& value, const size_t indent = {}, const bool show_hidden = false);
[[nodiscard]] bool operator==(const Value& lhs, const Value& rhs) noexcept;

}
}


// needed for maps
template<>
struct std::hash<pie::value::Value> { size_t operator()(const pie::value::Value& value) const { return std::hash<std::string>{}(pie::value::stringify(value)); } };


namespace pie {
namespace value {

struct Fields   { std::vector<std::tuple<expr::Name, type::TypePtr, expr::ExprPtr>> fields;    };
struct Members  { std::vector<std::tuple<expr::Name, type::TypePtr, ValuePtr>>      members;   };
struct Elements { std::vector<Value> values;                                                   };
struct Items    { std::unordered_map<Value, Value> map;                                        };


template <typename ...Ts>
[[nodiscard]] inline Pack makePack(Ts&&... args) {
    return std::make_shared<Elements>(std::forward<Ts>(args)...);
}

[[nodiscard]] inline Pack makePack(std::vector<Value> values) {
    return std::make_shared<Elements>(std::move(values));
}


[[nodiscard]] inline List makeList(std::vector<Value> values = {}) {
    return {std::make_shared<Elements>(std::move(values))};
}


[[nodiscard]] inline Map makeMap(std::unordered_map<Value, Value> items = {}) {
    return {std::make_shared<Items>(std::move(items))};
}

[[nodiscard]] inline Tuple makeTuple(std::vector<Value> values = {}) {
    return {std::make_shared<Elements>(std::move(values))};
}


[[nodiscard]] inline Object makeObject(
    type::TypePtr type,
    std::vector<std::tuple<expr::Name, type::TypePtr, Value>> members
) {

    std::vector<std::tuple<expr::Name, type::TypePtr, ValuePtr>> actual_members;
    for (auto& [name, type, value] : members)
        actual_members.emplace_back(
            std::move(name),
            std::move(type),
            std::make_shared<Value>(std::move(value))
        );


    return {
        std::move(type),
        std::make_shared<Members>(std::move(actual_members))
    };
}


using Environment = std::unordered_map<
    ssize_t,
    std::tuple<
        SpaceRef,
        value::ValuePtr,
        type::TypePtr
    >
>;

}
}

