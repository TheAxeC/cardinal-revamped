#include "parser.h"

// #include <cerrno>
// #include <cstdlib>

#include <format>

namespace Sigil {

// Returns true if [c] is a valid (non-initial) identifier character.
static bool isName(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

// Returns true if [c] is a digit.
static bool isDigit(char c) {
    return c >= '0' && c <= '9';
}

static int encodeNumBytesUTF8(int value) {
    ASSERT(value >= 0, "Cannot encode a negative value.");
    if (value <= 0x7f) return 1;
    if (value <= 0x7ff) return 2;
    if (value <= 0xffff) return 3;
    if (value <= 0x10ffff) return 4;
    return 0;
}

static int encodeUTF8(int value, u8* bytes) {
    if (value <= 0x7f) {
        // Single byte (i.e. fits in ASCII).
        *bytes = value & 0x7f;
        return 1;
    } else if (value <= 0x7ff) {
        // Two byte sequence: 110xxxxx 10xxxxxx.
        *bytes = 0xc0 | ((value & 0x7c0) >> 6);
        bytes++;
        *bytes = 0x80 | (value & 0x3f);
        return 2;
    } else if (value <= 0xffff) {
        // Three byte sequence: 1110xxxx 10xxxxxx 10xxxxxx.
        *bytes = 0xe0 | ((value & 0xf000) >> 12);
        bytes++;
        *bytes = 0x80 | ((value & 0xfc0) >> 6);
        bytes++;
        *bytes = 0x80 | (value & 0x3f);
        return 3;
    } else if (value <= 0x10ffff) {
        // Four byte sequence: 11110xxx 10xxxxxx 10xxxxxx 10xxxxxx.
        *bytes = 0xf0 | ((value & 0x1c0000) >> 18);
        bytes++;
        *bytes = 0x80 | ((value & 0x3f000) >> 12);
        bytes++;
        *bytes = 0x80 | ((value & 0xfc0) >> 6);
        bytes++;
        *bytes = 0x80 | (value & 0x3f);
        return 4;
    }
    // Invalid Unicode value. See: http://tools.ietf.org/html/rfc3629
    UNREACHABLE();
    return 0;
}

/************************************************************************
 * LEXING
 ************************************************************************
*/

// The table of reserved words and their associated token types.
SIGIL_CODE const Keyword Lexer::keywords[] = {
    {"break", 5, TokenType::BREAK},
    {"continue", 8, TokenType::CONTINUE},
    {"class", 5, TokenType::CLASS},
    {"construct", 9, TokenType::CONSTRUCT},
    {"else", 4, TokenType::ELSE},
    {"false", 5, TokenType::FALSE},
    {"for", 3, TokenType::FOR},
    {"foreign", 7, TokenType::FOREIGN},
    {"if", 2, TokenType::IF},
    {"import", 6, TokenType::IMPORT},
    {"as", 2, TokenType::AS},
    {"in", 2, TokenType::IN},
    {"is", 2, TokenType::IS},
    {"null", 4, TokenType::NIL},
    {"return", 6, TokenType::RETURN},
    {"static", 6, TokenType::STATIC},
    {"super", 5, TokenType::SUPER},
    {"this", 4, TokenType::THIS},
    {"true", 4, TokenType::TRUE},
    {"var", 3, TokenType::VAR},
    {"while", 5, TokenType::WHILE},
    {NULL, 0, TokenType::TOKEN_EOF}  // Sentinel to mark the end of the array.
};

SIGIL_CODE Lexer::Lexer(const char* source, bool printErrors): source(source), tokenStart(source), currentChar(source), printErrors(printErrors) {
    for(int i=0; i<Lexer::MAX_INTERPOLATION_NESTING; i++) 
        this->parens[i] = 0;
};

SIGIL_CODE void Lexer::printError(int line, std::string_view str) {
    this->hasError = true;
    if (!this->printErrors) return;
    // Only report errors if there is a ErrorFn to handle them.
    // if (this->vm->config.errorFn == NULL) return;
    // std::string& module = this->module->name;
    // this->vm->config.errorFn(LangResult::COMPILE_ERROR, module_name, line, str);
}

SIGIL_CODE void Lexer::lexError(std::string_view mes) {
    printError(this->currentLine, std::string("Error").append(mes));
}

SIGIL_CODE char Lexer::nextChar(bool peek, int next) {
    if (*this->currentChar == '\0') return '\0';
    char c = *(this->currentChar + next);
    if (!peek) {
        this->currentChar++;
        if (c == '\n') this->currentLine++;
    }
    return c;
}

SIGIL_CODE bool Lexer::matchChar(char c) {
    return (this->nextChar(true) == c) ? bool(this->nextChar()) : false;
}

SIGIL_CODE void Lexer::makeToken(TokenType type) {
    this->next.type = type;
    this->next.length = (int)(this->currentChar - this->tokenStart);
    this->next.str = std::string_view(this->tokenStart, this->next.length);
    this->next.line = this->currentLine;
    // Make line tokens appear on the line containing the "\n".
    if (this->next.type == TokenType::LINE) this->next.line--;
}

SIGIL_CODE void Lexer::twoCharToken(char c, TokenType two, TokenType one) {
    this->makeToken(this->matchChar(c) ? two : one);
}

SIGIL_CODE void Lexer::skipBlockComment() {
    int nesting = 1;
    while (nesting > 0) {
        if (this->nextChar(true) == '\0') {
            this->lexError("Unterminated block comment.");
            return;
        }
        if (this->nextChar(true)== '/' && this->nextChar(true, 1) == '*') {
            this->nextChar();
            this->nextChar();
            nesting++;
            continue;
        }
        if (this->nextChar(true) == '*' && this->nextChar(true, 1) == '/') {
            this->nextChar();
            this->nextChar();
            nesting--;
            continue;
        }
        // Regular comment character.
        this->nextChar();
    }
}

SIGIL_CODE int Lexer::readHexDigit() {
    char c = this->nextChar();
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    // Don't consume it if it isn't expected. Keeps us from reading past the end
    // of an unterminated string.
    this->currentChar--;
    return -1;
}

SIGIL_CODE void Lexer::makeNumber(bool isHex) {
    errno = 0;
    if (isHex) {
        this->next.value = LexValue(LexValue::LexType::NUMBER, (double) std::stoll(this->tokenStart, NULL, 16));
    } else {
        this->next.value = LexValue(LexValue::LexType::NUMBER, std::stod(this->tokenStart, NULL));
    }
    if (errno == ERANGE) {
        this->lexError(std::format("Number literal was too large ({}).", sizeof(long int)));
        this->next.value = LexValue(LexValue::LexType::NUMBER, 0.0);
    }
    // We don't check that the entire token is consumed after calling strtoll()
    // or std::stod() because we've already scanned it ourselves and know it's valid.
    this->makeToken(TokenType::NUMBER);
}

SIGIL_CODE void Lexer::readHexNumber() {
    // Skip past the `x` used to denote a hexadecimal literal.
    this->nextChar();
    // Iterate over all the valid hexadecimal digits found.
    while (this->readHexDigit() != -1) continue;
    this->makeNumber(true);
}

SIGIL_CODE void Lexer::readNumber() {
    while (isDigit(this->nextChar(true))) this->nextChar();
    // See if it has a floating point. Make sure there is a digit after the "."
    // so we don't get confused by method calls on number literals.
    if (this->nextChar(true) == '.' && isDigit(this->nextChar(true, 1))) {
        this->nextChar();
        while (isDigit(this->nextChar(true))) this->nextChar();
    }
    // See if the number is in scientific notation.
    if (this->matchChar('e') || this->matchChar('E')) {
        // Allow a single positive/negative exponent symbol.
        if(!this->matchChar('+')) this->matchChar('-');
        if (!isDigit(this->nextChar(true))) this->lexError("Unterminated scientific notation.");
        while (isDigit(this->nextChar(true))) this->nextChar();
    }
    this->makeNumber(false);
}

SIGIL_CODE void Lexer::readName(TokenType type, char firstChar) {
    while (isName(this->nextChar(true)) || isDigit(this->nextChar(true)));
    // Update the type if it's a keyword.
    size_t length = this->currentChar - this->tokenStart;
    for (int i = 0; keywords[i].identifier != NULL; i++) {
        if (length == keywords[i].length &&
            memcmp(this->tokenStart, keywords[i].identifier, length) == 0) {
            type = keywords[i].tokenType;
            break;
        }
    }
    this->next.value = LexValue(LexValue::LexType::STRING, std::string(this->tokenStart, length));
    this->makeToken(type);
}

SIGIL_CODE int Lexer::readHexEscape(int digits, const char* description) {
    int value = 0;
    for (int i = 0; i < digits; i++) {
        if (this->nextChar(true) == '"' || this->nextChar(true) == '\0') {
            this->lexError(std::format("Incomplete {} escape sequence.", description));

            // Don't consume it if it isn't expected. Keeps us from reading past the
            // end of an unterminated string.
            this->currentChar--;
            break;
        }
        int digit = this->readHexDigit();
        if (digit == -1) {
            this->lexError(std::format("Invalid {} escape sequence.", description));
            break;
        }
        value = (value * 16) | digit;
    }
    return value;
}

SIGIL_CODE void Lexer::readUnicodeEscape(std::string& string, int length) {
    int value = this->readHexEscape(length, "Unicode");
    // Grow the buffer enough for the encoded result.
    int numBytes = encodeNumBytesUTF8(value);
    if (numBytes != 0) {
        for(int i = 0; i < numBytes; i++) string.append("0");
        encodeUTF8(value, (u8*) string.data() + string.length() - numBytes);
    }
}

SIGIL_CODE void Lexer::readRawString() {
    std::string string;
    TokenType type = TokenType::STRING;
    // consume the second and third "
    this->nextChar();
    this->nextChar();
    int skipStart = 0;
    int firstNewline = -1;
    int skipEnd = -1;
    int lastNewline = -1;
    for (;;) {
        char c = this->nextChar();
        char c1 = this->nextChar(true);
        char c2 = this->nextChar(true, 1);
        if (c == '\r') continue;
        if (c == '\n') {
            lastNewline = string.length();
            skipEnd = lastNewline;
            firstNewline = firstNewline == -1 ? string.length() : firstNewline;
        }
        if (c == '"' && c1 == '"' && c2 == '"') break;
        bool isWhitespace = c == ' ' || c == '\t';
        skipEnd = c == '\n' || isWhitespace ? skipEnd : -1;
        // If we haven't seen a newline or other character yet,
        // and still seeing whitespace, count the characters
        // as skippable till we know otherwise
        bool skippable = skipStart != -1 && isWhitespace && firstNewline == -1;
        skipStart = skippable ? string.length() + 1 : skipStart;
        // We've counted leading whitespace till we hit something else,
        // but it's not a newline, so we reset skipStart since we need these characters
        if (firstNewline == -1 && !isWhitespace && c != '\n') skipStart = -1;
        if (c == '\0' || c1 == '\0' || c2 == '\0') {
            this->lexError("Unterminated raw string.");
            // Don't consume it if it isn't expected. Keeps us from reading past the
            // end of an unterminated string.
            this->currentChar--;
            break;
        }
        string += c;
    }
    // consume the second and third "
    this->nextChar();
    this->nextChar();
    int offset = 0;
    int count = string.length();
    if (firstNewline != -1 && skipStart == firstNewline) offset = firstNewline + 1;
    if (lastNewline != -1 && skipEnd == lastNewline) count = lastNewline;
    count -= (offset > count) ? count : offset;
    this->next.value = LexValue(LexValue::LexType::STRING, string.substr(offset, count));
    this->makeToken(type);
}

// Finishes lexing a string literal.
SIGIL_CODE void Lexer::readString() {
    std::string string = "";
    TokenType type = TokenType::STRING;
    for (;;) {
        char c = this->nextChar();
        if (c == '"') break;
        if (c == '\r') continue;
        if (c == '\0') {
            this->lexError("Unterminated string.");
            // Don't consume it if it isn't expected. Keeps us from reading past the
            // end of an unterminated string.
            this->currentChar--;
            break;
        }
        if (c == '%') {
            if (this->numParens < Lexer::MAX_INTERPOLATION_NESTING) {
                if (this->nextChar() != '(') this->lexError("Expect '(' after '%%'.");
                this->parens[this->numParens++] = 1;
                type = TokenType::INTERPOLATION;
                break;
            }
            this->lexError(std::format("Interpolation may only nest {} levels deep.",
                     Lexer::MAX_INTERPOLATION_NESTING));
        }
        if (c == '\\') {
            switch (this->nextChar()) {
                case '"': string += '"'; break;
                case '\\': string += '\\'; break;
                case '%': string += '%'; break;
                case '0': string += '\0'; break;
                case 'a': string += '\a'; break;
                case 'b': string += '\b'; break;
                case 'e': string += '\33'; break;
                case 'f': string += '\f'; break;
                case 'n': string += '\n'; break;
                case 'r': string += '\r'; break;
                case 't': string += '\t'; break;
                case 'v': string += '\v'; break;
                case 'u':
                    this->readUnicodeEscape(string, 4);
                    break;
                case 'U':
                    this->readUnicodeEscape(string, 8);
                    break;
                case 'x':
                    string += (u8)this->readHexEscape(2, "byte");
                    break;
                default:
                    this->lexError(std::format("Invalid escape character '{}'.", *(this->currentChar - 1)));
                    break;
            }
        } else {
            string += c;
        }
    }
    this->next.value = LexValue(LexValue::LexType::STRING, string);
    this->makeToken(type);
}

SIGIL_CODE void Lexer::nextToken() {
    this->previous = this->current;
    this->current = this->next;
    // If we are out of tokens, don't try to tokenize any more. We *do* still
    // copy the TokenType::TOKEN_EOF to previous so that code that expects it to be consumed
    // will still work.
    if (this->next.type == TokenType::TOKEN_EOF) return;
    if (this->current.type == TokenType::TOKEN_EOF) return;
    while (this->nextChar(true) != '\0') {
        this->tokenStart = this->currentChar;
        char c = this->nextChar();
        switch (c) {
            case '(':
                // If we are inside an interpolated expression, count the unmatched "(".
                if (this->numParens > 0) this->parens[this->numParens - 1]++;
                this->makeToken(TokenType::LEFT_PAREN);
                return;
            case ')':
                // If we are inside an interpolated expression, count the ")".
                if (this->numParens > 0 &&
                    --this->parens[this->numParens - 1] == 0) {
                    // This is the final ")", so the interpolation expression has ended.
                    // This ")" now begins the next section of the template string.
                    this->numParens--;
                    this->readString();
                    return;
                }
                this->makeToken(TokenType::RIGHT_PAREN);
                return;
            case '[': this->makeToken(TokenType::LEFT_BRACKET); return;
            case ']': this->makeToken(TokenType::RIGHT_BRACKET); return;
            case '{': this->makeToken(TokenType::LEFT_BRACE); return;
            case '}': this->makeToken(TokenType::RIGHT_BRACE); return;
            case ':': this->makeToken(TokenType::COLON); return;
            case ',': this->makeToken(TokenType::COMMA); return;
            case '*': this->makeToken(TokenType::STAR); return;
            case '%': this->makeToken(TokenType::PERCENT); return;
            case '#': {
                // Ignore shebang on the first line.
                if (this->currentLine == 1 && this->nextChar(true) == '!' && this->nextChar(true, 1) == '/') {
                    while (this->nextChar(true) != '\n' && this->nextChar(true) != '\0') this->nextChar();
                    break;
                }
                // Otherwise we treat it as a token
                this->makeToken(TokenType::HASH);
                return;
            }
            case '^': this->makeToken(TokenType::CARET); return;
            case '+': this->makeToken(TokenType::PLUS); return;
            case '-': this->makeToken(TokenType::MINUS); return;
            case '~': this->makeToken(TokenType::TILDE); return;
            case '?': this->makeToken(TokenType::QUESTION); return;
            case '|':
                this->twoCharToken('|', TokenType::PIPEPIPE, TokenType::PIPE);
                return;
            case '&':
                this->twoCharToken('&', TokenType::AMPAMP, TokenType::AMP);
                return;
            case '=':
                this->twoCharToken('=', TokenType::EQEQ, TokenType::EQ);
                return;
            case '!':
                this->twoCharToken('=', TokenType::BANGEQ, TokenType::BANG);
                return;
            case '.':
                if (this->matchChar('.')) {
                    this->twoCharToken('.', TokenType::DOTDOTDOT, TokenType::DOTDOT);
                    return;
                }
                this->makeToken(TokenType::DOT);
                return;
            case '/':
                if (this->matchChar('/')) {
                    while (this->nextChar(true) != '\n' && this->nextChar(true) != '\0') this->nextChar();
                    break;
                }
                if (this->matchChar('*')) {
                    this->skipBlockComment();
                    break;
                }
                this->makeToken(TokenType::SLASH);
                return;
            case '<':
                if (this->matchChar('<')) this->makeToken(TokenType::LTLT);
                else this->twoCharToken('=', TokenType::LTEQ, TokenType::LT);
                return;

            case '>':
                if (this->matchChar('>')) this->makeToken(TokenType::GTGT);
                else this->twoCharToken('=', TokenType::GTEQ, TokenType::GT);
                return;
            case '\n': this->makeToken(TokenType::LINE); return;
            case ' ':
            case '\r':
            case '\t':
                // Skip forward until we run out of whitespace.
                while (this->nextChar(true) == ' ' ||
                       this->nextChar(true) == '\r' ||
                       this->nextChar(true) == '\t') {
                    this->nextChar();
                }
                break;
            case '"': {
                if (this->nextChar(true) == '"' && this->nextChar(true, 1) == '"') {
                    this->readRawString();
                    return;
                }
                this->readString();
                return;
            }
            case '_':
                this->readName(this->nextChar(true) == '_' ? TokenType::STATIC_FIELD : TokenType::FIELD, c);
                return;
            case '0':
                if (this->nextChar(true) == 'x') {
                    this->readHexNumber();
                    return;
                }
                this->readNumber();
                return;
            default:
                if (isName(c)) this->readName(TokenType::NAME, c);
                else if (isDigit(c)) this->readNumber();
                else {
                    if (c >= 32 && c <= 126) {
                        this->lexError(std::format("Invalid character '{}'.", c));
                    } else {
                        // Don't show non-ASCII values since we didn't UTF-8 decode the
                        // bytes. Since there are no non-ASCII byte values that are
                        // meaningful code units, the lexer works on raw bytes,
                        // even though the source code and console output are UTF-8.
                        this->lexError(std::format("Invalid byte 0x{}.", (u8)c));
                    }
                    this->next.type = TokenType::ERROR;
                    this->next.length = 0;
                }
                return;
        }
    }
    // If we get here, we're out of source, so just make EOF tokens.
    this->tokenStart = this->currentChar;
    this->makeToken(TokenType::TOKEN_EOF);
}

/************************************************************************
 * PARSING
 ************************************************************************
*/

SIGIL_CODE Parser::Parser(const char* source, bool printErrors): lexer(source, printErrors) {
    this->current = &lexer.current;
    this->previous = &lexer.previous;
    this->next = &lexer.next;
}

SIGIL_CODE void Parser::nextToken() {
    this->lexer.nextToken();
}

SIGIL_CODE TokenType Parser::peek() {
    return this->lexer.current.type;
}

SIGIL_CODE TokenType Parser::peekNext() {
    return this->lexer.next.type;
}

SIGIL_CODE bool Parser::match(TokenType expected) {
    if (this->peek() != expected) return false;
    this->nextToken();
    return true;
}

SIGIL_CODE void Parser::consume(TokenType expected, std::string_view errorMessage) {
    this->nextToken();
    if (this->lexer.previous.type != expected) {
        this->parseError(errorMessage);
        // If the next token is the one we want, assume the current one is just a
        // spurious error and discard it to minimize the number of cascaded errors.
        if (this->lexer.current.type == expected) this->nextToken();
    }
}

SIGIL_CODE bool Parser::matchLine() {
    if (!this->match(TokenType::LINE)) return false;
    while (this->match(TokenType::LINE));
    return true;
}

SIGIL_CODE void Parser::ignoreNewlines() {
    this->matchLine();
}

SIGIL_CODE void Parser::consumeLine(std::string_view errorMessage) {
    this->consume(TokenType::LINE, errorMessage);
    this->ignoreNewlines();
}

SIGIL_CODE void Parser::allowLineBeforeDot() {
    if (this->peek() == TokenType::LINE && this->peekNext() == TokenType::DOT) {
        this->nextToken();
    }
}

SIGIL_CODE LexValue Parser::consumeLiteral(std::string_view message) {
    if(this->match(TokenType::FALSE))  return LexValue{LexValue::LexType::BOOL, false};
    if(this->match(TokenType::TRUE))   return LexValue{LexValue::LexType::BOOL, true};
    if(this->match(TokenType::NUMBER)) return this->previous->value;
    if(this->match(TokenType::STRING)) return this->previous->value;
    if(this->match(TokenType::NAME))   return this->previous->value;
    this->parseError(message);
    this->nextToken();
    return LexValue{LexValue::LexType::NIL, 0.0};
}

SIGIL_CODE int Parser::getLine() {
    return this->lexer.previous.line;
}

SIGIL_CODE bool Parser::hasError() {
    return this->lexer.hasError;
}

SIGIL_CODE void Parser::parseError(std::string_view error) {
    Token* token = &this->lexer.previous;
    // If the parse error was caused by an error token, the lexer has already
    // reported it.
    if (token->type == TokenType::ERROR) return;
    if (token->type == TokenType::LINE) 
        this->lexer.printError(token->line, std::string("Error at newline").append(error));
    else if (token->type == TokenType::TOKEN_EOF) 
        this->lexer.printError(token->line, std::string("Error at end of file").append(error));
    else 
        this->lexer.printError(token->line, std::format("Error at '{}'", token->str).append(error));
}

} // namespace