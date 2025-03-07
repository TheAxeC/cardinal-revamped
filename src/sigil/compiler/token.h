#pragma once

#include <variant>
#include <string>

namespace Sigil {

enum class TokenType {
    LEFT_PAREN,
    RIGHT_PAREN,
    LEFT_BRACKET,
    RIGHT_BRACKET,
    LEFT_BRACE,
    RIGHT_BRACE,
    COLON,
    DOT,
    DOTDOT,
    DOTDOTDOT,
    COMMA,
    STAR,
    SLASH,
    PERCENT,
    HASH,
    PLUS,
    MINUS,
    LTLT,
    GTGT,
    PIPE,
    PIPEPIPE,
    CARET,
    AMP,
    AMPAMP,
    BANG,
    TILDE,
    QUESTION,
    EQ,
    LT,
    GT,
    LTEQ,
    GTEQ,
    EQEQ,
    BANGEQ,

    BREAK,
    CONTINUE,
    CLASS,
    CONSTRUCT,
    ELSE,
    FALSE,
    FOR,
    FOREIGN,
    IF,
    IMPORT,
    AS,
    IN,
    IS,
    NIL,
    RETURN,
    STATIC,
    SUPER,
    THIS,
    TRUE,
    VAR,
    WHILE,

    FIELD,
    STATIC_FIELD,
    NAME,
    NUMBER,
    // A string literal without any interpolation, or the last section of a
    // string following the last interpolated expression.
    STRING,
    // A portion of a string literal preceding an interpolated expression. This
    // string:
    //     "a %(b) c %(d) e"
    // is tokenized to:
    //     INTERPOLATION "a "
    //     NAME          b
    //     INTERPOLATION " c "
    //     NAME          d
    //     STRING        " e"
    INTERPOLATION,
    LINE,
    ERROR,
    TOKEN_EOF
};

// Represents a value that can be lexed from the source code.
struct LexValue {
    // The type of the lexed value.
    enum class LexType {
        NUMBER, // Represents a numeric value.
        BOOL,   // Represents a boolean value.
        STRING,  // Represents a string value.
        NIL,    // Represents the nil value.
    };
    LexType type; // The type of the lexed value.
    // The actual value, which can be either a double (for numbers) or a string.
    std::variant<double, bool, std::string> value;
};

struct Token {
    Token() = default;
    TokenType type = TokenType::ERROR;
    // The beginning of the token, pointing directly into the source.
    std::string_view str;
    // The length of the token in characters.
    int length = 0;
    // The 1-based line where the token appears.
    int line = 1;
    // The parsed value if the token is a literal.
    LexValue value;
};

} // namespace