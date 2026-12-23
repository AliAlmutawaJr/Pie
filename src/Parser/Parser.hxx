#pragma once

#include <cstdio>
#include <new>
#include <optional>
#include <print>
#include <filesystem>
#include <memory>
#include <source_location>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <deque>
#include <algorithm>
#include <iterator>
#include <ranges>
#include <cassert>


#include "../Diagnostic/Exceptions.hxx"
#include "../Lex/Token.hxx"
#include "../Lex/Lexer.hxx"
#include "../Expr/Expr.hxx"
#include "../Parser/Precedence.hxx"
#include "../Utils/utils.hxx"
#include "../Analysis/ExprContains.hxx"
#include "Declarations.hxx"
#include "Diagnostic/Sources.hxx"
#include "Type/Type.hxx"




namespace pie {

inline namespace parse {


struct NameSpace {
    std::string name;
    Operators prefix_ops;
    Operators ops;

    std::unordered_map<std::string, std::shared_ptr<NameSpace>> children;
};

struct Env {
    std::unordered_set<std::string> vars;
    Operators prefix_op_env;
    Operators op_env;

    std::unordered_map<std::string, std::shared_ptr<NameSpace>> spaces;
};



static std::string stringify(const std::vector<std::string>& spaces) {
    if (spaces.size() == 1) return spaces[0];

    std::string s = spaces[0];
    for (const auto& space : spaces | std::views::drop(1))
        s += "::" + space;

    return s;
}



class Parser {
    enum class Context {
        NONE,
        FOLLOWED_BY_ASSIGNMENT,
        MAP,
        CALL,
        TUPLE,
        FOLLOWED_BY_COLON,
        PACK,
        // LOOP_VAR,
    };

    enum class EnvTag {
        SCOPE,
        SPACE,
    };

    const std::filesystem::path root;


    token::Tokens tokens;
    typename token::Tokens::iterator iterator_beginning;
    typename token::Tokens::iterator token_iterator;
    size_t tokens_size{};
    // deque instead of vector for pop_front
    std::deque<token::Token> red; // past tense of read lol



    std::vector<std::pair<Env, EnvTag>> env;


    std::unordered_map<std::string, std::shared_ptr<NameSpace>> global_spaces;
    std::vector<NameSpace*> current_space;


    bool in_syntax{};
    std::vector<std::shared_ptr<expr::Hole>> holes;


    util::SourceSpan last_span{}; 

public:

    Parser(
        token::Tokens t,
        std::filesystem::path r = ".",
        Operators prefix_ops = {},
        Operators ops = {}
    ) noexcept
    : root{r.remove_filename()}         ,
      tokens{std::move(t)}              ,
      iterator_beginning{tokens.begin()},
      token_iterator{iterator_beginning},
      tokens_size{tokens.size()}        ,
      env(1)
    {
        env.front().first.prefix_op_env = std::move(prefix_ops);
        env.front().first.op_env        = std::move(ops);
    }


    explicit Parser(std::filesystem::path r) noexcept
    : root{r.remove_filename()}, env(1)
    {}


    [[nodiscard]] bool atEnd(const size_t offset = 0) noexcept {
        // return check(token::TokenKind::END, offset);
        const auto distance = std::distance(iterator_beginning, token_iterator);
        return distance + offset >= tokens_size or std::next(token_iterator, offset)->kind == token::TokenKind::END;

        // // offsat?
        // const auto offsetted = std::next(token_iterator, offset);
        // return offsetted == tokens.end() or offsetted->kind == token::TokenKind::END;
    }


    void resetTokens(token::Tokens t) {
        tokens = std::move(t);
        iterator_beginning = tokens.begin();
        token_iterator = iterator_beginning;
        tokens_size = tokens.size();
        red.clear();
    }

    std::vector<expr::ExprPtr> parse() {
        std::vector<expr::ExprPtr> expressions;

        while (not atEnd()) {
            const auto first = lookAhead().span;
            expressions.push_back(parseExpr());
            expressions.back()->span = {{first.span.first, last_span.span.second}, first.file};

            if (not match(token::TokenKind::SEMI)) {
                const auto t = lookAhead();
                if (t.kind == token::TokenKind::NAME) {
                    std::string msg = "Operator '" + t.text + "' not found!";

                    // most operators are 1 or 2 chars long
                    if (t.text.length() > 2) msg += " Did you, perhaps, forget a ';' on the previous line?";
                    util::error<except::OperatorError>(t.span, msg); //  + '\n' + expressions.back()->stringify()
                }
                util::expected(token::TokenKind::SEMI, t);
            }
        }


        return expressions;
    }


    template <bool PARSE_TYPE = true, Context CTX = Context::NONE>
    expr::ExprPtr parseExpr(const int precedence = 0) {

        expr::ExprPtr left = prefix<PARSE_TYPE, CTX>(consume());

        while (precedence < getPrecedence()) {
            if constexpr (not PARSE_TYPE or CTX == Context::MAP) if (check(token::TokenKind::COLON)) break;
            if constexpr (CTX == Context::FOLLOWED_BY_ASSIGNMENT) if (check(token::TokenKind::ASSIGN)) break;
            // // both context's need to parse comma separated lists
            // if constexpr (CTX == Context::CALL)
            //     if (check(token::TokenKind::COMMA)) break;

            left = infix<CTX>(std::move(left), consume());
        }

        return left;
    }


    template <bool PARSE_TYPE = true, Context CTX = Context::NONE>
    expr::ExprPtr prefix(token::Token token) {
        switch (token.kind) {
            using enum token::TokenKind;

            case FLOAT  :
            case INT    : return std::make_shared<expr::Num   >(std::move(token).text, std::move(token).span);
            case BOOL   : return std::make_shared<expr::Bool  >(token.text == "true" ? true : false, std::move(token).span);
            case STRING : return std::make_shared<expr::String>(std::move(token).text, std::move(token).span);
            case FSTRING: return fstring(std::move(token));


            case NAME:
                // `\name` is valid, but "\" on its own is not
                if (in_syntax) {
                    if (token.text == expr::HOLE_PREFIX) {
                        // `\...`
                        if (match(ELLIPSIS)) {
                            expr::ExprPtr bound;

                            // `\...{1 + 2}`
                            if (match(L_BRACE)) {

                                const auto holes_size = holes.size();
                                bound = parseExpr();
                                consume(R_BRACE);

                                if (holes.size() != holes_size) util::error(token.span, "A hole can't be inside another hole!");
                            }
                            // `\...args`
                            else if (check(NAME)) {
                                auto name_token = consume();
                                bound = std::make_shared<expr::Name>(std::move(name_token).text, std::move(name_token).span);
                            }
                            else util::error(token.span, "A hole pack needs a name!");

                            auto hole = std::make_shared<expr::Hole>(std::move(bound), true, std::move(token).span);
                            holes.push_back(hole);
                            return hole;
                        }

                        // `\{2 + 3}`
                        else if (match(L_BRACE)) {

                            const auto holes_size = holes.size();
                            auto bound = parseExpr();
                            consume(R_BRACE);

                            if (holes.size() != holes_size) util::error(token.span, "A hole can't be inside another hole!");


                            auto hole = std::make_shared<expr::Hole>(std::move(bound), false, std::move(token).span);
                            holes.push_back(hole);
                            return hole;
                        }

                        util::error(token.span, "Cannot have a lone `$` inside syntax literals!");
                    }

                    if (token.text.starts_with(std::string{expr::HOLE_PREFIX} + std::string{expr::HOLE_PREFIX})) {
                        // change the name so that it get's made into a expr::Name without the extra prefix
                        token.text = token.text.substr(expr::HOLE_PREFIX.size());
                        // explicitly doesn't return
                        // [[fallthrough]]; // is this even allowed? lmao
                    }
                    else if (token.text.starts_with(expr::HOLE_PREFIX)) {
                        auto name = std::make_shared<expr::Name>(token.text.substr(expr::HOLE_PREFIX.size()), token.span);
                        auto hole = std::make_shared<expr::Hole>(std::move(name), false, std::move(token).span);
                        holes.push_back(hole);
                        return hole;
                    }
                }


                if (prefixOpsContain(token.text)) return parsePrefixOperator(std::move(token));

                if constexpr (not PARSE_TYPE) return std::make_shared<expr::Name>(std::move(token).text, std::move(token).span);
                return name(std::move(token));

            case CLASS: return klass();
            case UNION: return onion();
            case ENUM : return enumeration();
            case MATCH: return match();
            case LOOP : return loop ();

            case BREAK: 
                // if (check(SEMI)) return std::make_shared<expr::Break>();
                return std::make_shared<expr::Break>(parseExpr());

            case CONTINUE:
                // if (check(SEMI))
                return std::make_shared<expr::Continue>();
                // return std::make_shared<expr::Continue>(parseExpr());

            case IMPORT   : return import_directive(std::move(token)); // not calling the method "import" in case I update to C++ modules
            case NAMESPACE: return nameSpace();
            case USE      :
                if (match(NAMESPACE)) return useSpace();
                if (
                    check(PREFIX) or
                    check(INFIX ) or
                    check(SUFFIX) or
                    check(EXFIX ) or
                    check(MIXFIX)
                )
                    return useFix(consume().kind);

                return use();

            // global namespace
            case SCOPE_RESOLVE: {
                constexpr auto GLOBAL_ACCESS = true;

                if (match(L_BRACE)) {
                    util::Deferred _{[this] { consume(R_BRACE); }};

                    return std::make_shared<expr::SpaceAccess>(GLOBAL_ACCESS, std::vector<std::string>{}, parseExpr());
                }

                return namespaceAccess<GLOBAL_ACCESS>(consume(NAME).text);
            }

            case COLON: return std::make_shared<expr::Type>(parseType());

            case MIXFIX:
            case PREFIX:
            case INFIX :
            case SUFFIX:
            case EXFIX :
                if (match(SCOPE_RESOLVE)) return opref(std::move(token));

                return fixOperator(std::move(token));

            // block (scope) or list literal or map literal
            case L_BRACE : return LBrace();

            // either a grouping or a closure - (or a closure type)
            case L_PAREN : return LParen<CTX>(std::move(token));

            case BACKTICK: return backticks(); 


            default:
                // log();
                util::error<except::SyntaxError>(token.span, "Couldn't parse \"" + token.text + "\"!");
        }
    }


    template <Context CTX = Context::NONE>
    expr::ExprPtr infix(expr::ExprPtr left, token::Token token) {
        switch (token.kind) {
            using enum token::TokenKind;

            case NAME: return infixName(std::move(left), std::move(token));

            case DOT: {
                expr::ExprPtr accessee;

                if (match(L_BRACE)) {
                    accessee = parseExpr();
                    consume(R_BRACE);
                }
                else accessee = parseExpr(prec::HIGH_VALUE);

                // maybe this could change and i can allow object.1 + 2. :). Just a thought
                // auto accessee_ptr = dynamic_cast<expr::Name*>(accessee.get());
                // if (not accessee_ptr) util::error<except::SyntaxError>("Can only follow a '.' with a name: " + accessee->stringify());

                return std::make_shared<expr::Access>(std::move(left), std::move(accessee));
            }


            case CASCADE: return cascade(std::move(left), std::move(token).span);

            case COLON: {
                auto type = parseType();
                if (not match(ASSIGN)) util::error();

                return std::make_shared<expr::Assignment>(
                    std::move(left),
                    std::move(type),
                    parseExpr(prec::ASSIGNMENT_VALUE - 1)
                );
            };


            case SCOPE_RESOLVE: {
                constexpr bool NOT_GLOBAL_ACCESS = false;

                auto accessee_ptr = dynamic_cast<expr::Name*>(left.get());
                if (not accessee_ptr) util::error<except::SyntaxError>("Scope resolution operator '::' applied on non-name: " + left->stringify());

                return namespaceAccess<NOT_GLOBAL_ACCESS>(accessee_ptr->name);
            }

            case WALRUS: {
                // if (not dynamic_cast<expr::Name*>(left.get()))
                //     util::error<except::SyntaxError>("Only proper names may appear on the LHS of the walrus operator `:=`: " + left->stringify());

                return std::make_shared<expr::InferredAssignment>(
                    std::move(left)->stringify(),
                    parseExpr(prec::ASSIGNMENT_VALUE - 1)
                );
            }


            case ASSIGN:
                if constexpr (CTX == Context::FOLLOWED_BY_ASSIGNMENT) return left;
                if constexpr (CTX == Context::PACK) return left;

                if (auto fix = analysis::exprContains<expr::Fix>(left)) {
                    // env.back().insert(fix->stringify());
                    env.back().first.vars.insert(fix->stringify());
                    unAddOp(fix);
                }

                if (auto s = expr::is<expr::Syntax>(left.get())) {
                    constexpr auto SYNTAX = true;
                    return std::make_shared<expr::Assignment>(
                        std::move(s)->expr,
                        type::builtins::_(),
                        parseExpr(prec::ASSIGNMENT_VALUE - 1),
                        SYNTAX
                    );
                }

                return std::make_shared<expr::Assignment>(
                    std::move(left),
                    type::builtins::_(),
                    parseExpr(prec::ASSIGNMENT_VALUE - 1)
                );


            case L_PAREN: return call(std::move(left));

            case ELLIPSIS:
                if (CTX == Context::CALL or CTX == Context::TUPLE) return left; // in expansion
                [[fallthrough]];


            default: util::error<except::SyntaxError>("Couldn't parse \"" + token.text + "\"!!");
        }
    }


    template <bool ALLOW_VARIADIC = true>
    type::TypePtr parseType() {
        using enum token::TokenKind;

        if (match(ELLIPSIS)) {
            if constexpr (not ALLOW_VARIADIC) util::error<except::SyntaxError>("Can't have a variadic of a variadic type!");

            if (check(COMMA) or check(R_PAREN) or check(ASSIGN))
                return std::make_shared<type::Variadic>(type::builtins::Any());

            return std::make_shared<type::Variadic>(parseType<false>());
        }



        // either a function type or a tuple
        if (check(L_PAREN)) {
            if (check(R_PAREN, 1)) { // nullary function or unit 
                consume(L_PAREN);
                consume(R_PAREN);

                if (match(THIN_ARROW)) {
                    return std::make_shared<type::Func>(
                        std::vector<type::TypePtr>{}, // ps
                        std::vector<type::TypePtr>{}, // pos
                        std::vector<type::TypePtr>{}, //kw
                        parseType()
                    );
                }

                return type::Unit();
            }



            bool seen_comma = false;
            const bool func_type = [this, &seen_comma] {
                size_t i = 1; // skip the L_PAREN check above
                for (size_t depth{}; not (depth == 0 and check(R_PAREN, i)); ++i) {
                    if      (check(L_PAREN, i) or check(L_BRACE, i)) ++depth;
                    else if (check(R_PAREN, i) or check(R_BRACE, i)) --depth;
                    else if (depth == 0 and check(COMMA, i)) seen_comma = true;
                }
                ++i;

                return check(THIN_ARROW, i); // ( ... ) ->
            }();


            if (func_type) {
                consume(L_PAREN);

                // POS vs BOTH vs KW, same as closure()
                enum class Phase { NONE, ONE, TWO, } phase {};

                std::vector<type::TypePtr> vec1;
                std::vector<type::TypePtr> vec2;
                std::vector<type::TypePtr> vec3;

                // each entry's name, "" if it had none. only kept for keyword-only
                std::vector<std::string> names_1;
                std::vector<std::string> names_2;
                std::vector<std::string> names_3;

                std::vector<type::TypePtr>* current = &vec1;
                std::vector<std::string>* current_names = &names_1;

                // check for preceeding semis
                if (match(SEMI)) { phase = Phase::ONE; current = &vec2; current_names = &names_2; }
                if (match(SEMI)) { phase = Phase::TWO; current = &vec3; current_names = &names_3; }

                do {

                    const bool has_name = [this] {
                        for (size_t depth{}, i{}; not (depth == 0 and check(R_PAREN, i)); ++i) {
                            if      (check(L_PAREN, i) or check(L_BRACE, i)) ++depth;
                            else if (check(R_PAREN, i) or check(R_BRACE, i)) --depth;
                            else if (depth == 0 and (check(COMMA, i) or check(SEMI, i))) return false;
                            else if (depth == 0 and check(COLON, i)) return true;
                        }

                        return false;
                    }();

                    std::string name;
                    if (has_name) {
                        if (check(L_BRACE)) {
                            name = expr::unpack::stringifyPattern(parseUnpackmentPattern<Context::FOLLOWED_BY_COLON>().get());
                        }
                        else {
                            constexpr bool DONT_PARSE_TYPE = false; // stop at the colon
                            name = parseExpr<DONT_PARSE_TYPE, Context::FOLLOWED_BY_COLON>()->stringify();
                        }

                        consume(COLON);
                    }

                    current->push_back(parseType());
                    current_names->push_back(std::move(name));


                    if (match(COMMA)) continue;

                    if (match(SEMI)) {
                        do {
                            switch (phase) {
                                case Phase::NONE: phase = Phase::ONE; current = &vec2; current_names = &names_2; break;
                                case Phase::ONE : phase = Phase::TWO; current = &vec3; current_names = &names_3; break;
                                case Phase::TWO : util::error(lookAhead().span, "Can't have more than 2 `;` in a function type");
                            }
                        }
                        while (match(SEMI));

                        if (match(R_PAREN)) break;
                        continue;
                    }

                    if (match(R_PAREN)) break;

                    util::error(consume().span, "Missing separator!");
                } while (true);


                // keyword-only entries need a name: they can only be passed by one
                // (before the reorder below, keyword-only is vec2 in phase ONE, and vec3 in phase TWO)
                if (phase != Phase::NONE) {
                    const auto& kw_named = phase == Phase::ONE ? names_2 : names_3;
                    if (std::ranges::any_of(kw_named, [](const std::string& s) { return s.empty(); })) {
                        // todo: make this span the whole zone
                        util::error(lookAhead().span, "Keyword-only parameters in a function type need a name, like `(; b: Bool) -> Any`");
                    }
                }


                consume(THIN_ARROW);
                auto ret = parseType();

                switch (phase) {
                    case Phase::NONE: // all of it was "either"
                        return std::make_shared<type::Func>(
                            std::move(vec1),
                            std::move(vec2),
                            std::move(vec3),
                            std::move(ret)
                        );

                    case Phase::ONE:  // positional-only ; keyword-only
                        return std::make_shared<type::Func>(
                            std::move(vec3),
                            std::move(vec1),
                            std::move(vec2),
                            std::move(ret),
                            std::move(names_2)
                        );

                    case Phase::TWO:  // positional-only ; either ; keyword-only
                        return std::make_shared<type::Func>(
                            std::move(vec2),
                            std::move(vec1),
                            std::move(vec3),
                            std::move(ret),
                            std::move(names_3)
                        );
                }
            }

            // tuple
            if (seen_comma) {
                consume(L_PAREN);

                std::vector<type::TypePtr> types;
                do {
                    types.push_back(parseType());

                    if (match(R_PAREN)) break;

                    consume(COMMA);
                } while (not match(R_PAREN));

                return type::TupleOf(std::move(types));
            }


            // just a grouping at this point, which means it's an expression
            return std::make_shared<type::Expr>(parseExpr());
        }


        if (match(L_BRACE)) { // list or map type
            auto snapshot = checkpoint();

            try {
                constexpr auto NO_VARIADICS = false;

                auto type1 = parseType<NO_VARIADICS>();
                if (match(R_BRACE)) return std::make_shared<type::List>(std::move(type1));

                consume(COLON);
                auto type2 = parseType<NO_VARIADICS>();
                consume(R_BRACE);

                return std::make_shared<type::Map>(std::move(type1), std::move(type2));
            }
            catch (...) {
                // just a normal list/map expression
                restore(std::move(snapshot));

                constexpr auto DONT_PARSE_UNPACKMENT = false;
                return std::make_shared<type::Expr>(LBrace<DONT_PARSE_UNPACKMENT>());
            }
        }


        if (check(NAME)) { // checking for builtin types..this is a quick hack I think
            if (match("Int"   )) return type::builtins::Int   ();
            if (match("Double")) return type::builtins::Double();
            if (match("Bool"  )) return type::builtins::Bool  ();
            if (match("String")) return type::builtins::String();
            if (match("Any"   )) return type::builtins::Any   ();
            if (match("Syntax")) return type::builtins::Syntax();
            if (match("Type"  )) return type::builtins::Type  ();
        }

        // or an expression
        return std::make_shared<type::Expr>(parseExpr<false>(prec::ASSIGNMENT_VALUE)); // stop at the assignment
    }


    expr::ExprPtr fstring(token::Token token) {
        auto t = token;

        std::vector<std::pair<size_t, expr::ExprPtr>> inners;

        auto snapshot = checkpoint();

        for (auto& [ind, tokens] : token.fstring_tokens) {

            tokens.emplace_back(token::TokenKind::SEMI, ";"  );
            tokens.emplace_back(token::TokenKind::END , "EOF");
            resetTokens(std::move(tokens));

            try {
                inners.emplace_back(ind, parseExpr());
            }
            catch (const std::bad_alloc&) { throw; } // to avoid catching malloc's error
            catch (...) {
                util::error(t.span, "Invalid FString: " + token::stringify(t));
            }

            if (not atEnd()) util::error(t.span, "Invalid FString: " + token::stringify(t));
        }

        restore(std::move(snapshot));

        return std::make_shared<expr::FString>(token.text, std::move(inners));
    }


    void unAddOp(const expr::Fix* fix) {
        switch (fix->type()) {
            using enum token::TokenKind;

            case PREFIX:
                env.back().first.prefix_op_env.erase(fix->name);
                return;

            case INFIX :
            case SUFFIX:
                env.back().first.op_env.erase(fix->name);
                return;


            case EXFIX: { // name1 x name2
                auto exfix = dynamic_cast<const expr::Exfix*>(fix);
                if (not exfix) util::error();

                env.back().first.op_env.erase(exfix->name);
                env.back().first.op_env.erase(exfix->name2);
                return;
            }

            case MIXFIX: {
                auto op = dynamic_cast<const expr::Operator*>(fix);
                if (not op) util::error();

                env.back().first.op_env.erase(op->name);
                for (const auto& name : op->rest)
                    env.back().first.op_env.erase(name);
                return;
            }

            default: util::error();
        }
    }


    expr::ExprPtr cascade(expr::ExprPtr expr, util::SourceSpan sp) {
        using enum token::TokenKind;

        std::vector<expr::ExprPtr> cascaders;

        do {
            // cascaders.push_back(parseExpr(prec::CASCADE_VALUE));

            auto cascader = parseExpr(prec::CASCADE_VALUE);

            if (match(ASSIGN))
                cascader = std::make_shared<expr::Assignment>(
                    std::move(cascader), type::builtins::Any(), parseExpr(prec::CASCADE_VALUE)
                );

            cascaders.push_back(std::move(cascader));

        } while (match(CASCADE));

        auto name = std::make_shared<expr::Name>("__tmp", sp);
        std::vector<expr::ExprPtr> cas = {
            std::make_shared<expr::Assignment>(
                name, type::builtins::Any(), std::move(expr)
            )
        };

        // const so I don't move anymore
        for (const auto& cascader : cascaders) {
            if (auto n = dynamic_cast<expr::Name*>(cascader.get())) {
                cas.push_back(std::make_shared<expr::Access>(name, cascader));
            }
            else if (auto c = dynamic_cast<expr::Call*>(cascader.get())){
                if (not dynamic_cast<expr::Name*>(c->func.get()))
                    util::error<except::SyntaxError>("Can only Cascade Access a name: " + c->stringify());

                c->func = std::make_shared<expr::Access>(name, c->func);
                cas.push_back(std::move(cascader));
            }
            else if (auto a = dynamic_cast<expr::Assignment*>(cascader.get())) {
                if (not dynamic_cast<expr::Name*>(a->lhs.get()))
                    util::error<except::SyntaxError>("Can only Cascade Access a name: " + a->lhs->stringify());

                a->lhs = std::make_shared<expr::Access>(name, a->lhs);
                cas.push_back(std::move(cascader));
            }
            else util::error<except::SyntaxError>("Cannot Cascade Access a non-name: " + cascader->stringify());
        }

        cas.push_back(name);

        return std::make_shared<expr::Cascade>(std::move(cas));
    }



    expr::ExprPtr match() {
        using enum token::TokenKind;

        auto expr = parseExpr();

        consume(L_BRACE);

        std::vector<expr::Match::Case> cases;
        size_t so_far{};

        do {
            // constexpr auto OR = "|";
            // constexpr auto IF = "&";
            constexpr auto EMPTY_COND = nullptr;
            constexpr auto EMPTY_BODY = nullptr;

            // std::vector<std::unique_ptr<expr::Match::Case::Pattern>> patterns;
            expr::unpack::Patterns patterns;
            std::vector<expr::ExprPtr> guards;

            do {
                cases.push_back({
                    // parseMatchPattern(),
                    check(BACKTICK) ? syntaxPattern() : parseUnpackmentPattern(),
                    match(COMMA) ? parseExpr() : EMPTY_COND,
                    EMPTY_BODY
                });

            } while (false /* match(OR) */); // disallowing multiple cases for now


            consume(FAT_ARROW);

            auto body = parseExpr();

            for (auto& kase : cases | std::views::drop(so_far)) {
                kase.body = body; ++so_far;
            }

            consume(SEMI);
        }
        while (not match(R_BRACE));

        return std::make_shared<expr::Match>(std::move(expr), std::move(cases));
    }


    expr::ExprPtr klass() {
        using enum token::TokenKind;

        consume(L_BRACE);

        std::vector<std::tuple<expr::Name, type::TypePtr, expr::ExprPtr>> fields;

        while (not match(R_BRACE)) {
            auto expr = parseExpr();
            consume(SEMI);

            auto ass = dynamic_cast<expr::Assignment*>(expr.get());
            if (not ass) util::error<except::SyntaxError>("Can only have assignments in class definition!");

            // const auto& n = dynamic_cast<const expr::Name*>(ass->lhs.get());
            // if (not n) error("Can only assign to names in class definition!");
            // auto name = *n; // copy so I can modify
;
            // Can't reassign variables in a class definition
            // This just means the type was not annotated. Default to "Any"
            // if (type::shouldReassign(type)) type = type::builtins::Any();


            // if (type::shouldReassign(ass->type))
            //     fields.push_back({expr::Name{ass->lhs->stringify()}, type::builtins::Any(), std::move(ass)->rhs});
            // else
                fields.push_back({expr::Name{ass->lhs->stringify(), ass->lhs->span}, std::move(ass)->type , std::move(ass)->rhs});
        }

        return std::make_shared<expr::Class>(std::move(fields));
    }


    expr::ExprPtr onion() {
        using enum token::TokenKind;

        consume(L_BRACE);

        std::vector<type::TypePtr> types;

        while (not match(R_BRACE)) {
            types.push_back(parseType());

            if (match(ELLIPSIS)) {
                types.back() = std::make_shared<type::Expr>(
                    std::make_shared<expr::Expansion>(
                        std::make_shared<expr::Type>(
                            std::move(types.back())
                        )
                    )
                );
            }

            consume(SEMI);
        }

        return std::make_shared<expr::Union>(std::move(types));
    }


    expr::ExprPtr enumeration() {
        using enum token::TokenKind;

        const auto parseVariant = [this] -> expr::Enum::Variant {
            std::string name = parseExpr()->stringify();

            if (match(L_BRACE)) {
                if (match(R_BRACE)) return {std::move(name), {}};

                std::vector<expr::Enum::Variant::Memebr> members;
                do {
                    std::string name;
                    if (check(COLON, 1)) {
                        name = consume(NAME).text;
                        consume(COLON);
                    }

                    members.emplace_back(std::move(name), parseType());
                } while (match(COMMA));

                consume(R_BRACE);
                return {std::move(name), std::move(members)};
            }

            return {std::move(name), {}};
        };


        consume(L_BRACE);


        if (match(R_BRACE)) return std::make_shared<expr::Enum>(std::vector<expr::Enum::Variant>{});


        std::vector<expr::Enum::Variant> variants;

        for (variants.push_back(parseVariant()); match(COMMA); variants.push_back(parseVariant()));

        if (match(COMMA)) {
            consume(R_BRACE);
            return std::make_shared<expr::Enum>(std::move(variants));
        }

        if (match(R_BRACE)) {
            return std::make_shared<expr::Enum>(std::move(variants));
        }


        consume(SEMI);

        std::vector<std::tuple<expr::Name, type::TypePtr, expr::ExprPtr>> members;


        while (not match(R_BRACE)) {
            auto expr = parseExpr();
            consume(SEMI);

            auto ass = dynamic_cast<expr::Assignment*>(expr.get());
            if (not ass) util::error<except::SyntaxError>("Can only have assignments in enum definition!");

            members.push_back({expr::Name{ass->lhs->stringify(), ass->lhs->span}, std::move(ass)->type , std::move(ass)->rhs});
        }


        return std::make_shared<expr::Enum>(std::move(variants), std::move(members));
    }



    void addNamespaces(
        std::unordered_map<std::string, std::shared_ptr<NameSpace>>& spaces,
        const std::unordered_map<std::string, std::shared_ptr<NameSpace>>& new_spaces
    ) {
        for (const auto& [new_space_name, new_space] : new_spaces) {
            if (spaces.contains(new_space_name)) {
                for (const auto& [name, op] : spaces[new_space_name]->prefix_ops) {
                    spaces[new_space_name]->prefix_ops[name] = op;
                }

                for (const auto& [name, op] : spaces[new_space_name]->ops) {
                    spaces[new_space_name]->ops[name] = op;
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
                    for (const auto& [name, id] : new_space->children[new_space_name]->prefix_ops) {
                        current_space.back()->prefix_ops[name] = id;
                    }

                    for (const auto& [name, id] : new_space->children[new_space_name]->ops) {
                        current_space.back()->ops[name] = id;
                    }
                }
                else {
                    current_space.back()->children[new_space_name] = new_space;
                }
            }
        }
    }


    expr::ExprPtr import_directive(token::Token token) {
        using enum token::TokenKind;


        std::filesystem::path path;
        while (not check(SEMI)) {
            if (check(NAME)) {
                auto name = consume().text;
                if (name.contains('/')) util::error(token.span, "Import directive path cannot include '/': " + token.text);

                // path.append(std::move(name));
                path /= std::move(name);
            }
            else if (match(SCOPE_RESOLVE)) {
                if (path.empty()) path /= "/";
            }
            else if (match(CASCADE)) {
                // this case is currently impossible
                // it gets interpreted as a comment :))))))
                // FUCK
                path /= "..";
            }
        }
        // std::clog << "path is: " << path << std::endl;

        // Zen of Pie!
        if (path == "self") return std::make_shared<expr::Import>("self");


        if (not path.has_filename()) util::error(token.span, "Import directive does not have a file name: " + token.text);


        path.replace_extension(".pie");

        if (not path.is_absolute()) { // check the std libs
            std::filesystem::path pie_root = util::getPiePath().parent_path();

            if (auto std_path = pie_root / "std" / path; std::filesystem::exists(std_path)) {
                path = std::move(std_path);
            }
            else if (auto rel_path = root / path; std::filesystem::exists(rel_path)) {
                path = std::move(rel_path);
            }
        }


        const auto src = util::readFile(path);
        util::sources.insert({path, src});

        const token::Tokens tokens = lex::lex(src, true, path);
        if (tokens.empty()) util::error("Can't import an empty file!");

        Parser p{std::move(tokens), path};
        p.parse();

        addNamespaces(global_spaces, p.global_spaces);


        // path.replace_extension(".pie");
        return std::make_shared<expr::Import>(std::move(path));
    }



    expr::ExprPtr nameSpace() {
        using enum token::TokenKind;

        std::string name = consume(NAME).text;

        enterNamespace(name);

        consume(L_BRACE);

        std::vector<expr::ExprPtr> space;

        while (not match(R_BRACE)) {
            space.push_back(parseExpr());
            consume(SEMI);
        }


        current_space.back()->prefix_ops = std::move(env.back()).first.prefix_op_env;
        current_space.back()->       ops = std::move(env.back()).first.       op_env;


        exitNamespace();

        return std::make_shared<expr::Namespace>(std::move(name), std::move(space));
    }


    template <bool GLOBAL_ACCESS>
    expr::ExprPtr namespaceAccess(std::string first) {
        using enum token::TokenKind;

        std::vector<std::string> spaces;
        spaces.push_back(std::move(first)); // not initialized with std::init_list bc it can't be moved from

        if constexpr (not GLOBAL_ACCESS) {
            if (match(L_BRACE)) {
                scope();
                pullOperators(findSpace(spaces));
                util::Deferred _{[this] { consume(R_BRACE); unscope(); }};

                return std::make_shared<expr::SpaceAccess>(GLOBAL_ACCESS, std::move(spaces), parseExpr());
            }

            spaces.push_back(consume(NAME).text);
        }


        while (match(SCOPE_RESOLVE)) {
            if (match(L_BRACE)) {
                scope();
                pullOperators(findSpace(spaces));
                util::Deferred _{[this] { consume(R_BRACE); unscope(); }};

                return std::make_shared<expr::SpaceAccess>(GLOBAL_ACCESS, std::move(spaces), parseExpr());
            }

            spaces.push_back(consume(NAME).text);
        }

        std::string name = std::move(spaces).back();
        spaces.pop_back();

        return std::make_shared<expr::SpaceAccess>(GLOBAL_ACCESS, std::move(spaces), std::make_shared<expr::Name>(std::move(name)));
    }


    expr::ExprPtr use() {
        using enum token::TokenKind;

        const bool global_access = match(SCOPE_RESOLVE);

        std::vector<std::string> spaces = {consume(NAME).text, };

        if (not match(SCOPE_RESOLVE))
            util::error<except::SyntaxError>("single name after `use` directive not allowed: `use " + spaces[0] + '`');


        bool pull_ops = true;
        while (pull_ops) {
            if (match(L_BRACE)) {
                scope();
                pullOperators(findSpace(spaces));
                util::Deferred _{[this] { consume(R_BRACE); unscope(); }};

                return std::make_shared<expr::Use>(global_access, std::move(spaces), parseExpr());
            }

            if (not check(NAME)) break;

            spaces.push_back(consume(NAME).text);
            pull_ops = match(SCOPE_RESOLVE);
        }


        if (pull_ops) {
            const auto space = findSpace(spaces, global_access);

            for (const auto& [op_name, op] : space->ops) {
                env.back().first.op_env[op_name] = op->clone();
            }

            for (const auto& [op_name, op] : space->prefix_ops) {
                env.back().first.prefix_op_env[op_name] = op->clone();
            }


            return std::make_shared<expr::UseFix>(global_access, std::move(spaces));
        }


        std::string name = std::move(spaces).back();
        spaces.pop_back();

        return std::make_shared<expr::Use>(global_access, std::move(spaces), std::make_shared<expr::Name>(std::move(name)));
    }


    void pullOperators(const NameSpace *space) {
        for (const auto& [op_name, op] : space->ops) {
            env.back().first.op_env[op_name] = op->clone();
        }
        for (const auto& [op_name, op] : space->prefix_ops) {
            env.back().first.prefix_op_env[op_name] = op->clone();
        }
    }

    expr::ExprPtr useSpace() {
        using enum token::TokenKind;
        const bool global_access = match(SCOPE_RESOLVE);
        bool pull_ops;

        std::vector<std::string> spaces;
        do {
            spaces.push_back(consume(NAME).text);
            pull_ops = match(SCOPE_RESOLVE);
        } while (pull_ops and check(NAME));


        if (pull_ops) pullOperators(findSpace(spaces, global_access));


        return std::make_shared<expr::UseSpace>(global_access, std::move(spaces), pull_ops);
    }


    // use infix a; .: error
    expr::ExprPtr useFix(const token::TokenKind kind) {
        using enum token::TokenKind;
        const bool global_access = match(SCOPE_RESOLVE);

        std::vector<std::string> spaces = {consume(NAME).text, };

        if (not match(SCOPE_RESOLVE))
            util::error<except::SyntaxError>("single name after `use` directive not allowed: `use " + spaces[0] + '`');


        bool pull_ops = true;
        while (pull_ops and check(NAME)) {
            spaces.push_back(consume(NAME).text);
            pull_ops = match(SCOPE_RESOLVE);
        }


        std::string name;
        if (not pull_ops) {
            name = std::move(spaces).back();
            spaces.pop_back();
        }

        const auto& ns = findSpace(spaces);

        switch (kind) {
            case PREFIX:
                for (const auto& [op_name, op] : ns->prefix_ops)
                    if (
                        kind == PREFIX and
                        (name.empty() or op_name == name)
                    )
                        env.back().first.prefix_op_env[op_name] = op;
                break;

            case INFIX:
                for (const auto& [op_name, op] : ns->ops)
                    if (
                        kind == INFIX and
                        (name.empty() or op_name == name)
                    )
                        env.back().first.op_env[op_name] = op;
            break;

            case SUFFIX:
                for (const auto& [op_name, op] : ns->ops)
                    if (
                        kind == SUFFIX and
                        (name.empty() or op_name == name)
                    )
                        env.back().first.op_env[op_name] = op;
                break;

            case EXFIX:
                for (const auto& [op_name, op] : ns->prefix_ops)
                    if (
                        kind == EXFIX and
                        (name.empty() or op_name == name)
                    ) {
                        auto exfix = dynamic_cast<const expr::Exfix*>(op.get());

                        env.back().first.prefix_op_env[exfix->name ] = op;
                        env.back().first.op_env       [exfix->name2] = op;
                    }
                break;

            case MIXFIX:
                for (const auto& [op_name, op] : ns->prefix_ops)
                    if (
                        kind == MIXFIX and
                        (name.empty() or op_name == name)
                    ) {
                        auto mixfix = dynamic_cast<const expr::Operator*>(op.get());

                        env.back().first.prefix_op_env[mixfix->name] = op;
                        for (const auto& sub_name : mixfix->rest) {
                            env.back().first.op_env[sub_name] = op;
                        }
                    }

                for (const auto& [op_name, op] : ns->ops)
                    if (
                        kind == MIXFIX and
                        (name.empty() or op_name == name)
                    ) {
                        auto mixfix = dynamic_cast<const expr::Operator*>(op.get());

                        if (op->isPrefix())
                            env.back().first.prefix_op_env[mixfix->name] = op;
                        else
                            env.back().first.op_env       [mixfix->name] = op;

                        for (const auto& sub_name : mixfix->rest) {
                            env.back().first.op_env[sub_name] = op;
                        }
                    }
                break;

            case NONE:
                // name will always be empty if no filter is specified!
                for (const auto& [op_name, op] : ns->prefix_ops)
                    env.back().first.prefix_op_env[op_name] = op;

                for (const auto& [op_name, op] : ns->ops)
                    env.back().first.op_env[op_name] = op;

                break;

            default: util::error();
        }


        return std::make_shared<expr::UseFix>(global_access, std::move(spaces), kind, std::move(name));
    }


    // '(' already consumed
    std::vector<expr::ExprPtr> parseCommaList() {
        std::vector<expr::ExprPtr> exprs;

        if (match(token::TokenKind::R_PAREN)) return exprs;

        do exprs.push_back(parseExpr()); while(match(token::TokenKind::COMMA));

        consume(token::TokenKind::R_PAREN);

        return exprs;
    }

// case 1: (... + args)                 right  unary
// case 2: (... + args + init)          right binary

// case 3: (args + ...)                 left   unary
// case 4: (args + ... +  sep )         left   unary separated
// case 5: (sep  + ... +  args)         right  unary separated
// case 6: (sep  + ... +  args + init)  right binary separated

// case 7: (init + args + ...)          left binary
// case 8: (init + args + ... + sep)    left binary separated

    // left paren already consumed
    expr::ExprPtr parseFoldExpr() {
        using enum token::TokenKind;

        // right folds (unseparated)
        if (match(ELLIPSIS)) return foldCase1And2();

        constexpr auto l2r = true;
        constexpr auto r2l = false;

        auto pack = parseExpr(prec::AS_VALUE);


        std::string op = consume().text;
        if (not opsContain(op)         ) util::error<except::OperatorError>("Folding over unknown ""operator: " + op);
        if (findOp(op)->type() != INFIX) util::error<except::OperatorError>("Folding over non-infix operator: " + op);


        if (match(ELLIPSIS)) {
            // left unary fold (unseparated) | case 3
            if (match(R_PAREN))  return std::make_shared<expr::UnaryFold>(std::move(pack), std::move(op), l2r);


            std::string op2 = consume(NAME).text;

            auto rhs = parseExpr(prec::HIGH_VALUE);

            // separated unary  | cases 4 and 5
            if (match(R_PAREN))
                return std::make_shared<expr::SeparatedUnaryFold>(std::move(pack), std::move(rhs), std::move(op), std::move(op2));

            consume(op);

            // right binary separated fold | case 6
            auto separator = std::move(pack);
            pack = std::move(rhs);
            auto init = parseExpr(prec::HIGH_VALUE);

            consume(R_PAREN);
            return std::make_shared<expr::BinaryFold>(std::move(pack), std::move(init), std::move(op), r2l, std::move(separator));
        }


        // binary fold
        // pack was in fact not a pack, but init
        auto init = std::move(pack);
        pack = parseExpr(prec::HIGH_VALUE);

        consume(op);

        consume(ELLIPSIS);

        expr::ExprPtr seperator{};

        // populating the sep for case 8
        if (match(op)) seperator = parseExpr(prec::HIGH_VALUE);

        consume(R_PAREN);

        // case 7 and 8
        return std::make_shared<expr::BinaryFold>(std::move(pack), std::move(init), std::move(op), l2r, std::move(seperator));
    }


    expr::ExprPtr foldCase1And2() {
        using enum token::TokenKind;

        constexpr auto is_left_to_right = false;

        std::string op = consume().text;
        if (not opsContain(op)         ) util::error<except::OperatorError>("Folding over unknown operator: " + op);
        if (findOp(op)->type() != INFIX) util::error<except::OperatorError>("Folding over non-infix operator: " + op);

        auto pack = parseExpr(prec::HIGH_VALUE);

        // unary fold | case 1
        if (match(R_PAREN)) return std::make_shared<expr::UnaryFold>(std::move(pack), std::move(op), is_left_to_right);

        // binary fold | case 2
        consume(op);
        auto init = parseExpr(prec::HIGH_VALUE);
        consume(R_PAREN);

        return std::make_shared<expr::BinaryFold>(std::move(pack), std::move(init), std::move(op), is_left_to_right);
    }


    expr::ExprPtr loop() {
        using enum token::TokenKind;

        expr::unpack::PatternPtr loop_var;

        const bool has_var = [this] {
            using enum token::TokenKind;

            for (size_t i{}; /* not atEnd(i) */; ++i) {
                if (check(COLON  , i)) return true;
                if (check(SEMI   , i)) return false;
                if (check(R_BRACE, i)) return false;
                if (check(R_PAREN, i)) return false;


                for (ssize_t balance = check(L_BRACE, i); balance; ) {
                    balance += check(L_BRACE, ++i);
                    balance -= check(R_BRACE, i);
                }

                for (ssize_t balance = check(L_PAREN, i); balance; ) {
                    balance += check(L_PAREN, ++i);
                    balance -= check(R_PAREN, i);
                }
            }
        }();

        // indicates a loop variable
        if (has_var) {
            loop_var = parseUnpackmentPattern<Context::FOLLOWED_BY_COLON>();
            consume(COLON);
        }


        // non-expr patterns MUST have loop kind to destructure!
        if (loop_var and not dynamic_cast<expr::unpack::Expr*>(loop_var.get())) {
            auto kind = parseExpr();
            auto body = parseExpr();

            return std::make_shared<expr::Loop>(
                std::move(body    ),
                std::move(loop_var),
                std::move(kind    ),
                match(FAT_ARROW) ? parseExpr() : nullptr
            );
        }


        auto kind_or_body = parseExpr();

        if (match(FAT_ARROW)) {
            // `kind_or_body` was actually the body, but this time with an else
            return std::make_shared<expr::Loop>(
                std::move(kind_or_body),
                std::move(loop_var),
                nullptr,
                parseExpr()
            );
        }


        auto snapshot = checkpoint();
        try {
            // test to see if there is one more expression (for the body)
            auto body = parseExpr();
            return std::make_shared<expr::Loop>(
                std::move(body),
                std::move(loop_var),
                std::move(kind_or_body),
                match(FAT_ARROW) ? parseExpr() : nullptr // don't forget to check for an else branch
            );
        }
        catch (const std::runtime_error     &) { }
        catch (const except::SyntaxError    &) { }
        // catch (const except::UnexpectedToken&) { }

        restore(std::move(snapshot));

        // no more expression. `kind_or_body` was itself the body
        return std::make_shared<expr::Loop>(
            std::move(kind_or_body),
            std::move(loop_var),
            nullptr,
            match(FAT_ARROW) ? parseExpr() : nullptr
        );
    }




    void fill(
        std::vector<expr::Closure::Param>& params,
        std::vector<type::TypePtr>& types,
        std::vector<expr::ExprPtr>& defaults,
        std::optional<size_t>& variadic_index,
        const size_t& i,
        const token::Token& token
    ) {
        using enum token::TokenKind;

        constexpr auto DONT_PARSE_TYPE = false;

        if (match(ELLIPSIS)) {

            if (not variadic_index)
                variadic_index = i - 1; // it guranteed to be at least 1 here
            else
                util::error<except::SyntaxError>(token.span, "Cannot have more than 1 variadic parameter in a closure!");
        }


        // check for unpackments first.
        if (check(L_BRACE)) {
            params.emplace_back(parseUnpackmentPattern<Context::FOLLOWED_BY_COLON>());

            if (match(COLON))
                types.push_back(parseType());
            else if (i - 1 == variadic_index) // not `Any`, but `_` in case `Any` was assigned to
                types.push_back(type::VariadicOf(type::builtins::_()));
            else
                types.push_back(type::builtins::_());



            if (match(ASSIGN))
                defaults.push_back(parseExpr());
            else defaults.push_back(nullptr);
            return;
        }
        // if not an unpackment, do the usual thing



        auto param = parseExpr<DONT_PARSE_TYPE>(prec::ASSIGNMENT_VALUE);
        if (auto s = expr::is<expr::Syntax>(param.get())) {
            // todo: remove this check in the future
            if (std::ranges::any_of(defaults, [](const expr::ExprPtr& e) { return e != nullptr; }))
                util::error("Syntax parameter's can't come after defaulted parameters!");

            params.push_back(expr::Closure::RegularParam{s->expr, true});
            types.push_back(type::builtins::Syntax());
            defaults.push_back(nullptr);
        }
        else {
            params.push_back(expr::Closure::RegularParam{param});

            if (match(COLON))
                types.push_back(parseType());
            else if (i - 1 == variadic_index) // not `Any`, but `_` in case `Any` was assigned to
                types.push_back(type::VariadicOf(type::builtins::_()));
            else
                types.push_back(type::builtins::_());


            if (match(ASSIGN))
                defaults.push_back(parseExpr());
            else defaults.push_back(nullptr);
            // else if (not defaults.empty())
            //     util::error(token.span, "All default values must be at the end of the parameter list");
        }
    }



    expr::ExprPtr closure(token::Token token) {
        using enum token::TokenKind;

        // POS vs BOTH vs KW
        enum class Phase { NONE, ONE, TWO, } phase {};


        std::vector<expr::Closure::Param> vec1;
        std::vector<expr::Closure::Param> vec2;
        std::vector<expr::Closure::Param> vec3;

        std::vector<type::TypePtr> types_1;
        std::vector<type::TypePtr> types_2;
        std::vector<type::TypePtr> types_3;

        std::vector<expr::ExprPtr> defaults_1;
        std::vector<expr::ExprPtr> defaults_2;
        std::vector<expr::ExprPtr> defaults_3;

        std::optional<size_t> variadic_index;


        std::vector<expr::Closure::Param>* current_params = &vec1;
        std::vector<type::TypePtr>* current_types = &types_1;
        std::vector<expr::ExprPtr>* current_defaults = &defaults_1;

        if (not match(R_PAREN)) {
            size_t i {};

            // check for preceeding semis
            if (match(SEMI)) {
                phase = Phase::ONE;
                current_params = &vec2;
                current_types = &types_2;
                current_defaults = &defaults_2;
            }

            if (match(SEMI)) {
                phase = Phase::TWO;
                current_params = &vec3;
                current_types = &types_3;
                current_defaults = &defaults_3;
            }

            do {
                ++i;

                fill(
                    *current_params,
                    *current_types,
                    *current_defaults,
                    variadic_index,
                    i,
                    token
                );


                if (match(COMMA)) continue;

                if (match(SEMI)) {
                    do {
                        switch (phase) {
                            using enum Phase;
                            case NONE: phase = ONE;
                                current_params = &vec2;
                                current_types = &types_2;
                                current_defaults = &defaults_2;
                                break;

                            case  ONE: phase = TWO;
                                current_params = &vec3;
                                current_types = &types_3;
                                current_defaults = &defaults_3;
                                break;

                            case  TWO: util::error(token.span, "Can't have more than 2 `;` in an parameter list");
                        }
                    }
                    while (match(SEMI));

                    if (match(R_PAREN)) break;
                    continue;
                }

                if (match(R_PAREN)) break;

                util::error(consume().span, "Missing separator!");
            } while (true);

            // consume(R_PAREN);
        }

        {
            bool seen{};
            for (const auto& def : defaults_1) {
                if (def) seen = true;
                else if (seen) util::error(token.span, "All default values must appear at the end!");
            }

            if (phase == Phase::TWO) for (const auto& def : defaults_2) {
                if (def) seen = true;
                else if (seen) util::error(token.span, "All default values must appear at the end!");
            }
        }


        type::TypePtr return_type = match(COLON) ? parseType() : type::builtins::_();

        consume(FAT_ARROW);

        std::shared_ptr<expr::Closure> func;


        // keyword-only checks. before the reorder below, keyword-only is vec2 in phase ONE, and vec3 in phase TWO
        if (phase != Phase::NONE) {
            const auto& kw_params   = phase == Phase::ONE ? vec2       : vec3;
            const auto& kw_defaults = phase == Phase::ONE ? defaults_2 : defaults_3;
            const size_t kw_start   = phase == Phase::ONE ? vec1.size() : vec1.size() + vec2.size();

            if (variadic_index and *variadic_index >= kw_start)
                util::error(token.span, "A variadic parameter can't be keyword-only!");

            for (const auto& [param, def] : std::views::zip(kw_params, kw_defaults))
                if (std::holds_alternative<expr::unpack::PatternPtr>(param) and not def)
                    util::error(token.span, "A keyword-only unpackment needs a default value, since it can't be passed by name!");
        }


        switch (phase) {
            case Phase::NONE:
            func = std::make_shared<expr::Closure>(
                std::move(vec1),
                std::move(vec2),
                std::move(vec3),
                type::Func{
                    std::move(types_1),
                    std::move(types_2),
                    std::move(types_3),
                    std::move(return_type),
                },
                std::move(variadic_index),
                std::move(defaults_1),
                std::move(defaults_2),
                std::move(defaults_3),
                closureBody()
            );
            break;

            case Phase::ONE :
            func = std::make_shared<expr::Closure>(
                std::move(vec3), // should be empty anyway
                std::move(vec1),
                std::move(vec2),
                type::Func{
                    std::move(types_3),
                    std::move(types_1),
                    std::move(types_2),
                    std::move(return_type),
                },
                std::move(variadic_index),
                std::move(defaults_3),
                std::move(defaults_1),
                std::move(defaults_2),
                closureBody()
            );
            break;

            case Phase::TWO :
            func = std::make_shared<expr::Closure>(
                std::move(vec2),
                std::move(vec1),
                std::move(vec3),
                type::Func{
                    std::move(types_2),
                    std::move(types_1),
                    std::move(types_3),
                    std::move(return_type),
                },
                std::move(variadic_index),
                std::move(defaults_2),
                std::move(defaults_1),
                std::move(defaults_3),
                closureBody()
            );
            break;
        }


        for (const auto& param : func->kw_params)
            func->type.kw_names.push_back(
                std::holds_alternative<expr::Closure::RegularParam>(param)
                    ? get<expr::Closure::RegularParam>(param).expr->stringify()
                    : "" // a pattern has none (it always has a default, so nothing asks for it)
            );

        return func;
    }




    expr::ExprPtr closureBody() {
        scope();
        expr::ExprPtr body;
        if (match(token::TokenKind::L_BRACE)) {
            if (isScope()) body = handleScope();
            else {
                unconsume();
                body = parseExpr();
            }
        }
        else body = parseExpr();
        unscope();

        return body;
    }


    expr::ExprPtr call(expr::ExprPtr left) {
        using enum token::TokenKind;

        std::vector<std::pair<std::string, expr::ExprPtr>> named_args;
        std::vector<expr::ExprPtr> args;

        if (not match(R_PAREN)) { // while not closing the paren for the call

            do {
                constexpr auto PARSE_TYPE = true;
                auto arg = parseExpr<PARSE_TYPE, Context::CALL>(prec::ASSIGNMENT_VALUE);

                if (match(ASSIGN)) {
                    auto expr = parseExpr();
                    if (match(ELLIPSIS)) util::error<except::SyntaxError>("Cannot expand pack in named argument: " + expr->stringify());


                    // if (not type::shouldReassign(ass->type)) util::error<except::SyntaxError>("Can't have type annotation for named arguments: " + ass->stringify());

                    // const auto name = arg->stringify();
                    // if (std::ranges::find_if(named_args, [&name] (auto&& a) { return a.first == name; }) != named_args.end())
                    //     util::error("Named parameter '" + name + "' passed more than once");

                    // named_args[std::move(name)] = std::move(expr);
                    // named_args.insert({std::move(name), std::move(expr)});
                    named_args.emplace_back(arg->stringify(), std::move(expr));
                }
                else if (match(ELLIPSIS)) {
                    arg = std::make_shared<expr::Expansion>(std::move(arg));

                    if (match(ELLIPSIS))
                        util::error<except::SyntaxError>("Cannot expand arguments more than once..for now :)");
                    // while(match(ELLIPSIS)) // allows back to back expansions (args... ...);
                    //     arg = std::make_shared<expr::Expansion>(std::move(arg));


                    args.emplace_back(std::move(arg));
                }
                else args.emplace_back(std::move(arg));
            }
            while (match(COMMA));

            consume(R_PAREN);
        }

        return std::make_shared<expr::Call>(std::move(left), std::move(named_args), std::move(args));
    }


    expr::ExprPtr handleScope() {
        using enum token::TokenKind;

        scope();

        std::vector<expr::ExprPtr> exprs;
        while(not match(R_BRACE)) {
            exprs.push_back(parseExpr());
            consume(SEMI);
        }

        unscope();

        return std::make_shared<expr::Block>(std::move(exprs));
    }


    expr::ExprPtr list() {
        using enum token::TokenKind;

        std::vector<expr::ExprPtr> exprs = { parseExpr(), };

        if (match(ELLIPSIS)) {
            exprs[0] = std::make_shared<expr::Expansion>(std::move(exprs[0]));
        }


        // // the `and` check allows for trailing commas..I hope
        while (match(COMMA) /* and not check(R_BRACE) */ ) {
            exprs.push_back(parseExpr());

            if (match(ELLIPSIS)) {
                exprs.back() = std::make_shared<expr::Expansion>(std::move(exprs.back()));
            }
        }


        consume(R_BRACE);
        return std::make_shared<expr::List>(std::move(exprs));
    }


    expr::ExprPtr map() {
        using enum token::TokenKind;

        auto key = parseExpr<false, Context::MAP>();
        consume(COLON);
        std::vector<std::pair<expr::ExprPtr, expr::ExprPtr>> exprs = { {std::move(key), parseExpr(), }, };
        // std::unordered_map<expr::ExprPtr, expr::ExprPtr> exprs = { {parseExpr<false>(), parseExpr(), }, };

        while (match(COMMA)) {
            key = parseExpr<false, Context::MAP>();
            consume(COLON);
            exprs.push_back({ std::move(key), parseExpr(), });

            // auto key = parseExpr<false>();
            // exprs[std::move(key)] = parseExpr();
            // exprs.insert_or_assign(std::move(key), parseExpr());?
        }

        consume(R_BRACE);

        return std::make_shared<expr::Map>(std::move(exprs));
    }



    expr::ExprPtr comprehension() {
        using enum token::TokenKind;

        consume(LOOP);

        expr::unpack::PatternPtr loop_var;

        const bool has_var = [this] {
            using enum token::TokenKind;

            for (size_t i{}; /* not atEnd(i) */; ++i) {
                if (check(COLON  , i)) return true;
                if (check(SEMI   , i)) return false;
                if (check(R_BRACE, i)) return false;
                if (check(R_PAREN, i)) return false;


                for (ssize_t balance = check(L_BRACE, i); balance; ) {
                    balance += check(L_BRACE, ++i);
                    balance -= check(R_BRACE, i);
                }

                for (ssize_t balance = check(L_PAREN, i); balance; ) {
                    balance += check(L_PAREN, ++i);
                    balance -= check(R_PAREN, i);
                }
            }
        }();

        // indicates a loop variable
        if (has_var) {
            loop_var = parseUnpackmentPattern<Context::FOLLOWED_BY_COLON>();
            consume(COLON);
        }


        // non-expr patterns MUST have loop kind to destructure!
        if (loop_var and not dynamic_cast<expr::unpack::Expr*>(loop_var.get())) {
            auto kind = parseExpr();

            expr::ExprPtr guard = match(COMMA) ? parseExpr() : nullptr;

            consume(FAT_ARROW);

            // try to parse as a map comprehension!
            auto snapshot = checkpoint();
            try {
                auto body1 = parseExpr<false, Context::MAP>();
                consume(COLON);
                auto body2 = parseExpr();

                consume(R_BRACE);

                return std::make_shared<expr::MapComp>(
                    std::move(body1   ),
                    std::move(body2   ),
                    std::move(loop_var),
                    std::move(kind    ),
                    std::move(guard   )
                );
            }
            catch (const std::runtime_error     &) { }
            catch (const except::SyntaxError    &) { }
            // catch (const except::UnexpectedToken&) { }

            restore(std::move(snapshot));

            auto body = parseExpr();

            consume(R_BRACE);

            return std::make_shared<expr::ListComp>(
                std::move(body    ),
                std::move(loop_var),
                std::move(kind    ),
                std::move(guard   )
            );
        }


        // body after the `=>`. No kind.
        if (match(FAT_ARROW)) {

            // try to parse as a map comprehension!
            auto snapshot = checkpoint();
            try {
                auto body1 = parseExpr<false, Context::MAP>();
                consume(COLON);
                auto body2 = parseExpr();

                consume(R_BRACE);

                return std::make_shared<expr::MapComp>(
                    std::move(body1   ),
                    std::move(body2   ),
                    std::move(loop_var)
                );
            }
            catch (const std::runtime_error     &) { }
            catch (const except::SyntaxError    &) { }
            // catch (const except::UnexpectedToken&) { }

            restore(std::move(snapshot));

            auto body = parseExpr();

            consume(R_BRACE);

            return std::make_shared<expr::ListComp>(
                std::move(body    ),
                std::move(loop_var)
            );
        }



        if (match(COMMA)) {
            auto guard = parseExpr();
            consume(FAT_ARROW);

            // try to parse as a map comprehension!
            auto snapshot = checkpoint();
            try {
                auto body1 = parseExpr<false, Context::MAP>();
                consume(COLON);
                auto body2 = parseExpr();

                consume(R_BRACE);

                return std::make_shared<expr::MapComp>(
                    std::move(body1   ),
                    std::move(body2   ),
                    std::move(loop_var),
                    nullptr,
                    std::move(guard   )
                );
            }
            catch (const std::runtime_error     &) { }
            catch (const except::SyntaxError    &) { }
            // catch (const except::UnexpectedToken&) { }

            restore(std::move(snapshot));

            auto body = parseExpr();

            consume(R_BRACE);

            return std::make_shared<expr::ListComp>(
                std::move(body    ),
                std::move(loop_var),
                nullptr,
                std::move(guard   )
            );
        }



        // loop variable is a regular expression
        // loop could still have a kind:
        auto kind = parseExpr();
        expr::ExprPtr guard = match(COMMA) ? parseExpr() : nullptr;
        consume(FAT_ARROW);

        // try to parse as a map comprehension!
        auto snapshot = checkpoint();
        try {
            auto body1 = parseExpr<false, Context::MAP>();
            consume(COLON);
            auto body2 = parseExpr();

            consume(R_BRACE);

            return std::make_shared<expr::MapComp>(
                std::move(body1   ),
                std::move(body2   ),
                std::move(loop_var),
                std::move(kind    ),
                std::move(guard   )
            );
        }
        catch (const std::runtime_error     &) { }
        catch (const except::SyntaxError    &) { }
        catch (const except::UnexpectedToken&) { }
        catch (...) { }


        restore(std::move(snapshot));

        auto body = parseExpr();

        consume(R_BRACE);

        return std::make_shared<expr::ListComp>(
            std::move(body    ),
            std::move(loop_var),
            std::move(kind    ),
            std::move(guard   )
        );
    }


    template <Context CTX = Context::NONE>
    expr::unpack::PatternPtr parseUnpackmentPattern() {
        using enum token::TokenKind;
        using Expr = expr::unpack::Expr;
        using List = expr::unpack::List;
        using Pack = expr::unpack::Pack;
        // using Map  = expr::unpack::Map ;

        using Patterns = expr::unpack::Patterns;


        constexpr auto PARSE_TYPE = true;
        if (match(L_BRACE)) { // either list pattern ~or map pattern~

            Patterns patterns;

            if (match(R_BRACE)) goto then; // return std::make_unique<List>(std::move(patterns));


            do patterns.push_back(parseUnpackmentPattern<Context::FOLLOWED_BY_ASSIGNMENT>()); while(match(COMMA));

            consume(R_BRACE);

            then:
            type::TypePtr type  = nullptr;
            expr::ExprPtr value = nullptr;

            if constexpr (CTX != Context::FOLLOWED_BY_COLON) {
                if (match(COLON )) type  = parseType();
            }
            if constexpr (CTX == Context::FOLLOWED_BY_ASSIGNMENT) {
                if (match(ASSIGN)) value = parseExpr();
            }

            return std::make_unique<List>(std::move(patterns), std::move(type), std::move(value));
        }
        else if (match(ELLIPSIS)) { // pack
            if constexpr (CTX == Context::MAP) util::error<except::SyntaxError>("Cannot have pack patterns inside map unpackments!");

            if (check(COMMA) or check(R_BRACE))
                return std::make_unique<Pack>();

            if (match(ELLIPSIS))
                util::error<except::SyntaxError>("Can't introduce a pack of packs directly!");

            return std::make_unique<Pack>(parseUnpackmentPattern<CTX>());
        }
        else { // name pattern
            bool dotted = match(DOT);
            expr::ExprPtr name {};
            expr::ExprPtr value{};
            type::TypePtr type {};


            // dotted means there MUST be a name
            if (dotted or (not check(COLON) and not check(ASSIGN))) {
                name = parseExpr<not PARSE_TYPE, Context::FOLLOWED_BY_ASSIGNMENT>();
            }

            if constexpr (CTX != Context::FOLLOWED_BY_COLON) {
                if (match(COLON )) type = parseType();
            }

            // if constexpr (CTX == Context::MATCH)
            if (match(ASSIGN)) value = parseExpr();


            // I _could_ check for if all parts are null
            // _but_ it would make for an interesting way to discard members!
            // later: actually, the check is not needed since if there's only a comma
            // `name = parseExpr<...>()` will catch it since `,` is not an operator

            return std::make_unique<Expr>(dotted, std::move(name), std::move(type), std::move(value));
        }
    }


    expr::unpack::PatternPtr syntaxPattern() {
        using enum token::TokenKind;

        consume(BACKTICK);

        in_syntax = true;
        holes.clear();

        auto syn = parseExpr();
        consume(BACKTICK);

        in_syntax = false;

        return std::make_shared<expr::unpack::Syntax>(std::move(syn), std::move(holes));
    }


    expr::ExprPtr unpackment() {
        using enum token::TokenKind;

        unconsume(); // unconsume the L_RBACE token so paseUnpackmentPattern works correctly
        auto pattern = parseUnpackmentPattern();


        if (not check(ASSIGN) and not check(WALRUS) and not check(COLON))
            util::error<except::SyntaxError>("Unpackment can only be used on the LHS of an assignment: " + expr::unpack::stringifyPattern(pattern.get()));


        if (match(WALRUS)) {
            return std::make_shared<expr::InferredUnpackment>(
                std::move(pattern),
                parseExpr()
            );
        }
        else {

            auto type = match(COLON) ? parseType() : type::builtins::_();

            return std::make_shared<expr::Unpackment>(
                std::move(pattern),
                std::move(type),
                (consume(ASSIGN), parseExpr())
            );
        }
    }


    bool isScope() {
        using enum token::TokenKind;

        for (size_t i{}; /* not atEnd(i) */; ++i) {
            if (check(SEMI   , i)) return true;

            if (check(R_BRACE, i)) return false;
            if (check(R_PAREN, i)) return false;


            for (ssize_t balance = check(L_BRACE, i); balance; ) {
                balance += check(L_BRACE, ++i);
                balance -= check(R_BRACE, i);
            }

            for (ssize_t balance = check(L_PAREN, i); balance; ) {
                balance += check(L_PAREN, ++i);
                balance -= check(R_PAREN, i);
            }
        }
    }


    bool isUnpackment() {
        using enum token::TokenKind;

        for (size_t i{}; /* not atEnd() */ ; ++i) {
            if (check(R_BRACE, i)) {
                if (
                    check(ASSIGN, i+1) or
                    check(WALRUS, i+1) or
                    check(COLON , i+1) // type annotation
                ) return true;

                return false;
            }


            for (ssize_t balance = check(L_BRACE, i); balance;) {
                balance += check(L_BRACE, ++i);
                balance -= check(R_BRACE, i);
            }

            for (ssize_t balance = check(L_PAREN, i); balance;) {
                balance += check(L_PAREN, ++i);
                balance -= check(R_PAREN, i);
            }
        }
    }


    bool isMap() {
        using enum token::TokenKind;

        for (size_t i{}; /* not atEnd(i) */ ; ++i) {
            // if you find a colon first, then
            // it could be a map {x: y};
            // OR it could be a declaration {x: y = 1;};
            // must find an assignment to make sure...

            // { (name1: Int = name3): name4 }
            // { name1: Int = name3 }
            if (check(COLON, i)) {
                for (size_t a = i + 1; /* not atEnd(a) */; ++a) {
                    // onto next element, it's a map
                    if (check(COMMA  , a)) return true;

                    // closed the map, it's a map
                    if (check(R_BRACE, a)) return true;

                    // this time the colon indicates a declaration {n1: n2: n3 = 4};
                    // this does NOT indicate a qualified name (namespace accesss)
                    // since 2 colons back to back are tokenized as TokenKind::SPACE_RESOLVE
                    if (check(COLON  , a)) return true;

                    // proly a declaration, it's a scope..i think :c
                    if (check(SEMI   , a)) return false;


                    for (ssize_t balance = check(L_BRACE, a); balance;) {
                        balance += check(L_BRACE, ++a);
                        balance -= check(R_BRACE, a);
                    }

                    for (ssize_t balance = check(L_PAREN, a); balance;) {
                        balance += check(L_PAREN, ++a);
                        balance -= check(R_PAREN, a);
                    }
                }
            }

            if (check(COMMA  , i)) return false; // if you find a comma first, it's a list {1, 2};
            if (check(R_BRACE, i)) return false; // finding a `}` before finding `:` means it's a list with potentially one element
            if (check(SEMI   , i)) return false; // finding a `;` means it's a scope, and that was the end of an expression...

            for (ssize_t balance = check(L_BRACE, i); balance;) {
                balance += check(L_BRACE, ++i);
                balance -= check(R_BRACE, i);
            }

            for (ssize_t balance = check(L_PAREN, i); balance;) {
                balance += check(L_PAREN, ++i);
                balance -= check(R_PAREN, i);
            }
        }

        return false; // argubaly, should be `error()`
    }



    // pre: consume(L_BRACE);

    template <bool PARSE_UNPACKMENT = true>
    expr::ExprPtr LBrace() {
        using enum token::TokenKind;

        // empty map `{:}`
        if (check(COLON) and check(R_BRACE, 1)) {
            consume(COLON  );
            consume(R_BRACE);
            return std::make_shared<expr::Map>();
        }


        if constexpr (PARSE_UNPACKMENT) if (isUnpackment()) return unpackment();

        // empty list `{}`
        if (match(R_BRACE)) return std::make_shared<expr::List>();

        // if there is at least one top-level semicolon, it's a scope!
        if (isScope()     ) return handleScope();



        const auto funcs = {
            &Parser::comprehension,
            &Parser::map,
            &Parser::list,
        };


        for (const auto& func : funcs) {
            // puts("func!");
            auto snapshot = checkpoint();
            try {
                return (this->*func)();
            }
            catch (const std::runtime_error     &) { }
            catch (const except::SyntaxError    &) { }
            catch (const except::UnexpectedToken&) { }
            // catch (...) {
            //     throw; // throw last error 
            // }

            restore(std::move(snapshot));
        }

        // std::unreachable();


        util::error("Ambiguous open braces!");
    }


    template <Context CTX>
    expr::ExprPtr LParen(token::Token token) {
        using enum token::TokenKind;

        if (match(R_PAREN)) { // nullary closure or unit
            if (match(COLON)) {
                auto return_type = parseType();

                consume(FAT_ARROW);
                return std::make_shared<expr::Closure>(
                    std::vector<expr::Closure::Param>{}, // ps
                    std::vector<expr::Closure::Param>{}, // pos
                    std::vector<expr::Closure::Param>{}, // kw
                    type::Func{
                        {}, // ps
                        {}, // pos
                        {}, // kw
                        std::move(return_type)
                    },
                    std::optional<size_t>{},      // variadic index
                    std::vector<expr::ExprPtr>{}, // default values
                    std::vector<expr::ExprPtr>{}, // pos default values
                    std::vector<expr::ExprPtr>{}, // kw default values
                    closureBody()
                );
            }

            if (match(FAT_ARROW)) { // a function
                return std::make_shared<expr::Closure>(
                    std::vector<expr::Closure::Param>{}, // ps
                    std::vector<expr::Closure::Param>{}, // pos
                    std::vector<expr::Closure::Param>{}, // kw
                    type::Func{
                        {}, // ps
                        {}, // pos
                        {}, // kw
                        type::builtins::_()
                    },
                    std::optional<size_t>{},      // variadic index
                    std::vector<expr::ExprPtr>{}, // default values
                    std::vector<expr::ExprPtr>{}, // pos default values
                    std::vector<expr::ExprPtr>{}, // kw default values
                    closureBody()
                );
            }

            if (match(THIN_ARROW)) { // a function type
                return std::make_shared<expr::Type>(
                    std::make_shared<type::Func>(
                        std::vector<type::TypePtr>{}, // ps
                        std::vector<type::TypePtr>{}, // pos
                        std::vector<type::TypePtr>{}, // kw
                        parseType()
                    )
                );
            }


            return std::make_shared<expr::Tuple>(); // unit
        }


        enum class FUNC { EXPR, TYPE, NOT, };
        const auto what = [this] {
            size_t i{};
            for (size_t depth{}; depth != 0  or not check(R_PAREN , i); ++i) {
                if      (check(L_PAREN, i) or check(L_BRACE, i)) ++depth;
                else if (check(R_PAREN, i) or check(R_BRACE, i)) --depth;
            }
            ++i;

             // ( ... ): OR ( ... ) =>
            if ((CTX != Context::MAP and check(COLON, i)) or check(FAT_ARROW, i))
                return FUNC::EXPR;

            if (check(THIN_ARROW, i)) return FUNC::TYPE;

            return FUNC::NOT;
        }();


        if (what == FUNC::EXPR) return closure(std::move(token));
        if (what == FUNC::TYPE) {
            // there are ways around not unconsuming, but this is the cleanest
            // and so far, it works, so we'll keep it till it gives us issues
            unconsume(); // unconsume the L_PAREN
            return std::make_shared<expr::Type>(parseType());
        }


        const bool fold_expr = [this] {
            for (size_t i{}, depth{}; not check(END, i); ++i) {
                if (check(L_PAREN, i) or check(L_BRACE, i)) {
                    ++depth;
                    continue;
                }

                if (check(R_PAREN, i) or check(R_BRACE, i)) {
                    if (depth == 0) return false;
                    --depth;
                    continue;
                }

                if (depth != 0) continue;

                if (check(COLON, i)) return false;
                if (check(ELLIPSIS, i)) {
                    if (i == 0) return true;

                    const auto before = lookAhead(i - 1).text;
                    if (opsContain(before) and findOp(before)->type() == INFIX) return true;
                }
            }

            return false;
        }();

        if (fold_expr) return parseFoldExpr();

        // auto exprs = parseCommaList();


        std::vector<expr::ExprPtr> exprs;

        exprs.push_back(parseExpr<true, Context::TUPLE>());
        if (match(ELLIPSIS)) exprs[0] = std::make_shared<expr::Expansion>(std::move(exprs)[0]);

        // tuple
        if (match(COMMA)) {
            if (match(R_PAREN)) return std::make_shared<expr::Tuple>(std::move(exprs));

            do {
                exprs.push_back(parseExpr<true, Context::TUPLE>());
                if (match(ELLIPSIS)) exprs.back() = std::make_shared<expr::Expansion>(std::move(exprs).back());

                if (match(R_PAREN)) break;

                consume(COMMA);
            } while(not match(R_PAREN));

            return std::make_shared<expr::Tuple>(std::move(exprs));
        }


        // should I allow this??
        if (expr::is<expr::Expansion>(exprs.front().get()))
            util::error<except::SyntaxError>(lookAhead().span, "An expansion in parentheses needs a comma to be a tuple!");

        // just a grouping!
        consume(R_PAREN);
        return exprs.front();
        // return std::make_shared<expr::Grouping>(std::move(exprs).front());
    }


    expr::ExprPtr backticks() {
        // holes in a syntax literal get filled in when it's evaluated: `\a + 1`.
        // nested in a code pattern or another literal, its holes belong to the outer one
        const bool outer = in_syntax;
        if (not outer) {
            in_syntax = true;
            holes.clear();
        }

        util::Deferred reset{[this, outer] { in_syntax = outer; }};

        auto syn = std::make_shared<expr::Syntax>(parseExpr());
        consume(token::TokenKind::BACKTICK);

        if (not outer) syn->holes = std::move(holes);

        if (auto fix = analysis::exprContains<expr::Fix>(syn->expr)) unAddOp(fix);


        return syn;
    }


    expr::ExprPtr name(token::Token token) {
        if (match(token::TokenKind::COLON)){ // exprs preceeded by `:` are parsed as type
            // consume(/* COLON */);
            auto type = parseType();


            consume(token::TokenKind::ASSIGN);

            return std::make_shared<expr::Assignment>(
                std::make_shared<expr::Name>(std::move(token).text, std::move(token).span),
                std::move(type),
                parseExpr()
            );
        }

        return std::make_shared<expr::Name>(std::move(token).text, std::move(token).span);
    }


    expr::ExprPtr infixName(expr::ExprPtr left, token::Token token) {
        if (opsContain(token.text)) {
            using enum token::TokenKind;

            switch (const auto& op = findOp(token.text); op->type()) {
                // case TokenKind::PREFIX:
                //     return std::make_shared<UnaryOp>(token, parseExpr(precFromToken(op->prec)));

                case INFIX: {
                    const auto prec = prec::calculate(op->high, op->low, consolidateOps());
                    return std::make_shared<expr::BinOp>(std::move(left), std::move(token).text, parseExpr(prec));
                }
                case SUFFIX:
                    return std::make_shared<expr::PostOp>(std::move(token).text, std::move(left));


                //* I can fix this. Check if the name is the first or not and error accordingly!
                case EXFIX: {
                    const auto& op = dynamic_cast<const expr::Exfix*>(findOp(token.text).get());
                    if (token.text != op->name2) util::error<except::OperatorError>(token.span, "Open exfix operator found where closing one was expected!");

                    return left;
                }


                // some other part of Operator. 
                case MIXFIX: {
                    const auto& op = dynamic_cast<const expr::Operator*>(findOp(token.text).get());

                    // // in the middle of parsing a OpCall. Do nothing.
                    // if (token.text != op->name)  return left;

                    if (token.text != op->name) util::error<except::OperatorError>(token.span, "Must start operator with `" + op->name + "` instead of `" + token.text + '`');
                    if (op->op_pos[0]) util::error<except::OperatorError>(token.span, "Operator '" + op->name + "' has to come before an expression!");
                    // if (op->op_pos[0]) util::error<except::OperatorError>("Operator '" + token.text + "' has to come before an expression!");


                    // if (op->isPrefix()) util::error<except::OperatorError>("Operator '" + op->name + " ...' has to come after a name!");
                    // if (op->begin_expr) error("Operator '" + op->name + " ...' has to come after a name!");


                    const int prec = prec::calculate(op->high, op->low, consolidateOps());

                    std::vector<expr::ExprPtr> exprs = {std::move(left)};


                    for (size_t i{}; const auto& is_op : op->op_pos | std::views::drop(2)) {
                        // match will consume the op
                        if (is_op) {
                            if (not match(op->rest[i++]))
                                util::error<except::OperatorError>("Expected '" + op->rest[i-1] + "', got '" + lookAhead().text + "'!");
                        }
                        else exprs.push_back(parseExpr(prec));
                    }


                    return std::make_shared<expr::OpCall>(op->name, op->rest, std::move(exprs), op->op_pos);
                }

                default: util::error<except::OperatorError>(token.span, "prefix operator used as [inf/suf]fix");
            }
        }

        return std::make_shared<expr::Name>(std::move(token).text, std::move(token).span);
    }


    expr::ExprPtr parsePrefixOperator(token::Token token) {
        switch (const auto& op = findPrefixOp(token.text); op->type()) {
            using enum token::TokenKind;

            case PREFIX: {
                const int prec = prec::calculate(op->high, op->low, consolidateOps());
                return std::make_shared<expr::UnaryOp>(std::move(token).text, parseExpr(prec));
            }

            case EXFIX: {
                auto op = dynamic_cast<const expr::Exfix*>(findPrefixOp(token.text).get());

                auto ret = std::make_shared<expr::CircumOp>(op->name, op->name2, parseExpr());

                if (not match(op->name2)) util::error<except::OperatorError>(token.span, "Exfix operator not closed!");

                return ret;
            }

            case MIXFIX: {
                auto op = dynamic_cast<const expr::Operator*>(findPrefixOp(token.text).get());
                if (not op->op_pos[0]) util::error<except::OperatorError>(token.span, "Operator '" + token.text + "' has to come after an expression!");

                const int prec = prec::calculate(op->high, op->low, consolidateOps());

                std::vector<expr::ExprPtr> exprs;
                for (size_t i{}; const auto& is_op : op->op_pos | std::views::drop(1)) {
                    // match will consume the op
                    if (is_op) {
                        if (not match(op->rest[i++]))
                            util::error<except::OperatorError>("Expected '" + op->rest[i-1] + "', got '" + lookAhead().text + "'!");
                    }
                    else exprs.push_back(parseExpr(prec));
                }

                return std::make_shared<expr::OpCall>(
                    op->name, op->rest, std::move(exprs), op->op_pos // op->begin_expr, op->end_expr
                );
            }

            default:
                // log();
                util::error<except::OperatorError>(token.span, "[in/suf]fix operator '" + token.text + "' used as [pre/ex]fix");
        }
    }



    void fixPrecedence(std::string& p) {
        if (p == "(") { // precedence is `()`
            consume(")");
            p += ')';
        }

        else if (p == "[") { // precedence is `[]`
            consume("]");
            p += ']';
        }
    }



    void checkOperator(const token::TokenKind kind, const std::string& name, const std::string& high, const std::string& low) {
        using enum token::TokenKind;

        // gotta dry out this part
        // plus, I don't like that I made "Fix" take a "ExprPtr" rather than closure but I'll leave it for now
        switch (kind) {
            case PREFIX:
                if (prefixOpsContain(name)) {
                    auto& op = findPrefixOp(name);

                    // op->funcs.push_back(std::move(func));

                    if (op->type() != PREFIX)
                        util::error<except::OperatorError>("Overload set for operator `" + name + "` must have the same operator type!");

                    if (op->high != high or op->low != low)
                        util::error<except::OperatorError>("Overloaded set of operator `" + name + "` must all have the same precedence!");
                }
                break;

            case INFIX:
            case SUFFIX:
                if (opsContain(name)) {
                    auto& op = findOp(name);

                    // op->funcs.push_back(std::move(func));

                    if (op->type() != kind)
                        util::error<except::OperatorError>("Overload set for operator `" + name + "` must have the same operator type!");

                    if (op->high != high or op->low != low)
                        util::error<except::OperatorError>("Overloaded set of operator `" + name + "` must all have the same precedence!");
                }
                break;

            default: util::error();
        }
    }



    auto createOprefBody(const token::Token& token) {
        using enum token::TokenKind;

        const auto& op = [this, &token] {
            const auto checkOp = [&token] (const std::shared_ptr<expr::Fix>& op) {
                if (op->type() != token.kind) util::error(token.span, "Referenced operator not the same as specified reference");
            };

            switch (token.kind) {
                case PREFIX: {
                    if (match(L_BRACE)) {
                        const auto& op = findPrefixOp(consume(/* NAME */).text);
                        consume(R_BRACE);
                        checkOp(op);
                        return op;
                    }
                    else {
                        const auto& op = findPrefixOp(consume(/* NAME */).text);
                        checkOp(op);
                        return op;
                    }
                }

                case INFIX:
                case SUFFIX: {
                    if (match(L_BRACE)) {
                        const auto& op = findOp(consume(/* NAME */).text);
                        consume(R_BRACE);
                        checkOp(op);
                        return op;
                    }
                    else {
                        const auto& op = findOp(consume(/* NAME */).text);
                        checkOp(op);
                        return op;
                    }
                }

                case EXFIX: {
                    consume(L_BRACE);
                    const auto& op = findPrefixOp(consume(/* NAME */).text);
                    checkOp(op);
                    consume(COLON);
                    // the cast is guranteed to be fine since checkOp already checked that it's an exfix
                    if (dynamic_cast<const expr::Exfix*>(op.get())->name2 != consume(/* NAME */).text)
                        util::error(token.span, "Referenced operator not found!");

                    return op;
                }

                case MIXFIX: {
                    std::vector<std::string> op_name;
                    std::vector<bool> op_pos;
                    consume(L_BRACE);
                    while(not match(R_BRACE)) {
                        if (match(COLON)) op_pos.push_back(false);
                        else {
                            op_pos.push_back(true);
                            op_name.push_back(consume(/* NAME */).text);
                        }
                    }


                // prefix operator check    vvvvv
                    const auto& op = op_pos.front() ? findPrefixOp(op_name.front()) : findOp(op_name.front());

                    checkOp(op);

                    const auto* fix = dynamic_cast<const expr::Operator*>(op.get());
                    if (op_pos != fix->op_pos) util::error(token.span, "Operator reference not found!");

                    // no need to check the first name since that's how the operator was found anyway, so it must be correct
                    for (const auto& [name1, name2] : std::views::zip(op_name | std::views::drop(1), fix->rest)) {
                        if (name1 != name2)
                            util::error(token.span, "Operator reference not found!");
                    }

                    return op;
                }



                default: std::unreachable();
            }
        }();




        std::vector<expr::Closure::Param> params;
        constexpr bool SYNTAX_PARAMETER = true;
        switch (token.kind) {
            using enum token::TokenKind;
            case PREFIX:
            case SUFFIX:
            case EXFIX:
                params.push_back(expr::Closure::RegularParam{std::make_shared<expr::Name>("__1"), SYNTAX_PARAMETER});
            break;

            case INFIX:
                params.push_back(expr::Closure::RegularParam{std::make_shared<expr::Name>("__1"), SYNTAX_PARAMETER});
                params.push_back(expr::Closure::RegularParam{std::make_shared<expr::Name>("__2"), SYNTAX_PARAMETER});
            break;

            case MIXFIX:
                // the cast should already be checked. Needn't to worry
                for (
                    size_t i{};
                    const auto pos : dynamic_cast<expr::Operator*>(op.get())->op_pos
                ) {
                    if (not pos) {
                        params.push_back(
                            expr::Closure::RegularParam{
                                std::make_shared<expr::Name>("__" + std::to_string(++i)),
                                SYNTAX_PARAMETER
                            }
                        );
                    }
                }
            break;

            default: std::unreachable();
        }


        expr::ExprPtr body = [&op, &token] -> expr::ExprPtr {
            switch (token.kind) {
                using enum token::TokenKind;
                case PREFIX:
                    return std::make_shared<expr::UnaryOp>(
                        op->name,
                        std::make_shared<expr::Call>(std::make_shared<expr::Name>("__1"))
                    );

                case INFIX:
                    return std::make_shared<expr::BinOp>(
                        std::make_shared<expr::Call>(std::make_shared<expr::Name>("__1")),
                        op->name,
                        std::make_shared<expr::Call>(std::make_shared<expr::Name>("__2"))
                    );

                case SUFFIX:
                    return std::make_shared<expr::PostOp>(
                        op->name,
                        std::make_shared<expr::Call>(std::make_shared<expr::Name>("__1"))
                    );

                case EXFIX: {
                    const auto* fix = dynamic_cast<const expr::Exfix*>(op.get());
                    return std::make_shared<expr::CircumOp>(
                        fix->name,
                        fix->name2,
                        std::make_shared<expr::Call>(std::make_shared<expr::Name>("__1"))
                    );
                }


                case MIXFIX: {
                    const auto* fix = dynamic_cast<const expr::Operator*>(op.get());

                    std::vector<expr::ExprPtr> exprs;
                    for (size_t i{}; const auto pos : dynamic_cast<expr::Operator*>(op.get())->op_pos) {
                        if (not pos) {
                            exprs.push_back(
                                std::make_shared<expr::Call>(
                                    std::make_shared<expr::Name>(
                                        "__" + std::to_string(++i)
                                    )
                                )
                            );
                        }
                    }

                    return std::make_shared<expr::OpCall>(
                        fix->name,
                        fix->rest,
                        std::move(exprs),
                        fix->op_pos
                    );
                }


                default: std::unreachable();
            }
        }();

        return std::tuple{body, op, params};
    }



    expr::ExprPtr opref(token::Token token) {
        constexpr std::vector<expr::Closure::Param> empty_param_vec;
        constexpr std::vector<type::TypePtr> empty_type_vec;
        constexpr std::vector<expr::ExprPtr> empty_expr_vec;


        auto [body, op, params] = createOprefBody(token);

        // initialize n elements to null
        std::vector<type::TypePtr> param_types(params.size());
        std::vector<expr::ExprPtr> expr_vec(params.size()); // intentionally null
        std::ranges::generate(param_types, type::builtins::Syntax);


        return std::make_shared<expr::OpRef>(
            std::move(token),
            dynamic_cast<const expr::Fix*>(op.get()),
            std::make_shared<expr::Closure>(
                empty_param_vec,
                // pos-only arguments instead of general params
                // so users can't do `__1 = 1`, basically so it doesn't leak
                std::move(params),
                empty_param_vec,
                type::Func{
                    empty_type_vec,
                    std::move(param_types),
                    empty_type_vec,
                    type::builtins::Any(),
                },
                std::nullopt,
                empty_expr_vec, expr_vec, empty_expr_vec,
                body
            )
        );
    }


    // operator defintion
    // fix(PREC) op = (...) => ...
    expr::ExprPtr fixOperator(token::Token token) {
        using enum token::TokenKind;

        if (token.kind == EXFIX ) return exfixOperator();
        if (token.kind == MIXFIX) return arbitraryOperator();


        int shift{};
        std::string name, low, high;
        auto consolidated = consolidateOps();


        if (match(L_PAREN)) {
            low = consume().text;
            fixPrecedence(low);

            shift = parseOperatorShift();

            high = [&consolidated, shift, &low] {
                if (shift > 0) return prec::higher(low, consolidated);
                if (shift < 0) return std::exchange(low, prec::lower(low, consolidated));
                return low;
            }();

            consume(R_PAREN);

            name = consume(NAME).text;
        }
        else name = low = high = consume(NAME).text;


        // technically I can report this error 2 lines earlier, but printing out the operator name could be very handy!
        if (high == low and (prec::precedenceOf(high, consolidated) == prec::HIGH_VALUE or prec::precedenceOf(low, consolidated) == prec::LOW_VALUE))
            util::error<except::OperatorError>(token.span, "Can't have set operator precedence to only LOW/HIGH: " + name);

        checkOperator(token.kind, name, high, low);

        std::shared_ptr<expr::Fix> p;
        if (token.kind == PREFIX) {
            p = std::make_shared<expr::Prefix>(name, std::move(high), std::move(low), shift);
        }
        else if (token.kind == INFIX) {
            p = std::make_shared<expr::Infix> (name, std::move(high), std::move(low), shift);
        }
        else /* if (token.kind == SUFFIX) */ {
            p = std::make_shared<expr::Suffix>(name, std::move(high), std::move(low), shift);
        }



        // add it so that it's available in the body of the operator (recursive operators!)
        if (token.kind == PREFIX) {
            if (not prefixOpsContain(name)) {
                env.back().first.prefix_op_env[name] = p->clone();
            }
        }
        else if (not opsContain(name)) {
            env.back().first.op_env[name] = p->clone();
        }



        consume(ASSIGN);

        const expr::ExprPtr func = parseExpr();
        const expr::Closure *c = dynamic_cast<expr::Closure*>(func.get());
        if (not c) util::error<except::OperatorError>(token.span, "[pre/in/suf] fix operator has to be assigned to a function!");


        // do error checking now
        if (token.kind == PREFIX) {
            if (c->params.size() != 1) util::error<except::OperatorError>(token.span, "Prefix operator must be assigned to a unary closure!");
        }
        else if (token.kind == INFIX) {
            if (c->params.size() != 2) util::error<except::OperatorError>(token.span, "Infix operator must be assigned to a binary closure!");
        }
        else /* if (token.kind == SUFFIX) */ {
            if (c->params.size() != 1) util::error<except::OperatorError>(token.span, "Suffix operator must be assigned to a unary closure!");
        }



        // in case the operator expression was assigned to
        // don't add the operator to the env
        p->funcs.push_back(func);
        if (envContains(p->stringify())) {

            if (token.kind == PREFIX) {
                env.back().first.prefix_op_env.erase(name);
            }
            else {
                env.back().first.op_env.erase(name);
            }
        }



        return p;
    }


    expr::ExprPtr exfixOperator() {
        using enum token::TokenKind;

        auto token1 = consume(NAME);
        consume(COLON);
        auto token2 = consume(NAME);

        std::string name1 = token1.text;
        std::string name2 = token2.text;

        std::shared_ptr<expr::Fix> p = std::make_shared<expr::Exfix>(
            name1, name2, prec::LOW, prec::LOW, 0
        );



        if (opsContain(name2)) {
            std::println(std::cerr, "Overload set for operator '{}:{}' must have the same operator type:", name1, name2);
            util::expected(findOp(name2)->type(), token::TokenKind::EXFIX);
        }

        if (prefixOpsContain(name1)) {
            const auto& op = findPrefixOp(name1);
            // op->funcs.push_back(std::move(func));

            if (op->type() != token::TokenKind::EXFIX) {
                std::println(std::cerr, "Overload set for operator '{}:{}' must have the same operator type:", name1, name2);
                util::expected(op->type(), token::TokenKind::EXFIX);
            }

            auto ex = dynamic_cast<const expr::Exfix*>(op.get());

            if (ex->name != name1 or ex->name2 != name2) {
                util::error<except::OperatorError>(token1.span, "Overload set of exfix operator must all have the same operator name `" + ex->name + " : " + ex->name2 + '`');
            }

        }
        else {
            // technically, it's already added
            // interesting idea to push name2 as well
            env.back().first.prefix_op_env[name1] = p->clone();
            env.back().first.op_env       [name2] = p->clone();
        }



        consume(ASSIGN);

        expr::ExprPtr func = parseExpr();
        expr::Closure *c = dynamic_cast<expr::Closure*>(func.get());
        if (not c                ) util::error<except::OperatorError>(token1.span,"Exfix operator has to be assigned to a function!");
        if (c->params.size() != 1) util::error<except::OperatorError>(token1.span,"Exfix operator must be assigned to a unary closure!");


        p->funcs.push_back(func);
        if (envContains(p->stringify())) {
            env.back().first.prefix_op_env.erase(name1);
            env.back().first.op_env.erase(name2);
        }


        return p;
    };


    expr::ExprPtr arbitraryOperator() {
        using enum token::TokenKind;

        consume(L_PAREN);
        std::string low = consume().text;
        fixPrecedence(low);

        const int shift = parseOperatorShift();
        const auto consolidated = consolidateOps();

        // non-const so it's movable later
        auto high = [&consolidated, shift, &low] {
            if (shift > 0) return prec::higher(low, consolidated);
            if (shift < 0) return std::exchange(low, prec::lower(low, consolidated));
            return low;
        }();

        auto t = consume(R_PAREN);

        // const bool begins_with_expr = match(COLON);

        std::vector<bool> op_pos;
        std::string first;

        if (match(SCOPE_RESOLVE)) util::error<except::OperatorError>(t.span, "Mixfix operator may only require 1 argument before an operator name!");

        if (match(COLON)) {
            op_pos.push_back(false);
            first = consume(NAME).text;
            op_pos.push_back(true);
        }
        else {
            op_pos.push_back(true);
            first = consume(NAME).text;
        }

        std::vector<std::string> rest;

        while (not check(ASSIGN)) {
            if      (match(SCOPE_RESOLVE)) op_pos.push_back(false), op_pos.push_back(false);
            else if (match(COLON))         op_pos.push_back(false);
            else                           op_pos.push_back(true );

            if (op_pos.back()) rest.push_back(consume(NAME).text);
        }


        const bool is_prefix = op_pos.front(); 
        std::shared_ptr<expr::Fix> p =
            std::make_shared<expr::Operator>(
                first, rest,
                op_pos,
                high, low,
                shift
            );



        if (is_prefix ? prefixOpsContain(first) : opsContain(first)) {
            const auto& op = [this, is_prefix, &first] -> auto& {
                if (is_prefix) return findPrefixOp(first);
                else return findOp(first);
            }();

            if (op->type() != MIXFIX) util::error<except::OperatorError>(""); // todo: ADD ERR MSG

            auto arb = dynamic_cast<const expr::Operator*>(op.get());

            bool same = first == arb->name;
            for (auto&& [n1, n2] : std::views::zip(rest, arb->rest))
                if (n1 != n2) { same = false; break; }

            if (not same) util::error<except::OperatorError>(""); // todo: ADD ERR MSG
        }
        else {
            if (is_prefix) env.back().first.prefix_op_env[p->name] = p;
            else           env.back().first.       op_env[p->name] = p;

            for (const auto& name : rest) env.back().first.op_env[name] = p;
        }


        consume(ASSIGN);


        expr::ExprPtr func = parseExpr();
        expr::Closure *c = dynamic_cast<expr::Closure*>(func.get());
        if (not c) util::error<except::OperatorError>(t.span, "Operators have to be assigned to a function!");


        if (
            // `false` indicate expression parameter
            const size_t param_count = std::ranges::count(op_pos, false);
            param_count != c->params.size()
        )
        {
            std::string op_name;
            for (ssize_t i = -1; const auto& field : op_pos) {
                if (field) {
                    op_name += i == -1 ? first : rest[i];
                    ++i;
                }
                else op_name += ':';
            }

            const std::string& n = std::to_string(param_count);
            util::error<except::OperatorError>(t.span, "Operator '" + op_name + "' must be assigned to a closure with " + n + " parameters!");
        }


        p->funcs.push_back(func);
        if (envContains(p->stringify())) {

            if (is_prefix) env.back().first.prefix_op_env.erase(p->name);
            else           env.back().first.       op_env.erase(p->name);

            for (const auto& name : rest)
                env.back().first.op_env.erase(name);
        }


        return p;
    }


    int parseOperatorShift() {
        if (check(token::TokenKind::NAME)) {
            const auto shift_token = consume(token::TokenKind::NAME).text;
            // assert(shift_token.text.length() <= 1);

            if (shift_token.length() == 1){
                if (shift_token[0] != '+' and shift_token[0] != '-')
                    util::error<except::OperatorError>("Can only have '+' or '-' after precedene!");
                // if (shift_token.text.find_first_not_of(shift_token.text.front()) != std::string::npos) error("can't have a mix of + and - or any other symbol after precedene!");

                return shift_token[0] == '+' ? 1 : -1;
            }
            else if (shift_token.length() > 1) {
                if (shift_token[0] == '+' or shift_token[0] == '-')
                    util::error<except::OperatorError>("Can only have one +/- after a precedence level");
                else
                    util::error<except::OperatorError>("Can only have '+' or '-' after precedene!");
            }
        }

        return 0; // no shift
    }


    void unconsume(const ptrdiff_t n = 1) {
        const auto logical_pos = std::distance(tokens.begin(), token_iterator) - static_cast<ptrdiff_t>(red.size());

        if (n > logical_pos)
            util::error("unconsume(n): tried to undo more tokens than have actually been consumed");

        red.insert(
            red.begin(),
            std::next(tokens.begin(), logical_pos - static_cast<ptrdiff_t>(n)),
            std::next(tokens.begin(), logical_pos)
        );
    }


    token::Token consume() {
        lookAhead();

        const auto token = red.front();
        last_span = token.span;
        red.pop_front();
        return token;
    }


    token::Token consume(const token::TokenKind exp, const std::source_location& loc = std::source_location::current()) {
        using std::operator""s;

		if (const token::Token token = lookAhead(); token.kind != exp) [[unlikely]] {
            // log();
            util::expected(exp, token, loc);
        }

		return consume();
	}


    token::Token consume(const std::string& exp, const std::source_location& loc = std::source_location::current()) {
        using std::operator""s;

		if (const token::Token token = lookAhead(); token.text != exp) [[unlikely]] {
            // log();
            util::expected(exp, token, loc);
        }

		return consume();
	}


    [[nodiscard]] bool match(const token::TokenKind exp) {
		const token::Token token = lookAhead();

		if (token.kind != exp) return false;

		consume();
		return true;
	}


    [[nodiscard]] bool match(const std::string_view text) {
		const token::Token token = lookAhead();

		if (token.text != text) return false;

		consume();
		return true;
    }


    token::Token lookAhead(const size_t distance = 0, const std::source_location& loc = std::source_location::current()) {
        while (distance >= red.size()) {
            // const util::SourceSpan last = token_iterator == iterator_beginning ? util::SourceSpan{} : std::prev(token_iterator)->span;
            // point to last token's span if out of tokens!
            if (atEnd()) util::error(std::prev(token_iterator)->span, "out of tokens!", loc);

            red.push_back(*token_iterator++);
        }

        // Get the queued token.
        return red[distance];
    }


    [[nodiscard]] bool check(const token::TokenKind exp, const size_t i = {}, const std::source_location& loc = std::source_location::current()) {
        return lookAhead(i, loc).kind == exp;
    }


    [[nodiscard]] bool check(const std::string_view exp, const size_t i = {}, const std::source_location& loc = std::source_location::current()) {
        return lookAhead(i, loc).text == exp;
    }


    [[nodiscard]] int getPrecedence() {

        const token::Token& token = lookAhead();
        switch (token.kind) {
            using enum token::TokenKind;

            // right associative
            // case COMMA: return prec::COMMA_VALUE;

            case WALRUS:
            case ASSIGN: return prec::ASSIGNMENT_VALUE;

            case SCOPE_RESOLVE: return prec::SCOPE_RESOLUTION_VALUE;

            case DOT    : return prec::MEMBER_ACCESS_VALUE;
            case CASCADE: return prec::CASCADE_VALUE;

            case NAME: {
                // Probably in the middle of a mixfix() that takes 2 colons ': :' or more (2 expression arguments back to back)
                // ex: mixfix(LOW +) if : : else : = (cond, thn, els) => ...;
                if (not opsContain(token.text)) {
                    // log();
                    // error("Operator '" + token.text + "' not found!");
                    return 0;
                }

                const auto& op = findOp(token.text);
                const int prec = prec::calculate(op->high, op->low, consolidateOps());

                //todo: prefix sould also be right to left (update: should it??)
                // mix fix operators should be parsed right to left.......I think ;-;
                if (token.text == op->name and op->type() == MIXFIX)
                    return prec + 1;

                return prec;
            }

            case L_PAREN: return prec::CALL_VALUE;


            default: return 0;
        }
    }



    void log(bool shift = false, bool begin = false) {
        puts("");
        const auto iter = token_iterator;
        const ptrdiff_t dist = std::distance(tokens.begin(), iter);
        const ptrdiff_t diff = begin ? 0 : dist < 5 ? dist : 5;

        std::copy(iter - (shift ? diff : 0), tokens.end(), std::ostream_iterator<token::Token>{std::clog, " "});
        puts("");
    }



    void   scope() { env.push_back({}); }
    void unscope() { env.pop_back(); }


    void enterNamespace(const std::string& name) {
        // global_spaces.insert({name, std::make_unique<NameSpace>(name)});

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
            ns = (current_space.back()->children[name] = std::make_unique<NameSpace>(name)).get();
        }


        current_space.push_back(ns);
        pullOperators(ns);
        scope();
    }


    void exitNamespace() {
        unscope();
        current_space.pop_back();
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


    // ideally, should be called findSpaces!
    NameSpace* findSpace(const std::vector<std::string>& names, const bool global_search_only = false) {
        if (not global_search_only) {
            for (const auto space : std::views::reverse(current_space)) {
                if (const auto s = matchChain(names, space)) return s;

                for (const auto& [_, child] : space->children)
                    if (const auto s = matchChain(names, child.get())) return s;
            }
        }


        for (const auto& [_, ns] : global_spaces) {
            if (const auto s = matchChain(names, ns.get()))
                return s;
        }

        util::error<except::NameLookup>("Space `" + stringify(names) + "` not found!");
    }



    bool envContains(const std::string& op) const {
        for (const auto &e : env)
            if (e.first.vars.contains(op)) return true;

        return false;
    }


    bool opsContain(const std::string& op) const {
        for (const auto& ops : env)
            if (ops.first.op_env.contains(op)) return true;

        return false;
    }


    bool prefixOpsContain(const std::string& op) const {
        for (const auto &e : env)
            if (e.first.prefix_op_env.contains(op)) return true;

        return false;
    }



    // todo: remove these 2 functions and make the previous 2 return the pointer or null
    const std::shared_ptr<expr::Fix>& findOp(const std::string& op, const std::source_location& loc = std::source_location::current()) const {
        for (const auto& e : std::views::reverse(env))
            if (e.first.op_env.contains(op)) return e.first.op_env.at(op);

        util::error<except::OperatorError>("Operator: " + op + " not found!", loc);
    }

    const std::shared_ptr<expr::Fix>& findPrefixOp(const std::string& op, const std::source_location& loc = std::source_location::current()) const {
        for (const auto& e : std::views::reverse(env)) {
            if (e.first.prefix_op_env.contains(op)) return e.first.prefix_op_env.at(op);
        }

        util::error<except::OperatorError>("Operator: " + op + " not found!", loc);
    }


    Operators consolidateOps() const {
        Operators consolidated;
        for (const auto& e : env) {
            for (const auto& [name, op] : e.first.op_env) {
                consolidated[name] = op->clone();
            }
        }

        for (const auto& e : env) {
            for (const auto& [name, op] : e.first.prefix_op_env) {
                consolidated[name] = op->clone();
            }
        }

        return consolidated;
    }



    struct Snapshot {
        token::Tokens tokens;
        typename std::iterator_traits<token::Tokens::iterator>::difference_type token_index;
        size_t size;

        std::deque<token::Token> red;

        std::vector<std::pair<Env, EnvTag>> env;


        // std::unordered_map<std::string, std::shared_ptr<NameSpace>> global_spaces;
        // std::vector<NameSpace*> current_space;

        Snapshot(
            token::Tokens ts,
            const typename std::iterator_traits<token::Tokens::iterator>::difference_type i,
            const size_t s,
            std::deque<token::Token> read,
            std::vector<std::pair<Env, EnvTag>> env
        ) :
        tokens{std::move(ts)}             ,
        token_index{i},
        size{s},
        red{std::move(read)},
        env{std::move(env)}
        { }
    };

    [[nodiscard]] Snapshot checkpoint() {
        return {tokens, std::distance(iterator_beginning, token_iterator), tokens_size, red, env};
    }

    void restore(Snapshot&& snapshot) {
        tokens             = std::move(snapshot).tokens;
        iterator_beginning = tokens.begin();
        token_iterator     = std::next(iterator_beginning, snapshot.token_index);
        tokens_size        = snapshot.size;
        red                = std::move(snapshot).red;
        env                = std::move(snapshot).env;
    }

};


} // parse
} // pie

