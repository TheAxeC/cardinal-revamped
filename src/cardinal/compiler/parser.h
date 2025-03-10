#pragma once

#include "token.h"
#include "common.h"
#include "cardinal.h"
#include <vector>

namespace Cardinal {

/************************************************************************
 * LEXING
 ************************************************************************
*/

struct Keyword {
    const char* identifier;
    size_t length;
    TokenType tokenType;
};

class Lexer {
public:
    // The table of reserved words and their associated token types.
    static const Keyword keywords[];

    Lexer(const char* source, bool printErrors, std::string_view name, CardinalErrorFn error);

    Token& seePrevious() { return m_previous; }
    Token& seeCurrent() { return m_current; }
    Token& seeNext() { return m_next; }
    bool hadError() { return m_hasError; }

    // Outputs a compile or syntax error. This also marks the compilation as having
    // an error, which ensures that the resulting code will be discarded and never
    // run. This means that after calling error(), it's fine to generate whatever
    // invalid bytecode you want since it won't be used.
    // You'll note that most places that call error() continue to parse and compile
    // after that. That's so that we can try to find as many compilation errors in
    // one pass as possible instead of just bailing at the first one.
    void printError(int line, std::string_view str);

    // Outputs a lexical error.
    void lexError(std::string_view mes);
    // Returns the current character the parser is sitting on.
    char nextChar(bool peek=false, int next=0);
    // Matches the current character against [c]. If it matches, consumes it and
    // returns `true`. Otherwise, returns `false`.
    bool matchChar(char c);
    // Sets the parser's current token to the given [type] and current character
    // range.
    void makeToken(TokenType type);
    void twoCharToken(char c, TokenType two, TokenType one);
    // Skips the rest of a block comment.
    void skipBlockComment();
    // Reads the next character, which should be a hex digit (0-9, a-f, or A-F) and
    // returns its numeric value. If the character isn't a hex digit, returns -1.
    int readHexDigit();
    // Parses the numeric value of the current token.
    void makeNumber(bool isHex);
    // Finishes lexing a hexadecimal number literal.
    void readHexNumber();
    // Finishes lexing a number literal.
    void readNumber();
    // Finishes lexing an identifier. Handles reserved words.
    void readName(TokenType type, char firstChar);
    // Reads [digits] hex digits in a string literal and returns their number value.
    int readHexEscape(int digits, const char* description);
    // Reads a hex digit Unicode escape sequence in a string literal.
    void readUnicodeEscape(LexValue::str_type& string, int length);
    // Finishes lexing a raw """ """ string literal.
    void readRawString();
    // Finishes lexing a string literal.
    void readString();
    // Lex the next token and store it in [parser.next].
    void nextToken();

private:
    // The beginning of the currently-being-lexed token in [source].
    const char* m_tokenStart;
    // The current character being lexed in [source].
    const char* m_currentChar;
    // The 1-based line number of [currentChar].
    int m_currentLine = 1;
    // The upcoming token.
    Token m_next;
    // The most recently lexed token.
    Token m_current;
    // The most recently consumed/advanced token.
    Token m_previous;
    // Whether compile errors should be printed to stderr or discarded.
    bool m_printErrors;
    // If a syntax or compile error has occurred.
    bool m_hasError = false;
    // The name of the source file being lexed.
    std::string_view m_name;
    // The error function to call when an error occurs.
    CardinalErrorFn m_errorFn;
    // The maximum depth that interpolation can nest. For example, this string has
    // three levels:
    //      "outside %(one + "%(two + "%(three)")")"
    static const int s_MAX_INTERPOLATION_NESTING;
    // Tracks the lexing state when tokenizing interpolated strings.
    // Interpolated strings make the lexer not strictly regular: we don't know
    // whether a ")" should be treated as a RIGHT_PAREN token or as ending an
    // interpolated expression unless we know whether we are inside a string
    // interpolation and how many unmatched "(" there are. This is particularly
    // complex because interpolation can nest:
    //     " %( " %( inner ) " ) "
    // This tracks that state. The parser maintains a stack of ints, one for each
    // level of current interpolation nesting. Each value is the number of
    // unmatched "(" that are waiting to be closed.
    int m_parens[8];
    int m_numParens = 0;
};

/************************************************************************
 * PARSING
 ************************************************************************
*/

// The parser is responsible for syntactic analysis of the source code. It takes
// a series of tokens from the lexer and groups them into expressions, statements,
// and declarations.
class Parser {
public:
    Parser(const char* source, bool printErrors, std::string_view name, CardinalErrorFn error);

    Token& seePrevious() { return this->m_lexer.seePrevious(); }
    Token& seeCurrent() { return this->m_lexer.seeCurrent(); }
    Token& seeNext() { return this->m_lexer.seeNext(); }

    // Advances the parser to the next token.
    void nextToken();

    // Returns the type of the current token.
    TokenType peek();

    // Returns the type of the upcoming token.
    TokenType peekNext();

    // Match with a token type.
    bool match(TokenType expected);

    // Consumes the current token if it is of the expected type. Emits an error
    void consume(TokenType expected, std::string_view errorMessage);

    // Match with a line token.
    bool matchLine();

    // Discards any newlines starting at the current token.
    void ignoreNewlines();

    // Consumes the current token. Emits an error if it is not a newline. Then discards any duplicate newlines following it.
    void consumeLine(std::string_view errorMessage);

    // Allows a newline to appear before a "." in a method call.
    void allowLineBeforeDot();

    // Consumes the current token if it is a literal token. Returns the value of the
    LexValue consumeLiteral(std::string_view message);

    // Returns the current line number in the source code.
    int getLine();

    // Outputs a compile or syntax error. This also marks the compilation as having
    // an error, which ensures that the resulting code will be discarded and never
    // run. This means that after calling error(), it's fine to generate whatever
    // invalid bytecode you want since it won't be used.
    // You'll note that most places that call error() continue to parse and compile
    // after that. That's so that we can try to find as many compilation errors in
    // one pass as possible instead of just bailing at the first one.
    void parseError(std::string_view error);

    // Outputs a compile or syntax error. This also marks the compilation as having
    bool hasError();
private:
    // The lexer for the source code.
    Lexer m_lexer;
};
} // namespace Cardinal