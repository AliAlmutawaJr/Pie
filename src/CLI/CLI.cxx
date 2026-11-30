#include "CLI.hxx"

#include <print>
#include <iostream>
#include <string_view>
#include <span>

#include "../Lex/Lexer.hxx"
#include "../Diagnostic/Sources.hxx"
#include "../Diagnostic/Diagnostic.hxx"
#include "../Parser/Parser.hxx"
#include "../Analysis/SemanticalAnalysis.hxx"
#include "../Interp/Interpreter.hxx"
#include "../Compiler/Compiler.hxx"
#include "../VM/VM.hxx"


namespace pie {
namespace cli {

    void help() {
        std::println("-t [--tokens] :   print tokens");
        std::println("-a [--ast]    :   print parsed");
        std::println("-r [--norun]  :   don't run program");
        std::println("-h [--help]   :   print this message");
        std::println("-c [--command]:   run script from command line");
    }


    void REPL(
        const std::filesystem::path canonical_root,
        const std::span<std::string_view> argv,
        const bool print_tokens,
        const bool print_parsed,
        const bool norun
    ) {
        Parser parser{canonical_root};
        pie::analysis::SemanticalAnalysis anal;
        interp::Visitor visitor{{}, ".", argv};

        for (;;) try {
            std::string line;
            std::print(">>> ");
	    // Handle EOF
            if (!std::getline(std::cin, line)) {
		    putchar('\n');
		    return;
	    }

            if (line.empty()) continue;
            if (line.back() != ';') line += ';';


            constexpr auto SOURCE = "<REPL>";
            util::sources[SOURCE] = line;
            token::Tokens v = lex::lex(std::move(line), true, SOURCE);
            if (print_tokens) std::println(std::clog, "{}", v);

            // if (v.empty()) continue;

            parser.resetTokens(std::move(v));

            auto exprs = parser.parse();

            if (print_parsed)
                for(const auto& expr : exprs)
                    std::println(std::clog, "{};", expr->stringify());

            if(not norun and (print_parsed or print_tokens)) puts("Output:\n");


            for (auto& expr : exprs)
                std::visit(anal, expr->variant());


            if (not norun) {
                if (not exprs.empty()) {
                    value::Value value;
                    for (auto& expr : exprs) value = std::visit(visitor, std::move(expr)->variant()).value;

                    std::println("{}", stringify(value));
                }
            }
        }
        catch(const std::exception &e) {
            // std::cerr << e.what() << std::endl;
            std::cerr << err::render(e) << std::endl;
        }
    }



    void runFile(
        const std::filesystem::path fname,
        const std::span<std::string_view> argv,
        const bool print_tokens,
        const bool print_parsed,
        const bool norun,
        const bool print_ins,
        const bool vm
    ) {
        auto src = util::readFile(fname);

        const auto filename = fname.string();
        util::sources.insert({filename, src});

        token::Tokens v = lex::lex(std::move(src), true, filename);
        if (print_tokens) std::println(std::clog, "{}", v);

        if (v.empty()) return;

        Parser p{std::move(v), fname};

        auto exprs = p.parse();

        if (print_parsed)
            for(const auto& expr : exprs)
                std::println(std::clog, "{};", expr->stringify());


        if (not norun) {
            if (print_parsed or print_tokens) puts("Output:\n");

            pie::analysis::SemanticalAnalysis anal;
            for (auto& expr : exprs)
                std::visit(anal, expr->variant());


            if (vm) {
                if (print_ins)
                    for (const auto& [id, constant] : anal.extractConstantMap()) {
                        std::println("constant: {} with ID {}", id, value::stringify(constant));
                    }


                vm::Compiler compiler{anal.extractConstantMap()};
                for (const auto& expr : exprs) {
                    std::visit(compiler, expr->variant());
                    compiler.emitPop(); // disregard the last expression (semi colon)
                }
                compiler.halt();


                if (print_ins) compiler.output(std::cout);


                vm::Machine vm{compiler.getInstructions(), anal.extractConstantMap()};
                vm.execute();
            }
            else {
                interp::Visitor visitor{std::move(anal).indeces, fname, argv};
                for (const auto& expr : exprs) {
                    visitor.setCurrentSpan(expr->span);
                    std::visit(visitor, expr->variant());
                }
            }
        }
    }



    void run(
        std::string src,
        const bool print_tokens,
        const bool print_parsed,
        const bool norun
    ) {
        constexpr auto SOURCE = "<input>";
        // util::sources.insert({"<input>"}, src);
        util::sources[SOURCE] = src;

        token::Tokens v = lex::lex(std::move(src), true, SOURCE);
        if (print_tokens) std::println(std::clog, "{}", v);

        if (v.empty()) return;

        Parser p{std::move(v)};

        auto exprs = p.parse();

        if (print_parsed)
            for(const auto& expr : exprs)
                std::println(std::clog, "{};", expr->stringify(0));


        if (not norun) {
            if (print_parsed or print_tokens) puts("Output:\n");

            pie::analysis::SemanticalAnalysis anal;
            for (auto& expr : exprs)
                std::visit(anal, expr->variant());

            interp::Visitor visitor{std::move(anal).indeces, ".", {}};
            for (const auto& expr : exprs)
                std::visit(visitor, expr->variant());
        }
    }

} // namespace cli
} // namespace pie
