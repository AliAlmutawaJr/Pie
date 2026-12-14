#pragma once

#include <filesystem>
#include <string>
#include <source_location>
#include <format>
#include <concepts>
#include <stdexcept>

#include "../Lex/Token.hxx"
#include "../Diagnostic/Exceptions.hxx"



#if defined(__APPLE__) or defined(__MACH__)
    #include <mach-o/dyld.h>
#elif defined(_WIN32) or defined(_WIN64)
    #include <windows.h>
#elif defined(__linux__) or defined(__OpenBSD__)
    #include <unistd.h>
#elif WEB_PIE
#else
    #error "unkown operating system!"
#endif


namespace pie {
namespace util {


[[noreturn]] inline void error(const std::source_location& location = std::source_location::current()) {
    throw except::ShouldNeverHappen {
        std::format(
            "\033[1m{}:{}:{}: \033[31merror:\033[0m "
            "[no diagnostic]. If you see this, please file a bug report!",
            location.file_name(),
            location.line(),
            location.column()
        )
    };
}


template <typename Except = std::runtime_error>
[[noreturn]] inline void error(
    std::string_view msg,
    [[maybe_unused]] const std::source_location& location = std::source_location::current()
)
{
    // if the err msg is empty, print the location no matter what
    if (msg == " ") {
        std::string err_loc = std::format("\033[1m{}:{}:{}: \033[31merror:\033[0m ", location.file_name(), location.line(), location.column());
        throw Except{err_loc + "[no diagnostic]. If you see this, please file a bug report!"};
    }


    #if PIE_DEBUG
    {
        std::string err_loc = std::format("\033[1m{}:{}:{}: \033[31merror:\033[0m ", location.file_name(), location.line(), location.column());
        throw Except{err_loc + std::string{msg}};
    }
    #endif


    throw Except{std::string{msg}};
}




template <typename Except = except::Error>
[[noreturn]] inline void error(
    const SourceSpan& span,
    std::string_view msg,
    const std::source_location& location = std::source_location::current()
)
{

    // can turn this into a compile time check!
    try {
        error<Except>(msg, location);
    }
    catch (except::LocatedError& e) {
        if (span.span.first.line != 0) e.span = span;

        throw; // rethrow
    }
}



[[noreturn]] void expected(const token::TokenKind exp, const token::Token& got, const std::source_location& location = std::source_location::current());

[[noreturn]] void expected(const token::TokenKind exp, const token::TokenKind got, const std::source_location& location = std::source_location::current());

[[noreturn]] void expected(const std::string& exp, const token::Token& got, const std::source_location& location = std::source_location::current());


std::filesystem::path getPiePath();



template <typename F>
struct Deferred {
    F f;

    Deferred(std::invocable auto func) : f{std::move(func)} {};
    ~Deferred() noexcept(noexcept(f())) { f(); }
};

template <typename F>
Deferred(F) -> Deferred<F>;




[[nodiscard]] std::string readFile(const std::filesystem::path& fname, const std::source_location& location = std::source_location::current());


} // namespace util
} // namespace pie