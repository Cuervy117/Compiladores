#include "Lexer.hpp"
#include "TokenTable.hpp"

#include <cctype> // isalpha(), isdigit(), isspace(), isalnum()

namespace {

Token nullCharacter(int line) {
    return {TokenType::Unknown, std::string(1, '\0'), line, Token::Issue::NullCharacter};
}

// Las funciones de <cctype> solo aceptan valores de unsigned char (o EOF).
// Un byte de UTF-8 como 'ñ' llega como char negativo, así que se convierte antes.
bool isDigit(char c) {
    return std::isdigit(static_cast<unsigned char>(c)) != 0;
}

bool isIdentifierStart(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '$';
}

bool isIdentifierPart(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' || c == '$';
}

// Bytes de continuación de UTF-8: 10xxxxxx
bool isContinuationByte(char c) {
    return (static_cast<unsigned char>(c) & 0xC0) == 0x80;
}

}

Lexer::Lexer(const std::string& sourceCode) : source(sourceCode) {}

bool Lexer::atEnd() const {
    return pos >= source.size();
}

char Lexer::peek() const {
    return atEnd() ? '\0' : source[pos];
}

char Lexer::advance() {
    if (atEnd()) return '\0';
    char c = source[pos++];
    if (c == '\n') ++line;
    return c;
}

std::optional<Token> Lexer::skipWhitespace() {
    while (true) {
        while (std::isspace(static_cast<unsigned char>(peek()))) {
            advance();
        }

        const char next = peekNext();
        if (peek() != '/' || (next != '/' && next != '*')) return std::nullopt;

        const bool block = next == '*';
        const int commentLine = line;
        advance();
        advance();

        int nulLine = 0;
        while (!atEnd() && (block ? !(peek() == '*' && peekNext() == '/') : peek() != '\n')) {
            if (peek() == '\0' && nulLine == 0) nulLine = line;
            advance();
        }
        if (block) {
            if (atEnd()) {
                return Token{TokenType::Unknown, "/*", commentLine, Token::Issue::UnterminatedComment};
            }
            advance();
            advance();
        }
        if (nulLine != 0) return nullCharacter(nulLine);
    }
}

char Lexer::peekNext() const {
    if (pos + 1 >= source.length()) return '\0';
    return source[pos + 1];
}

// Primero saltamos espacios para que la línea guardada sea la del token
// y no la de un comentario o salto de línea anterior.
Token Lexer::getNextToken() {
    if (const auto error = skipWhitespace()) return *error;
    const int startLine = line;
    Token token = readToken();
    if (token.line == 0) token.line = startLine;
    return token;
}

Token Lexer::readToken() {
    // 1. Fin de archivo
    if (atEnd()) return {TokenType::EndOfFile, ""};
    const char c = peek();
    if (c == '\0') {
        advance();
        return nullCharacter(line);
    }

    // 2. Puntuación: siempre un solo carácter, se consulta la tabla
    if (TokenTable::isPunctuation(c)) {
        return {TokenType::Punctuation, std::string(1, advance())};
    }

    // 3. Operadores: pueden ser de uno o dos caracteres (=, ==, +=, ...)
    if (TokenTable::isOperatorChar(c)) {
        return scanOperator();
    }

    // 4. Literales de texto y carácter
    if (c == '"' || c == '\'') return scanQuotedLiteral(c);

    // 5. Constantes numéricas (10, 0.23, 1e-5, 0.23f, ...)
    if (isDigit(c) || (c == '.' && isDigit(peekNext()))) {
        std::string num = "";
        bool isFloat = false;

        while (isDigit(peek())) {
            num += advance();
        }

        if (peek() == '.') { // Parte decimal
            isFloat = true;
            num += advance(); // Consumimos el punto
            while (isDigit(peek())) {
                num += advance();
            }
        }

        if (peek() == 'e' || peek() == 'E') { // Parte exponencial
            isFloat = true;
            num += advance(); // Consumimos la 'e' o 'E'
            if (peek() == '+' || peek() == '-') { // Signo opcional
                num += advance();
            }
            while (isDigit(peek())) {
                num += advance();
            }
        }

        // Sufijo de flotante: 0.23f, 1.5F, 2.0L
        if (isFloat && (peek() == 'f' || peek() == 'F' ||
                        peek() == 'l' || peek() == 'L')) {
            num += advance();
        }

        return {TokenType::Constant, num};
    }

    // 6. Palabras clave (Keywords) e Identificadores (Variables como $a o _total)
    if (isIdentifierStart(c)) {
        std::string text = "";

        // Seguimos leyendo mientras sean letras, números, '_' o el símbolo $
        while (isIdentifierPart(peek())) {
            text += advance();
        }

        if (auto keyword = TokenTable::lookupKeyword(text)) {
            return {*keyword, text};
        }

        // Si no es palabra clave, es un identificador
        return {TokenType::Identifier, text};
    }

    // 7. Si llegamos aquí, es un carácter que no conocemos. Si es un carácter
    // de varios bytes en UTF-8 (ñ, á, €) se toma completo para que el mensaje
    // de error lo muestre bien y no medio carácter.
    std::string unknown(1, advance());
    if (static_cast<unsigned char>(unknown[0]) >= 0xC0) {
        while (!atEnd() && isContinuationByte(peek())) unknown += advance();
    }
    return {TokenType::Unknown, unknown};
}

Token Lexer::scanQuotedLiteral(char quote) {
    std::string literal(1, advance());
    int nulLine = 0;
    const auto append = [&]() {
        if (peek() == '\0' && nulLine == 0) nulLine = line;
        literal += advance();
    };

    while (!atEnd() && peek() != quote) {
        const bool escaped = peek() == '\\';
        append();
        if (escaped && !atEnd()) append();
    }
    if (!atEnd()) append();
    if (nulLine != 0) return nullCharacter(nulLine);
    return {TokenType::Constant, literal};
}

// Lee una racha de caracteres de operador
// gana el prefijo más largo que exista en la tabla ("==" antes que "="),
// y los caracteres sobrantes se devuelven al flujo.
Token Lexer::scanOperator() {
    std::string run;
    while (TokenTable::isOperatorChar(peek())) {
        run += advance();
    }

    for (std::size_t len = run.size(); len >= 1; --len) {
        std::string candidate = run.substr(0, len);
        if (TokenTable::isOperator(candidate)) {
            pos -= (run.size() - len); // devolvemos los caracteres sobrantes
            return {TokenType::Operator, candidate};
        }
    }

    // Ningún prefijo es un operador conocido: reportamos solo el primero
    pos -= (run.size() - 1);
    return {TokenType::Unknown, std::string(1, run[0])};
}

std::vector<Token> scan(const std::string& source) {
    Lexer lexer(source);
    std::vector<Token> tokens;

    Token token = lexer.getNextToken();
    while (token.type != TokenType::EndOfFile) {
        tokens.push_back(token);
        token = lexer.getNextToken();
    }

    return tokens;
}

std::string formatRubric(const std::vector<Token>& tokens) {
    std::string outputSequence = "";
    int tokenCount = 0;

    for (const Token& token : tokens) {
        // Filtramos los desconocidos, igual que antes
        if (token.type != TokenType::Unknown) {
            outputSequence += getCategoryName(token.type) + " ";
            tokenCount++;
        }
    }

    outputSequence += "\n\n";
    outputSequence += "Total of tokens: " + std::to_string(tokenCount) + "\n";
    return outputSequence;
}

// Genera una tabla más explicita
std::string formatTable(const std::vector<Token>& tokens) {
    std::vector<std::string> labels;
    labels.reserve(tokens.size());

    std::size_t lexemeWidth = std::string("LEXEMA").size();
    std::size_t typeWidth = std::string("TIPO").size();
    std::size_t unknown = 0;

    for (const Token& token : tokens) {
        std::string label = (token.type == TokenType::Unknown)
                                ? "unknown"
                                : getCategoryName(token.type);
        if (token.type == TokenType::Unknown) ++unknown;
        if (token.value.size() > lexemeWidth) lexemeWidth = token.value.size();
        if (label.size() > typeWidth) typeWidth = label.size();
        labels.push_back(label);
    }

    const std::string numHeader = "#";
    std::size_t numWidth = std::to_string(tokens.size()).size();
    if (numWidth < numHeader.size()) numWidth = numHeader.size();

    auto pad = [](const std::string& s, std::size_t width) {
        return s + std::string(width > s.size() ? width - s.size() : 0, ' ');
    };

    std::string out;
    out += pad(numHeader, numWidth) + "  " + pad("LEXEMA", lexemeWidth) + "  TIPO\n";
    out += std::string(numWidth, '-') + "  " + std::string(lexemeWidth, '-') + "  "
         + std::string(typeWidth, '-') + "\n";

    for (std::size_t i = 0; i < tokens.size(); ++i) {
        out += pad(std::to_string(i + 1), numWidth) + "  "
             + pad(tokens[i].value, lexemeWidth) + "  " + labels[i] + "\n";
    }

    out += "\nTotal of tokens: " + std::to_string(tokens.size()) + "\n";
    if (unknown > 0) {
        out += "Aviso: " + std::to_string(unknown) + " caracter(es) no reconocido(s)\n";
    }

    // Conteo por categoria: ayuda a verificar de un vistazo que nada
    // se clasifico en el grupo equivocado.
    const std::size_t CATEGORIES = 5; // Keyword..Punctuation (orden del enum)
    std::size_t counts[CATEGORIES] = {0, 0, 0, 0, 0};
    for (const Token& token : tokens) {
        const int index = static_cast<int>(token.type);
        if (index >= 0 && index < static_cast<int>(CATEGORIES)) {
            ++counts[index];
        }
    }

    out += "\nConteo por categoria:\n";
    for (std::size_t i = 0; i < CATEGORIES; ++i) {
        out += "  " + pad(getCategoryName(static_cast<TokenType>(i)), 12)
             + std::to_string(counts[i]) + "\n";
    }

    return out;
}

std::string runLexer(const std::string& source) {
    return formatRubric(scan(source));
}
