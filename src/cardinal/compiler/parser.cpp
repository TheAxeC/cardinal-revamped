#include "parser.h"

#include "compiler.h"

#include <cerrno>
#include <cstdlib>

namespace Cardinal {
// Returns true if [c] is a valid (non-initial) identifier character.
static bool isName(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

// Returns true if [c] is a digit.
static bool isDigit(char c) {
    return c >= '0' && c <= '9';
}

/************************************************************************
 * LEXING
 ************************************************************************
*/

// The table of reserved words and their associated token types.
CRD_CODE const Keyword Lexer::keywords[] = {
    {"break", 5, TOKEN_BREAK},
    {"continue", 8, TOKEN_CONTINUE},
    {"class", 5, TOKEN_CLASS},
    {"construct", 9, TOKEN_CONSTRUCT},
    {"else", 4, TOKEN_ELSE},
    {"false", 5, TOKEN_FALSE},
    {"for", 3, TOKEN_FOR},
    {"foreign", 7, TOKEN_FOREIGN},
    {"if", 2, TOKEN_IF},
    {"import", 6, TOKEN_IMPORT},
    {"as", 2, TOKEN_AS},
    {"in", 2, TOKEN_IN},
    {"is", 2, TOKEN_IS},
    {"null", 4, TOKEN_NULL},
    {"return", 6, TOKEN_RETURN},
    {"static", 6, TOKEN_STATIC},
    {"super", 5, TOKEN_SUPER},
    {"this", 4, TOKEN_THIS},
    {"true", 4, TOKEN_TRUE},
    {"var", 3, TOKEN_VAR},
    {"while", 5, TOKEN_WHILE},
    {NULL, 0, TOKEN_EOF}  // Sentinel to mark the end of the array.
};

CRD_CODE Lexer::Lexer(CardinalInterpreter* manager, ObjModule* module, const char* source, bool printErrors): module(module), source(source), tokenStart(source), currentChar(source), vm(manager), printErrors(printErrors) {
    for(int i=0; i<Lexer::MAX_INTERPOLATION_NESTING; i++) 
        this->parens[i] = 0;
};

CRD_CODE char Lexer::nextChar(bool peek, int next) {
    if (*this->currentChar == '\0') return '\0';
    char c = *(this->currentChar + next);
    if (!peek) {
        this->currentChar++;
        if (c == '\n') this->currentLine++;
    }
    return c;
}

CRD_CODE bool Lexer::matchChar(char c) {
    return (this->nextChar(true) == c) ? bool(this->nextChar()) : false;
}

CRD_CODE void Lexer::makeToken(TokenType type) {
    this->next.type = type;
    this->next.start = this->tokenStart;
    this->next.length = (int)(this->currentChar - this->tokenStart);
    this->next.line = this->currentLine;
    // Make line tokens appear on the line containing the "\n".
    if (this->next.type == TOKEN_LINE) this->next.line--;
}

CRD_CODE void Lexer::twoCharToken(char c, TokenType two, TokenType one) {
    this->makeToken(this->matchChar(c) ? two : one);
}

CRD_CODE void Lexer::skipBlockComment() {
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

CRD_CODE int Lexer::readHexDigit() {
    char c = this->nextChar();
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    // Don't consume it if it isn't expected. Keeps us from reading past the end
    // of an unterminated string.
    this->currentChar--;
    return -1;
}

CRD_CODE void Lexer::makeNumber(bool isHex) {
    errno = 0;
    if (isHex) {
        this->next.value = NUM_VAL((double)strtoll(this->tokenStart, NULL, 16));
    } else {
        this->next.value = NUM_VAL(strtod(this->tokenStart, NULL));
    }
    if (errno == ERANGE) {
        this->lexError("Number literal was too large (%d).", sizeof(long int));
        this->next.value = NUM_VAL(0);
    }
    // We don't check that the entire token is consumed after calling strtoll()
    // or strtod() because we've already scanned it ourselves and know it's valid.
    this->makeToken(TOKEN_NUMBER);
}

CRD_CODE void Lexer::readHexNumber() {
    // Skip past the `x` used to denote a hexadecimal literal.
    this->nextChar();
    // Iterate over all the valid hexadecimal digits found.
    while (this->readHexDigit() != -1) continue;
    this->makeNumber(true);
}

CRD_CODE void Lexer::readNumber() {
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

CRD_CODE void Lexer::readName(TokenType type, char firstChar) {
    Buffer<u8> string;
    string.init();
    string.write(this->vm, firstChar);
    while (isName(this->nextChar(true)) || isDigit(this->nextChar(true))) {
        string.write(this->vm, this->nextChar());
    }
    // Update the type if it's a keyword.
    size_t length = this->currentChar - this->tokenStart;
    for (int i = 0; keywords[i].identifier != NULL; i++) {
        if (length == keywords[i].length &&
            memcmp(this->tokenStart, keywords[i].identifier, length) == 0) {
            type = keywords[i].tokenType;
            break;
        }
    }
    this->next.value = ObjString::create(this->vm, (char*)string.data, string.count);
    string.clear(this->vm);
    this->makeToken(type);
}

CRD_CODE int Lexer::readHexEscape(int digits, const char* description) {
    int value = 0;
    for (int i = 0; i < digits; i++) {
        if (this->nextChar(true) == '"' || this->nextChar(true) == '\0') {
            this->lexError("Incomplete %s escape sequence.", description);

            // Don't consume it if it isn't expected. Keeps us from reading past the
            // end of an unterminated string.
            this->currentChar--;
            break;
        }
        int digit = this->readHexDigit();
        if (digit == -1) {
            this->lexError("Invalid %s escape sequence.", description);
            break;
        }
        value = (value * 16) | digit;
    }
    return value;
}

CRD_CODE void Lexer::readUnicodeEscape(Buffer<u8>* string, int length) {
    int value = this->readHexEscape(length, "Unicode");
    // Grow the buffer enough for the encoded result.
    int numBytes = UTF8Coder::encodeNumBytes(value);
    if (numBytes != 0) {
        string->fill(this->vm, 0, numBytes);
        UTF8Coder::encode(value, string->data + string->count - numBytes);
    }
}

CRD_CODE void Lexer::readRawString() {
    Buffer<u8> string;
    string.init();
    TokenType type = TOKEN_STRING;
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
            lastNewline = string.count;
            skipEnd = lastNewline;
            firstNewline = firstNewline == -1 ? string.count : firstNewline;
        }
        if (c == '"' && c1 == '"' && c2 == '"') break;
        bool isWhitespace = c == ' ' || c == '\t';
        skipEnd = c == '\n' || isWhitespace ? skipEnd : -1;
        // If we haven't seen a newline or other character yet,
        // and still seeing whitespace, count the characters
        // as skippable till we know otherwise
        bool skippable = skipStart != -1 && isWhitespace && firstNewline == -1;
        skipStart = skippable ? string.count + 1 : skipStart;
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
        string.write(this->vm, c);
    }
    // consume the second and third "
    this->nextChar();
    this->nextChar();
    int offset = 0;
    int count = string.count;
    if (firstNewline != -1 && skipStart == firstNewline) offset = firstNewline + 1;
    if (lastNewline != -1 && skipEnd == lastNewline) count = lastNewline;
    count -= (offset > count) ? count : offset;
    this->next.value = ObjString::create(this->vm,
                                           ((char*)string.data) + offset, count);
    string.clear(this->vm);
    this->makeToken(type);
}

// Finishes lexing a string literal.
CRD_CODE void Lexer::readString() {
    Buffer<u8> string;
    TokenType type = TOKEN_STRING;
    string.init();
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
                type = TOKEN_INTERPOLATION;
                break;
            }
            this->lexError("Interpolation may only nest %d levels deep.",
                     Lexer::MAX_INTERPOLATION_NESTING);
        }
        if (c == '\\') {
            switch (this->nextChar()) {
                case '"': string.write(this->vm, '"'); break;
                case '\\': string.write(this->vm, '\\'); break;
                case '%': string.write(this->vm, '%'); break;
                case '0': string.write(this->vm, '\0'); break;
                case 'a': string.write(this->vm, '\a'); break;
                case 'b': string.write(this->vm, '\b'); break;
                case 'e': string.write(this->vm, '\33'); break;
                case 'f': string.write(this->vm, '\f'); break;
                case 'n': string.write(this->vm, '\n'); break;
                case 'r': string.write(this->vm, '\r'); break;
                case 't': string.write(this->vm, '\t'); break;
                case 'v': string.write(this->vm, '\v'); break;
                case 'u':
                    this->readUnicodeEscape(&string, 4);
                    break;
                case 'U':
                    this->readUnicodeEscape(&string, 8);
                    break;
                case 'x':
                    string.write(this->vm,
                                 (u8)this->readHexEscape(2, "byte"));
                    break;
                default:
                    this->lexError("Invalid escape character '%c'.", *(this->currentChar - 1));
                    break;
            }
        } else {
            string.write(this->vm, c);
        }
    }
    this->next.value = ObjString::create(this->vm, (char*)string.data, string.count);
    string.clear(this->vm);
    this->makeToken(type);
}

CRD_CODE void Lexer::nextToken() {
    this->previous = this->current;
    this->current = this->next;
    // If we are out of tokens, don't try to tokenize any more. We *do* still
    // copy the TOKEN_EOF to previous so that code that expects it to be consumed
    // will still work.
    if (this->next.type == TOKEN_EOF) return;
    if (this->current.type == TOKEN_EOF) return;
    while (this->nextChar(true) != '\0') {
        this->tokenStart = this->currentChar;
        char c = this->nextChar();
        switch (c) {
            case '(':
                // If we are inside an interpolated expression, count the unmatched "(".
                if (this->numParens > 0) this->parens[this->numParens - 1]++;
                this->makeToken(TOKEN_LEFT_PAREN);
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
                this->makeToken(TOKEN_RIGHT_PAREN);
                return;
            case '[': this->makeToken(TOKEN_LEFT_BRACKET); return;
            case ']': this->makeToken(TOKEN_RIGHT_BRACKET); return;
            case '{': this->makeToken(TOKEN_LEFT_BRACE); return;
            case '}': this->makeToken(TOKEN_RIGHT_BRACE); return;
            case ':': this->makeToken(TOKEN_COLON); return;
            case ',': this->makeToken(TOKEN_COMMA); return;
            case '*': this->makeToken(TOKEN_STAR); return;
            case '%': this->makeToken(TOKEN_PERCENT); return;
            case '#': {
                // Ignore shebang on the first line.
                if (this->currentLine == 1 && this->nextChar(true) == '!' && this->nextChar(true, 1) == '/') {
                    while (this->nextChar(true) != '\n' && this->nextChar(true) != '\0') this->nextChar();
                    break;
                }
                // Otherwise we treat it as a token
                this->makeToken(TOKEN_HASH);
                return;
            }
            case '^': this->makeToken(TOKEN_CARET); return;
            case '+': this->makeToken(TOKEN_PLUS); return;
            case '-': this->makeToken(TOKEN_MINUS); return;
            case '~': this->makeToken(TOKEN_TILDE); return;
            case '?': this->makeToken(TOKEN_QUESTION); return;
            case '|':
                this->twoCharToken('|', TOKEN_PIPEPIPE, TOKEN_PIPE);
                return;
            case '&':
                this->twoCharToken('&', TOKEN_AMPAMP, TOKEN_AMP);
                return;
            case '=':
                this->twoCharToken('=', TOKEN_EQEQ, TOKEN_EQ);
                return;
            case '!':
                this->twoCharToken('=', TOKEN_BANGEQ, TOKEN_BANG);
                return;
            case '.':
                if (this->matchChar('.')) {
                    this->twoCharToken('.', TOKEN_DOTDOTDOT, TOKEN_DOTDOT);
                    return;
                }
                this->makeToken(TOKEN_DOT);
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
                this->makeToken(TOKEN_SLASH);
                return;
            case '<':
                if (this->matchChar('<')) this->makeToken(TOKEN_LTLT);
                else this->twoCharToken('=', TOKEN_LTEQ, TOKEN_LT);
                return;

            case '>':
                if (this->matchChar('>')) this->makeToken(TOKEN_GTGT);
                else this->twoCharToken('=', TOKEN_GTEQ, TOKEN_GT);
                return;
            case '\n': this->makeToken(TOKEN_LINE); return;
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
                this->readName(this->nextChar(true) == '_' ? TOKEN_STATIC_FIELD : TOKEN_FIELD, c);
                return;
            case '0':
                if (this->nextChar(true) == 'x') {
                    this->readHexNumber();
                    return;
                }
                this->readNumber();
                return;
            default:
                if (isName(c)) this->readName(TOKEN_NAME, c);
                else if (isDigit(c)) this->readNumber();
                else {
                    if (c >= 32 && c <= 126) {
                        this->lexError("Invalid character '%c'.", c);
                    } else {
                        // Don't show non-ASCII values since we didn't UTF-8 decode the
                        // bytes. Since there are no non-ASCII byte values that are
                        // meaningful code units, the lexer works on raw bytes,
                        // even though the source code and console output are UTF-8.
                        this->lexError("Invalid byte 0x%x.", (u8)c);
                    }
                    this->next.type = TOKEN_ERROR;
                    this->next.length = 0;
                }
                return;
        }
    }
    // If we get here, we're out of source, so just make EOF tokens.
    this->tokenStart = this->currentChar;
    this->makeToken(TOKEN_EOF);
}

/************************************************************************
 * PARSING
 ************************************************************************
*/

CRD_CODE Parser::Parser(CardinalInterpreter* vm, ObjModule* module, const char* source, bool printErrors): lexer(vm, module, source, printErrors) {
    this->current = &lexer.current;
    this->previous = &lexer.previous;
    this->next = &lexer.next;
}

CRD_CODE void Parser::nextToken() {
    this->lexer.nextToken();
}

CRD_CODE TokenType Parser::peek() {
    return this->lexer.current.type;
}

CRD_CODE TokenType Parser::peekNext() {
    return this->lexer.next.type;
}

CRD_CODE bool Parser::match(TokenType expected) {
    if (this->peek() != expected) return false;
    this->nextToken();
    return true;
}

CRD_CODE void Parser::consume(TokenType expected, const char* errorMessage) {
    this->nextToken();
    if (this->lexer.previous.type != expected) {
        this->parseError(errorMessage);
        // If the next token is the one we want, assume the current one is just a
        // spurious error and discard it to minimize the number of cascaded errors.
        if (this->lexer.current.type == expected) this->nextToken();
    }
}

CRD_CODE bool Parser::matchLine() {
    if (!this->match(TOKEN_LINE)) return false;
    while (this->match(TOKEN_LINE));
    return true;
}

CRD_CODE void Parser::ignoreNewlines() {
    this->matchLine();
}

CRD_CODE void Parser::consumeLine(const char* errorMessage) {
    this->consume(TOKEN_LINE, errorMessage);
    this->ignoreNewlines();
}

CRD_CODE void Parser::allowLineBeforeDot() {
    if (this->peek() == TOKEN_LINE && this->peekNext() == TOKEN_DOT) {
        this->nextToken();
    }
}

CRD_CODE Value Parser::consumeLiteral(const char* message) {
    if(this->match(TOKEN_FALSE))  return FALSE_VAL;
    if(this->match(TOKEN_TRUE))   return TRUE_VAL;
    if(this->match(TOKEN_NUMBER)) return this->previous->value;
    if(this->match(TOKEN_STRING)) return this->previous->value;
    if(this->match(TOKEN_NAME))   return this->previous->value;
    this->parseError(message);
    this->nextToken();
    return NULL_VAL;
}

CRD_CODE bool Parser::matchAttribute(Compiler* comp) {
    if(this->match(TOKEN_HASH)) {
        comp->numAttributes++;
        bool runtimeAccess = this->match(TOKEN_BANG);
        if(this->match(TOKEN_NAME)) {
            Value group = this->previous->value;
            TokenType ahead = this->peek();
            if(ahead == TOKEN_EQ || ahead == TOKEN_LINE) {
                Value key = group;
                Value value = NULL_VAL;
                if(this->match(TOKEN_EQ)) value = this->consumeLiteral("Expect a Bool, Num, String or Identifier literal for an attribute value.");
                if(runtimeAccess) comp->addToAttributeGroup(NULL_VAL, key, value);
            } else if(this->match(TOKEN_LEFT_PAREN)) {
                this->ignoreNewlines();
                if(this->match(TOKEN_RIGHT_PAREN)) this->parseError("Expected attributes in group, group cannot be empty.");
                else {
                    while(this->peek() != TOKEN_RIGHT_PAREN) {
                        this->consume(TOKEN_NAME, "Expect name for attribute key.");
                        Value key = this->previous->value;
                        Value value = NULL_VAL;
                        if(this->match(TOKEN_EQ)) {
                            value = this->consumeLiteral("Expect a Bool, Num, String or Identifier literal for an attribute value.");
                        }
                        if(runtimeAccess) comp->addToAttributeGroup(group, key, value);
                        this->ignoreNewlines();
                        if(!this->match(TOKEN_COMMA)) break;
                        this->ignoreNewlines();
                    }
                    this->ignoreNewlines();
                    this->consume(TOKEN_RIGHT_PAREN, "Expected ')' after grouped attributes.");
                }
            }
            else this->parseError("Expect an equal, newline or grouping after an attribute key.");
        }
        else this->parseError("Expect an attribute definition after #.");
        this->consumeLine("Expect newline after attribute.");
        return true;
    }
    return false;
}

CRD_CODE int Parser::getLine() {
    return this->lexer.previous.line;
}

CRD_CODE bool Parser::hasError() {
    return this->lexer.hasError;
}
} // namespace Cardinal