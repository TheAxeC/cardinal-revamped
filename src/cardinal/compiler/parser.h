#pragma once

#include <cstdio>

#include "token.h"
#include "objects/value.h"
#include "vm/vm.h"

namespace Cardinal {
/************************************************************************
 * LEXING
 ************************************************************************
*/

struct Token {
    Token() = default;
    TokenType type = TOKEN_ERROR;
    // The beginning of the token, pointing directly into the source.
    const char* start = nullptr;
    // The length of the token in characters.
    int length = 0;
    // The 1-based line where the token appears.
    int line = 1;
    // The parsed value if the token is a literal.
    Value value = NULL_VAL;
};

struct Keyword {
    const char* identifier;
    size_t length;
    TokenType tokenType;
};

class Lexer {
public:
    // The table of reserved words and their associated token types.
    static const Keyword keywords[];

    Lexer(CardinalInterpreter* manager, ObjModule* module, const char* source, bool printErrors);

    template<typename... Args>
    void printError(int line, const char* label,
                           const char* format, Args... args) {
        this->hasError = true;
        if (!this->printErrors) return;
        // Only report errors if there is a ErrorFn to handle them.
        if (this->vm->config.errorFn == NULL) return;
        // Format the label and message.
        char message[Lexer::ERROR_MESSAGE_SIZE];
        int length = sprintf(message, "%s: ", label);
        length += sprintf(message + length, format, args...);
        ASSERT(length < ERROR_MESSAGE_SIZE, "Error should not exceed buffer.");
        ObjString* module = this->module->name;
        const char* module_name = module ? module->value : "<unknown>";
        this->vm->config.errorFn(LangResult::COMPILE_ERROR,
                                   module_name, line, message);
    }

    // Outputs a lexical error.
    template<typename... Args>
    void lexError(const char* mes, Args... args) {
        printError(this->currentLine, "Error", mes, args...);
    }

    // Returns the current character the parser is sitting on.
    char nextChar(bool peek=false, int next=0);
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
    void readUnicodeEscape(Buffer<u8>* string, int length);
    // Finishes lexing a raw """ """ string literal.
    void readRawString();
    // Finishes lexing a string literal.
    void readString();
    // Lex the next token and store it in [parser.next].
    void nextToken();

public:
    ObjModule* module;
    const char* source;
    // The beginning of the currently-being-lexed token in [source].
    const char* tokenStart;
    // The current character being lexed in [source].
    const char* currentChar;
    // The 1-based line number of [currentChar].
    int currentLine = 1;
    // The upcoming token.
    Token next;
    // The most recently lexed token.
    Token current;
    // The most recently consumed/advanced token.
    Token previous;
    // Needed to create String values
    CardinalInterpreter* vm;
    // The maximum depth that interpolation can nest. For example, this string has
    // three levels:
    //      "outside %(one + "%(two + "%(three)")")"
    static const int MAX_INTERPOLATION_NESTING = 8;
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
    int parens[Lexer::MAX_INTERPOLATION_NESTING];
    int numParens = 0;
    // Whether compile errors should be printed to stderr or discarded.
    bool printErrors;
    // If a syntax or compile error has occurred.
    bool hasError = false;

    // The maximum length of an identifier. The only real reason for this limitation
    // is so that error messages mentioning variables can be stack allocated.
    static const int MAX_VARIABLE_NAME = 64;
    // The buffer size used to format a compile error message, excluding the header
    // with the module name and error location. Using a hardcoded buffer for this
    // is kind of hairy, but fortunately we can control what the longest possible
    // message is and handle that. Ideally, we'd use `snprintf()`, but that's not
    // available in standard C++98.
    static const int ERROR_MESSAGE_SIZE = (80 + Lexer::MAX_VARIABLE_NAME + 15);
};

/************************************************************************
 * PARSING
 ************************************************************************
*/

class Compiler;

class Parser {
public:
    Parser(CardinalInterpreter* vm, ObjModule* module, const char* source, bool printErrors);

    void nextToken();
    TokenType peek();
    TokenType peekNext();

    bool match(TokenType expected);
    void consume(TokenType expected, const char* errorMessage);
    bool matchLine();
    // Discards any newlines starting at the current token.
    void ignoreNewlines();
    // Consumes the current token. Emits an error if it is not a newline. Then discards any duplicate newlines following it.
    void consumeLine(const char* errorMessage);
    void allowLineBeforeDot();
    Value consumeLiteral(const char* message);
    bool matchAttribute(Compiler* comp);
    int getLine();

    // Outputs a compile or syntax error. This also marks the compilation as having
    // an error, which ensures that the resulting code will be discarded and never
    // run. This means that after calling error(), it's fine to generate whatever
    // invalid bytecode you want since it won't be used.
    // You'll note that most places that call error() continue to parse and compile
    // after that. That's so that we can try to find as many compilation errors in
    // one pass as possible instead of just bailing at the first one.
    template<typename... Args>
    void parseError(const char* format, Args... args) {
        Token* token = &this->lexer.previous;
        // If the parse error was caused by an error token, the lexer has already
        // reported it.
        if (token->type == TOKEN_ERROR) return;
        if (token->type == TOKEN_LINE) 
            this->lexer.printError(token->line, "Error at newline", format, args...);
        else if (token->type == TOKEN_EOF) 
            this->lexer.printError(token->line, "Error at end of file", format, args...);
        else {
            // Make sure we don't exceed the buffer with a very long token.
            char label[10 + Lexer::MAX_VARIABLE_NAME + 4 + 1];
            if (token->length <= Lexer::MAX_VARIABLE_NAME) {
                sprintf(label, "Error at '%.*s'", token->length, token->start);
            } else {
                sprintf(label, "Error at '%.*s...'", Lexer::MAX_VARIABLE_NAME, token->start);
            }
            this->lexer.printError(token->line, label, format, args...);
        }
    }
    bool hasError();
    // The most recently lexed token.
    Token* current;
    // The most recently consumed/advanced token.
    Token* previous;
    // The upcoming token.
    Token* next;
private:
    Lexer lexer;
};
} // namespace Cardinal