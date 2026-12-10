#pragma once

#include <string>
#include <exception>

#include "../Lex/Token.hxx"


namespace pie {
namespace except {

    struct LocatedError { util::SourceSpan span; };


#define DefineError(NAME)                                             \
    class NAME : public std::exception, public LocatedError {          \
        std::string err;                                                \
    public:                                                              \
        explicit NAME(std::string msg) noexcept : err{std::move(msg)} {}  \
        const char* what() const noexcept override { return err.c_str(); } \
    }                                                                       \



    DefineError(ShouldNeverHappen  );
    DefineError(UnknownOption      );
    DefineError(LexerError         );
    DefineError(UnexpectedToken    );
    DefineError(OperatorError      );
    DefineError(SyntaxError        );
    DefineError(TypeMismatch       );
    DefineError(NameLookup         );
    DefineError(InvalidArgument    );
    DefineError(Panic              );
    DefineError(OpeningDyLib       );
    DefineError(DyLibSymbolLookup  );
    DefineError(ThreadError        );


class Error : public std::runtime_error, public LocatedError {
public:
    using std::runtime_error::runtime_error;
};


} // namespace except
} // namespace pie

#undef DefineError
