#pragma once

#include <vector>
#include <string>
#include <string_view>
#include <unordered_map>
#include <filesystem>
#include <variant>
#include <optional>
#include <tuple>
#include <algorithm>
#include <ranges>
#include <iterator>
#include <memory>
#include <utility>
#include <concepts>
#include <type_traits>


#include <cctype>
#include <cassert>
#include <dlfcn.h>

#include <stdx/tuple.hpp>


#if not WEB_PIE
#include <ffi.h>
#endif


#include "../Declarations.hxx"
#include "../Utils/utils.hxx"
#include "../Lex/Token.hxx"
#include "../Analysis/SemanticalAnalysis.hxx"
#include "../Expr/Expr.hxx"
#include "../Value/Value.hxx"
#include "../Type/Type.hxx"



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



template <typename T>
concept ClosureLike = requires(T t) {
    t.returnCapture(value::Environment{});
    t.passedCapture(value::Environment{});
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

    void setCurrentSpan(util::SourceSpan span);
    const util::SourceSpan& getCurrentSpan() const;


    Visitor(std::vector<size_t> indices, std::filesystem::path r, std::span<std::string_view> arg_vec) noexcept;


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

    bool prefixOpsContain(const std::string& op) const;



    bool opsContain(const std::string& op) const;


    const std::shared_ptr<expr::Fix>& findPrefixOp(const std::string& op, const std::source_location& loc = std::source_location::current()) const;


    const std::shared_ptr<expr::Fix>& findOp(const std::string& op, const std::source_location& loc = std::source_location::current()) const;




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


    ValueType operator()(const expr::Num *n);


    ValueType operator()(const expr::Bool *b);


    ValueType operator()(const expr::String *s);


    ValueType operator()(const expr::FString *fs);


    std::optional<ValueType> checkMemberInThisObject(const std::string& name) const;

    std::optional<ValueType> checkMemberInThisObject(const ssize_t ID) const;


    ValueType changeThis(const std::string& name, const value::Value& val);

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

    NameSpace* refSpace(const size_t ID) const;

    ValueType fetchRef(const expr::Name *n);


    ValueType operator()(const expr::Name *n);


    ValueType operator()(const expr::Expansion *exp);


    ValueType operator()(const expr::List *list);


    ValueType operator()(const expr::Tuple *tuple);


    ValueType operator()(const expr::Map *map);


    value::Value typeCheck(const value::Value& value, const type::TypePtr& type, std::string err_msg = "", const std::source_location& location = std::source_location::current());


    static std::string stringifyParam(const expr::Closure::Param& param);


    void bindParam(const expr::Closure::Param& parameter, ValueType valuetype, value::Environment& args_env);


    ValueType operator()(const expr::UnaryFold *fold);


    ValueType operator()(const expr::SeparatedUnaryFold *fold);


    ValueType operator()(const expr::BinaryFold *fold);


    ValueType accessAssign(const expr::Assignment *ass, expr::Access *acc);



    ValueType spaceAccessAssign(const expr::Assignment *ass, expr::SpaceAccess *sa);



    ValueType refAssign(const expr::Assignment *ass, const expr::Name* name);


    // code in backticks doesn't know which variables will be around when it runs
    // so its names are DYNAMIC
    // which means they're found by name..
    // assigning to one, changes the nearest variable with that name
    // ..or makes one here
    ValueType dynamicAssign(const expr::Assignment *ass, const expr::Name* name);



    ValueType nameAssign(const expr::Assignment *ass, const expr::Name* name);


    ValueType operator()(const expr::Assignment *ass);


    ValueType operator()(const expr::InferredAssignment *infr);



    ValueType accessUnpackment(const auto& expr_str, expr::Access *acc, value::Value value) {

        if (auto name = dynamic_cast<const expr::Name*>(acc->var.get()); name and name->name == "self") {
            if (selves.empty())
                util::error("Can't use 'self' outside of class scope: " + expr_str()); // shouldn't happen anyway

            if (not checkMemberInThisObject(acc->member->stringify()))
                util::error("Name '" + acc->member->stringify() + "' not found in object '" + acc->var->stringify() + "' in assignment: " + expr_str());

            return changeThis(acc->member->stringify(), value);
        }


        const value::Value left = std::visit(*this, acc->var->variant()).value;

        if (not std::holds_alternative<value::Object>(left)) util::error("Can't access a non-class type!");

        const auto& obj = get<value::Object>(left);

        const auto& found = std::ranges::find_if(obj.second->members,
            [name = acc->member->stringify()] (const auto& member) { return get<expr::Name>(member).name == name; }
        );
        if (found == obj.second->members.end()) util::error("In unpackment '" + expr_str() + "', Name '" + acc->member->stringify() + "' doesn't exist in object: " + stringify(obj));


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

        auto [_, __, type] = space->members[sa->expr->var_ID];

        *get<value::ValuePtr>(space->members[sa->expr->var_ID]) = typeCheck(value, type,
            "In unpackment: " + expr_str() +
            "\nType mis-match! Variable `" + sa->stringify() + "` expected: " + type->text() + ", got: " + typeOf(value)->text()
        );

        return {*get<value::ValuePtr>(space->members[sa->expr->var_ID]), type};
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



    static std::vector<std::string> memberNames(const value::Value&);
    std::optional<ValueType> memberOf(const value::Value&, const std::string&);


    // @pre-condition: values.reserve(n)
    template <bool TEST = false>
    std::conditional_t<TEST, bool, void> unpackIntoList(
        const auto& expr_str,
        std::vector<ValueType>& valuetypes,
        const value::Value& value,
        const size_t atleast,
        const bool has_pack = false
    ) {
        if (std::holds_alternative<value::Object>(value)) {
            const auto& object = get<value::Object>(value);

            if (object.second->members.size() < atleast) {
                if constexpr (TEST) return false;
                else util::error("Unpacking more members than available: " + expr_str());
            }

            for (const auto& [_, type, value_ptr] : object.second->members) {
                // make sure to capture `self` when destructring a method!
                if (std::holds_alternative<expr::Closure>(*value_ptr)) {
                    get<expr::Closure>(*value_ptr).captureThis(object);
                }

                valuetypes.emplace_back(*value_ptr, type);
                // valuetypes.emplace_back(*value_ptr, type);
            }
        }
        else if (std::holds_alternative<value::EnumObject>(value)) {
            const auto& object = get<value::EnumObject>(value);

            // should we require exact length?
            if (not has_pack and object.values->values.size() != atleast) {
                if constexpr (TEST) return false;
                else util::error("Unpacking more values than available: " + expr_str());
            }

            for (const auto& value : object.values->values) {
                valuetypes.emplace_back(value, typeOf(value));
            }
        }
        else if (std::holds_alternative<value::List>(value)) {
            const auto& list = get<value::List>(value);

            if (not has_pack and list.elts->values.size() != atleast) {
                if constexpr (TEST) return false;
                else util::error("Unpacking more elements than available: " + expr_str());
            }

            for (const auto& value : list.elts->values) {
                valuetypes.emplace_back(value, typeOf(value));
            }
        }
        else if (std::holds_alternative<value::Tuple>(value)) {
            const auto& tuple = get<value::Tuple>(value);

            if (not has_pack and tuple.elts->values.size() != atleast) {
                if constexpr (TEST) return false;
                else util::error("Unpacking more elements than available: " + expr_str());
            }

            for (const auto& value : tuple.elts->values) {
                valuetypes.emplace_back(value, typeOf(value));
            }
        }
        else if (std::holds_alternative<value::Map>(value)) {
            const auto& map = get<value::Map>(value);

            if (not has_pack and map.items->map.size() != atleast) {
                if constexpr (TEST) return false;
                else util::error("Unpacking more elements than available: " + expr_str());
            }

            for (const auto& [key, value] : map.items->map) {
                auto list = value::makeTuple({key, value});
                valuetypes.emplace_back(list, typeOf(list));
            }
        }
        else if (std::holds_alternative<value::Pack>(value)) {
            const auto& list = get<value::Pack>(value);

            if (not has_pack and list->values.size() != atleast) {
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

        if (std::holds_alternative<value::List>(value)) {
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
        else util::error("Map unpacking is not allowed: " + expr_str());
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



    std::optional<ValueType> checkMatchedMethod(const value::Value& value);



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
            if (not std::holds_alternative<value::Code>(valuetype.value)) {
                if constexpr (MODE != TEST)
                    util::error(
                        "In Unpackment:\n" + expr_str() + "\n"
                        "Code pattern " + expr::unpack::stringifyPattern(pattern) +
                        " can only match Syntax. Got: " + value::stringify(valuetype.value)
                    );
                else return false;
            }


            // auto target = expr::toExpr(get<expr::Node>(valuetype.value));
            auto target = get<value::Code>(valuetype.value).expr.get();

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
                            pieces.push_back(value::Code{piece});

                        value = std::make_shared<value::Value>(value::makePack(std::move(pieces)));
                        type = type::VariadicOf(type::builtins::Syntax());
                    }
                    else {
                        value = std::make_shared<value::Value>(value::Code{captures.at(name)});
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


        // non-owning
        std::vector<const expr::unpack::Pattern*> patterns, dotted;
        for (const auto& sub : list->patterns) {
            const auto e = dynamic_cast<const Expr*>(sub.get());
            if (e and e->dotted) dotted.push_back(sub.get());
            else               patterns.push_back(sub.get());
        }


        // only go through positional patterns.
        // a pack can never be dotted (named or whatever)
        const auto pack_index = [&patterns] -> std::optional<size_t> {
            for (size_t i{}; const auto& sub : patterns)
                if (++i; dynamic_cast<const Pack*>(sub)) return i - 1;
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


        // `.x` claims the first unclaimed value named `x`, and positional patterns fill what's left
        const auto names = memberNames(valuetype.value);
        std::vector<bool> taken(valuetypes.size());
        for (const auto *sub : dotted) {
            const auto name = static_cast<const Expr*>(sub)->expr->stringify();

            std::optional<ValueType> member;
            for (size_t i{}; i < names.size(); ++i) {
                if (not taken[i] and names[i] == name) { // find the first non-taken member (single, lol incel)
                    taken[i] = true;
                    member = valuetypes[i];
                    break;
                }
            }


            if (not member) {
                if constexpr (MODE == TEST or MODE == VARIADIC) return false;
                else util::error("In Unpackment:\n" + expr_str() + "\nNo member named `" + name + "` in: " + value::stringify(og_value));
            }

            if (not matchPattern<MODE>(expr_str, sub, *member, record)) return false;
        }

        for (size_t i = taken.size(); i-- > 0;)
            if (taken[i]) valuetypes.erase(valuetypes.begin() + i);

        if (valuetypes.size() < patterns.size() - pack_index.has_value()) {
            if constexpr (MODE == TEST or MODE == VARIADIC) return false;
            else util::error("Unpacking more values than available: " + expr_str());
        }

        const size_t size = valuetypes.size();


        if (not pack_index) {
            for (const auto& [sub, vt] : std::views::zip(patterns, valuetypes))
                if (not matchPattern<MODE>(expr_str, sub, vt, record)) return false;

            return true;
        }


        const size_t leading_count  = *pack_index;
        const size_t trailing_count = patterns.size() - leading_count - 1; // minus 1 for the pack

        for (const auto& [sub, vt] : std::views::zip(patterns, valuetypes) | std::views::take(leading_count))
            if (not matchPattern<MODE>(expr_str, sub, vt, record)) return false;


        if (const auto pack_pattern = dynamic_cast<const Pack*>(patterns[*pack_index]); pack_pattern->pattern) {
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
                list->patterns | std::views::drop(patterns.size()       - trailing_count),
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



    ValueType operator()(const expr::InferredUnpackment *unpack);



    ValueType operator()(const expr::Unpackment *unpack);


    ValueType createClass(
        std::vector<std::tuple<expr::Name, type::TypePtr, expr::ExprPtr>> fields
        // ,value::Env names = {}
    );

    ValueType operator()(expr::Class *cls);



    ValueType operator()(const expr::Union *onion);



    ValueType operator()(const expr::Enum *enumeration);



    ValueType objectAccess(const value::Object& obj, const std::string& name);


    ValueType enumObjectAccess(const value::EnumObject& obj, const std::string& name);



    ValueType staticAccess(const type::Class& cls, const std::string& name);


    ValueType enumAccess(const type::Enum& enm, const std::string& name);


    ValueType packAccess(const value::Pack& pack, const std::string& name);


    ValueType operator()(const expr::Access *acc);




    ValueType operator()(const expr::Cascade *cas);



    NameSpace* matchChain(const std::vector<std::string>& names, NameSpace *space);


    NameSpace* findNS(const std::vector<std::string>& names, const bool global_search_only);





    void addSpace(const std::string& name);


    void popSpace();





    ValueType operator()(const expr::Namespace*);


    ValueType operator()(const expr::Use*);


    void pullOperators(const NameSpace*);
    ValueType operator()(const expr::UseSpace*);


    ValueType operator()(const expr::UseFix*);



    void addNamespaces(
        std::unordered_map<std::string, std::shared_ptr<NameSpace>>& spaces,
        const std::unordered_map<std::string, std::shared_ptr<NameSpace>>& new_spaces
    );

    static ValueType zenOfPie();


    ValueType operator()(const expr::Import *import);


    ValueType operator()(const expr::SpaceAccess *sa);




    ValueType operator()(const expr::Match *m);


    ValueType operator()(const expr::Hole*);


    ValueType operator()(const expr::Syntax *syn);


    ValueType operator()(const expr::Type* type);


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



    ValueType operator()(const expr::Loop *loop);


    ValueType operator()(const expr::ListComp *comp);


    ValueType operator()(const expr::MapComp *comp);


    ValueType operator()(const expr::Break *brake);

    ValueType operator()(const expr::Continue *cont);


    //* only added to differentiate between expressions such as: 1 + 2 and (1 + 2)
    ValueType operator()(const expr::Grouping *g);


    static void checkNoSyntaxType(const std::vector<expr::ExprPtr>& funcs);

    expr::Closure* resolveOverloadSet(
        const std::string& name,
        const std::vector<expr::ExprPtr>& funcs,
        // const std::vector< type::TypePtr >& types,
        const std::vector<value::Value>& values
    );



    const value::Value& checkReturnType(const value::Value& ret, const type::TypePtr return_type, const std::source_location& location = std::source_location::current());



    ValueType operator()(const expr::OpRef   *);
    ValueType operator()(const expr::UnaryOp *);
    ValueType operator()(const expr::BinOp   *);
    ValueType operator()(const expr::PostOp  *);
    ValueType operator()(const expr::CircumOp*);
    ValueType operator()(const expr::OpCall  *);

    std::optional<value::Value> objectIsCallable(const value::Object& obj);



    ValueType operator()(const expr::Call *call);



    struct ScopeGuard; // forward declaring so the below function knows about it


    void variadicCall(
        const expr::Closure& func,
        std::vector<std::pair<expr::Closure::Param, type::TypePtr>> pos_params,
        std::vector<expr::ExprPtr> defaults,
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



        auto expand_at = expandWhere(args);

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
            if (syntax) val = value::Code{expr};
            else        val = std::visit(*this, expr->variant()).value;
            return val;
        };

        const auto evalDefault = [this, &defaults, F] (const size_t i, const bool syntax) {
            const auto& expr = defaults[i - F];
            value::Value val;
            if (syntax) val = value::Code{expr};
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


    std::vector<std::pair<size_t, std::vector<value::Value>>> expandWhere(const std::vector<pie::expr::ExprPtr>& args) {
        std::vector<std::pair<size_t, std::vector<value::Value>>> expand_at;
        for (size_t i{}; i < args.size(); ++i) {
            if (const auto expand = dynamic_cast<const expr::Expansion*>(args[i].get())) {
                const value::Value pack = std::visit(*this, expand->pack->variant()).value;

                if (not std::holds_alternative<value::Pack>(pack))
                    util::error("Expansion applied on a non-pack variable: " + args[i]->stringify());

                expand_at.push_back({i, get<value::Pack>(pack)->values});
            }
        }

        return expand_at;
    }

    // sets up the arguments
    void 
    regularCall(
        const expr::Closure& func,
        std::vector<std::pair<expr::Closure::Param, type::TypePtr>> pos_params,
        std::vector<expr::ExprPtr> defaults,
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


        auto expand_at = expandWhere(args);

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
                    if (is_syntax) value = value::Code{expr};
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
                if (is_syntax) value = value::Code{expr};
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



    static void narrowClosureType(expr::Closure& closure, const type::Func& declared);

    static bool isSyntaxParam(const expr::Closure::Param& sid);



    using NamedArgs = std::vector<std::pair<std::string, expr::ExprPtr>>;

    static bool isNamed(const NamedArgs& named_args, const std::string& name) {
        return std::ranges::any_of(named_args, [&name] (const auto& arg) { return arg.first == name; });
    }

    static bool eraseNamed(NamedArgs& named_args, const std::string& name) {
        const auto it = std::ranges::find_if(named_args, [&name] (const auto& arg) { return arg.first == name; });
        if (it == named_args.end()) return false;

        named_args.erase(it);
        return true;
    }


    // returns params that weren't passed by name, in declaration order,
    // and the variadic's index among them (nullopt if there isn't one, or it was passed by name)
    static std::pair<std::vector<std::pair<expr::Closure::Param, type::TypePtr>>, std::optional<size_t>> positionalParams(
        const std::vector<expr::Closure::Param>& params,
        const std::vector<type::TypePtr>& params_types,
        const std::optional<size_t> variadic_index,
        // auto named_args, // copy since we erase from it
        std::vector<std::pair<std::string, expr::ExprPtr>> named_args,
        const size_t pos_only // the first `pos_only` params can't be named.
    );


    static bool findType(const expr::Closure& func, const size_t p, const type::TypePtr& type);



    value::Value checkArg(value::Value val, const type::TypePtr& type, const expr::Closure::Param& param);



    void bindNamedArgs(const expr::Call* call, const expr::Closure& func, value::Environment& args_env);




    void positionalCall(
        const expr::Closure& func,
        std::vector<std::pair<expr::Closure::Param, type::TypePtr>> pos_params,
        const std::optional<size_t>& pos_variadic_index,
        std::vector<expr::ExprPtr> defaults,
        const std::vector<pie::expr::ExprPtr>& args,
        std::vector<std::pair<size_t, std::vector<value::Value>>> expand_at,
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


        const size_t slots         = P - has_variadic; // non-variadic params
        const size_t variadic_size = has_variadic and args_size > slots ? args_size - slots : 0;
        const size_t k             = args_size - variadic_size; // non-variadic params that get an arg
        const bool   variadic_uses_default =
            not currying and has_variadic and v >= F and variadic_size == 0 and k <= v;



        auto next = [
            this, &args,
            expand_at = std::move(expand_at),
            arg_index = size_t{}, curr = size_t{}, pack_index = size_t{}
        ] (const bool syntax = false) mutable -> value::Value {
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
            return syntax ? value::Code{expr} : std::visit(*this, expr->variant()).value;
        };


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
                if (syntax) value = value::Code{expr};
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
        std::vector<expr::ExprPtr> args,
        std::vector<std::pair<size_t, std::vector<value::Value>>> expand_at,
        const size_t args_size
    );




    ValueType closureCall(const expr::Call *call, expr::Closure func, std::vector<pie::expr::ExprPtr> args);




    // since all variables are always alive, it there is no need to capture variables...for now at least
    void captureEnvForReturnedClosure(ClosureLike auto& c) {
        size_t found{};

        for (size_t i{}; i < env.size(); ++i)
            if (env[i]->tag == value::EnvTag::FUNC) found = i;

        for (; found < env.size(); ++found) {
            c.returnCapture(env[found]->env);
        }
    }



    void captureEnvForPassedClosure(ClosureLike auto& c) {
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
    );



    value::Value constructClass(const expr::Call *call, type::TypePtr);


    value::Value constructEnumVariant(const expr::Call *call, type::TypePtr);


    value::Value constructorCall(const expr::Call *call, type::TypePtr);



    ValueType operator()(const expr::Closure *c);



    ValueType evalBlock(const std::vector<expr::ExprPtr>& lines);

    ValueType operator()(const expr::Block *block);


    ValueType operator()(const expr::Fix *fix);


    [[nodiscard]] bool isBuiltin(const std::string_view func) const;



    std::vector<value::Value> expandArgs(const std::vector<expr::ExprPtr>& args);



    // the gate into the META operators!
    value::Value evaluateBuiltin(
        const expr::Call *call,
        std::vector<expr::ExprPtr> args,
        std::vector<std::pair<std::string, expr::ExprPtr>> named_args,
        value::BuiltinFunction func
    );


    value::Value builtinPrint(std::vector<expr::ExprPtr> args, NamedArgs named_args);

    value::Value builtinConcat(std::vector<expr::ExprPtr> args);

    value::Value defer(const expr::Call *call, std::vector<expr::ExprPtr> args);



    #if not WEB_PIE
    value::Value ffiCall(
        const expr::Call *call,
        std::vector<expr::ExprPtr> args
    );
    #endif


    ValueType pieCall(const expr::Closure& func);


    std::string stringify(const value::Value& value, const size_t indent = {}, const bool show_hidden = false);

    void print(const value::Value& value, const bool new_line = true, const bool show_hidden = false);


    type::TypePtr validateType(const type::TypePtr& type);


    type::TypePtr validateValueType(const value::Value& value);



    type::TypePtr typeOf(const value::Value& value);


    type::TypePtr declType(const expr::StringID& name) const;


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


    void scope(const value::EnvTag tag = value::EnvTag::NONE);
    void unscope();


    value::Value addVar(
        const std::string& name,
        const size_t ID,
        const value::ValuePtr& v,
        const type::TypePtr& t = type::builtins::Any(),
        NameSpace* space = nullptr
    );


    bool isRef(const size_t ID) const;


    std::optional<ValueType> dynamicLookup(const std::string& name) const;


    std::optional<ValueType> localLookup(const size_t ID) const;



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



    bool changeVar(const size_t ID, const value::Value& v);

    // std::optional<std::pair<value::Value, type::TypePtr>> globalLookup(const std::string& name) const {
    //     if (env[0].first.contains(name)) {
    //         const auto& [value_ptr, type_ptr] = env[0].first.at(name);
    //         return {{*value_ptr, type_ptr}};
    //     }

    //     return {};
    // }


    void removeVar(const size_t ID);


    static value::Environment envStackToEnvMap(const std::vector<std::pair<value::Environment, value::EnvTag>>& env);



    void printEnv(const value::Environment& e) noexcept;



    void addBuiltinGlobals(const size_t ID);

};


} // namespace interp
} // namespace pie

#undef LAZY

