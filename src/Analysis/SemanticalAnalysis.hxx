#pragma once


#include <optional>
#include <source_location>
#include <string>
#include <utility>
#include <vector>
#include <unordered_map>
#include <memory>


#include "../Expr/Expr.hxx"
#include "../Type/Type.hxx"
#include "../Value/Value.hxx"


namespace pie {
namespace analysis {

std::string stringify(const std::vector<std::string>& spaces);

struct NameSpace {
    std::string name;

    NameSpace *parent = nullptr;
    std::unordered_map<std::string, size_t> members;
    std::unordered_map<std::string, std::shared_ptr<NameSpace>> children;
};


struct Env {
    std::unordered_map<std::string, size_t> vars;
    std::unordered_map<std::string, std::shared_ptr<NameSpace>> spaces;
};


class SemanticalAnalysis {
public:

    // this is an arbitrary number. Coulda been anything
    enum class ReservedIDs {
        UNNAMED = 110110110,
        DYNAMIC = 1,
        SIZE
    };
    // may have to manually maintin this for now..oopsie :))
    inline static constexpr auto RESERVED_IDS_SIZE = std::to_underlying(ReservedIDs::SIZE);


private:

    enum class EnvTag {
        SCOPE,
        SPACE,
    };

    size_t variable_index;
    size_t constant_index;

    bool inside_syntax{};

    // scopes
    std::vector<std::pair<Env, EnvTag>> env;
    std::vector<NameSpace*> current_space;
    std::unordered_map<std::string, std::pair<size_t, const value::Value>> constants;



    bool in_loop = false;

public:

    size_t next() noexcept;

    std::vector<size_t> indeces;

    SemanticalAnalysis(const size_t = 0);


    // void operator()(auto *node) { }

    void operator()(expr::Num*);
    void operator()(expr::Bool*);
    void operator()(expr::String*);
    void operator()(expr::FString*);

    void operator()(expr::Fix*);


    void accessAssign(expr::Access*, expr::Assignment*);
    void spaceAccessAssign(expr::SpaceAccess*, expr::Assignment*);

    static bool declareBefore(const expr::Expr*);
    void operator()(expr::Assignment*);
    void operator()(expr::InferredAssignment*);


    void checkPattern(expr::unpack::Pattern*);
    void checkPattern(expr::unpack::Pattern*, bool inferred); // `inferred` is a tag to dispatch at compile time

    void operator()(expr::InferredUnpackment *);
    void operator()(expr::Unpackment         *);


    void operator()(expr::Name*);

    void operator()(expr::Block*);

    void operator()(expr::Closure*);

    void operator()(expr::Call*);

    void operator()(expr::List*);
    void operator()(expr::Map*);
    void operator()(expr::Tuple*);

    void operator()(expr::ListComp*);
    void operator()(expr::MapComp*);

    void operator()(expr::Expansion*);

    void operator()(expr::UnaryFold*);

    void operator()(expr::SeparatedUnaryFold*);

    void operator()(expr::BinaryFold*);


    void operator()(expr::Class*);
    void operator()(expr::Union*);
    void operator()(expr::Enum*);

    void operator()(expr::Match*);


    void operator()(expr::Loop*);

    void operator()(expr::Break*);

    void operator()(expr::Continue*);


    void operator()(const expr::Access*);
    void operator()(expr::Cascade*);


    void operator()(expr::Import*);

    void operator()(expr::Namespace*);

    void operator()(expr::UseFix*);

    void operator()(expr::UseSpace*);

    void operator()(expr::Use*);

    void operator()(expr::SpaceAccess*);


    void operator()(expr::Grouping*);



    void operator()(expr::OpRef*);

    void operator()(expr::UnaryOp*);

    void operator()(expr::BinOp*);

    void operator()(expr::PostOp*);

    void operator()(expr::CircumOp*);

    void operator()(expr::OpCall*);

    void visitType(const type::TypePtr&);

    void operator()(expr::Hole*);
    void operator()(expr::Syntax*);

    void operator()(expr::Type*);



    void addSpace(const std::string&);

    void popSpace();



    NameSpace* matchChain(const std::vector<std::string>&, NameSpace*);

    // ideally, should be called findSpaces!
    NameSpace* findSpace(const std::vector<std::string>&, const bool global_search_only = false, const std::source_location& = std::source_location::current());

    void addVar(std::string name, const size_t);


    std::optional<size_t> findVarInSpace(const std::string&) const;


    void addNamespaces(
        std::unordered_map<std::string, std::shared_ptr<NameSpace>>& spaces,
        const std::unordered_map<std::string, std::shared_ptr<NameSpace>>& new_spaces
    );


    [[nodiscard]] std::optional<size_t> findVariable(const std::string&) const;
    [[nodiscard]] std::optional<size_t> findConstant(const std::string&) const;

    [[nodiscard]] std::unordered_map<ssize_t, const value::Value> extractConstantMap() const;


    void scope();


    void scope(const std::shared_ptr<NameSpace>&);


    void unscope();

    struct ScopeGuard {
        SemanticalAnalysis* that;
         ScopeGuard(SemanticalAnalysis* t) : that{t} { that->scope(); }
        ~ScopeGuard() { that->unscope(); }
    };
};




} // namespace analysis
} // namespace pie
