#pragma once

#include <vector>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <memory>



#include <boost/multiprecision/cpp_int.hpp>

#include "Lex/Token.hxx"
#include "VM/ByteCode.hxx"



using BigInt = boost::multiprecision::cpp_int;


namespace pie {

namespace type {
    using TypePtr = std::shared_ptr<struct Type>;
}


namespace expr { struct Fix; }
using Operators  = std::unordered_map<std::string, std::shared_ptr<expr::Fix>>;

namespace interp {
    class Visitor;
    struct NameSpace;
}

namespace value {
    struct Elements;
    struct Fields;
    struct EnumVariant;
    struct EnumObject;
    struct ClassValue;
    struct Value;
    using ValuePtr = std::shared_ptr<Value>;

    struct Members;

    using     Object = std::pair<type::TypePtr, std::shared_ptr<Members>>;
    struct EnumObject {
        type::TypePtr type;
        std::shared_ptr<Elements> values;
        std::shared_ptr<Members> members;
    };

    struct SpaceRef {
        std::string name;
        interp::NameSpace* space = nullptr;

        bool isRef() const { return space != nullptr; }
    };

    using Environment = std::unordered_map<
        ssize_t,
        std::tuple<
            SpaceRef,
            value::ValuePtr,
            type::TypePtr
        >
    >;


    enum class EnvTag {
        NONE,
        FUNC,
        SCOPE,
    };

    struct Env {
        Environment env;
        Operators prefix_op_env;
        Operators nonpre_op_env;

        EnvTag tag = EnvTag::NONE;
    };
}


namespace expr {


// in case I wanna change it, maybe to something like "$"
inline constexpr std::string_view HOLE_PREFIX = "$";


// has to be pointers kuz we're forward declareing
// has to be forward declared bc we're using in in the class bellow
using Node = std::variant<
    struct Num               *,
    struct Bool              *,
    struct String            *,
    struct FString           *,
    struct Name              *,
 // struct Pack              *,
    struct Tuple             *,
    struct List              *,
    struct Map               *,
    struct ListComp          *,
    struct MapComp           *,
    struct Expansion         *,
    struct UnaryFold         *,
    struct SeparatedUnaryFold*,
    struct BinaryFold        *,
    struct Assignment        *,
    struct InferredAssignment*,
    struct Unpackment        *,
    struct InferredUnpackment*,
    struct Class             *,
    struct Union             *,
    struct Enum              *,
    struct Match             *,
    struct Type              *,
    struct Loop              *,
    struct Break             *,
    struct Continue          *,
    struct Access            *,
    struct Cascade           *,
    struct Namespace         *,
    struct Use               *,
    struct UseSpace          *,
    struct UseFix            *,
    struct Import            *,
    struct SpaceAccess       *,
    struct Hole              *,
    struct Syntax            *,
    struct Grouping          *,
    struct OpRef             *,
    struct UnaryOp           *,
    struct BinOp             *,
    struct PostOp            *,
    struct CircumOp          *,
    struct OpCall            *,
    struct Call              *,
    struct Closure           *,
    struct Block             *,
    struct Prefix            *,
    struct Infix             *,
    struct Suffix            *,
    struct Exfix             *,
    struct Operator          *
>;


struct Expr;

using ExprPtr = std::shared_ptr<Expr>;
using Captures = std::unordered_map<std::string, ExprPtr>;
using Fillings = std::unordered_map<std::string, ExprPtr>;


struct Expr {
    util::SourceSpan span;


    ssize_t var_ID{-1};
    ssize_t constant_ID{-1};


    Expr(util::SourceSpan sp) noexcept : span{std::move(sp)} { }

    virtual ~Expr() = default;
    virtual std::string stringify(const size_t = 0) const = 0;
    virtual bool involvesName(const std::string_view) const = 0;


    virtual bool matches([[maybe_unused]] Expr* code, Captures&) const = 0;
    virtual ExprPtr fillWith(const Fillings&) const { return nullptr; }

    virtual Node variant() = 0;
};


} // namespace expr


namespace vm {
    enum class Code : size_t;
    using Chunk = std::vector<Code>;
};

} // namespace pie