#include "javascript.h"

#include "brackets.h"
#include "tool.h"

#include <QRegularExpression>

#include <algorithm>
#include <array>

namespace caki::javascript {
namespace {

enum Kind { Start, Opening, Closing, Word, Reserved, String, Operator, Dot, Semicolon, Comma, End };

struct Token {
    QString text;
    Kind kind;
    qsizetype offset;
    bool newline = false; // line break between the previous token and this one
    bool spaced = false; // anything at all between the previous token and this one
    QStringList comments = {}; // those before it that are kept
    bool closed = true; // false for a string without an end
    bool headerEnd = false; // the ")" of if (...), for (...), function (...) and so on
    bool beforeRegExp = false; // the ")" of if, for and while
};

bool isOneOf(QStringView text, std::initializer_list<QLatin1StringView> words)
{
    return std::ranges::any_of(words, [&](QLatin1StringView word) {
        return word == text;
    });
}

bool isDigit(QChar c)
{
    return c >= u'0' && c <= u'9';
}

bool isLineBreak(QChar c)
{
    return c == u'\n' || c == u'\r' || c == QChar::LineSeparator || c == QChar::ParagraphSeparator;
}

/// Splits code into tokens. The rules, such as where a "/" starts a regular
/// expression, follow the tokenizer of js-beautify (MIT, see LICENSES/).
class Tokenizer
{
public:
    explicit Tokenizer(const QString &text)
        : m_text(text)
    {
    }

    std::vector<Token> run()
    {
        std::vector<size_t> opened;
        while (m_tokens.empty() || m_tokens.back().kind != End) {
            const qsizetype start = m_at;
            const QStringList comments = skip();
            const QStringView between = QStringView(m_text).sliced(start, m_at - start);
            Token token = read();
            token.newline = std::ranges::any_of(between, isLineBreak);
            token.spaced = !between.isEmpty();
            token.comments = comments;
            if (token.text == "("_L1) {
                opened.push_back(m_tokens.size());
            } else if (token.text == ")"_L1 && !opened.empty()) {
                const size_t index = opened.back();
                opened.pop_back();
                token.headerEnd = isHeader(index);
                token.beforeRegExp = index > 0 && m_tokens[index - 1].kind == Reserved && isOneOf(m_tokens[index - 1].text, {"if"_L1, "while"_L1, "for"_L1});
            }
            m_tokens.push_back(std::move(token));
        }
        return std::move(m_tokens);
    }

private:
    QChar peek(qsizetype ahead = 0) const
    {
        return m_at + ahead < m_text.size() ? m_text[m_at + ahead] : QChar();
    }

    bool atEnd() const
    {
        return m_at >= m_text.size();
    }

    bool startsWith(QLatin1StringView text) const
    {
        return QStringView(m_text).sliced(m_at).startsWith(text);
    }

    const Token &previous() const
    {
        static const Token start{{}, Start, 0};
        return m_tokens.empty() ? start : m_tokens.back();
    }

    /// The token text from the offset up to here
    QString since(qsizetype start) const
    {
        return m_text.sliced(start, m_at - start);
    }

    void skipLine()
    {
        while (!atEnd() && !isLineBreak(peek())) {
            ++m_at;
        }
    }

    /// Skips whitespace and comments and returns the comments to keep.
    QStringList skip()
    {
        QStringList kept;
        while (!atEnd()) {
            const qsizetype start = m_at;
            if (peek().isSpace() || peek() == QChar::ByteOrderMark) {
                ++m_at;
            } else if (startsWith("//"_L1)) {
                skipLine();
            } else if (startsWith("/*"_L1)) {
                const qsizetype end = m_text.indexOf("*/"_L1, m_at + 2);
                if (end < 0) {
                    throw ToolError(_("Unterminated comment"), m_text, m_at);
                }
                m_at = end + 2;
                if (m_text[start + 2] == u'!') {
                    kept.append(since(start));
                }
            } else if (m_at == 0 && startsWith("#!"_L1)) {
                skipLine();
                kept.append(since(start) + u'\n');
            } else if (m_tokens.empty() && startsWith("<!--"_L1)) {
                skipLine();
                m_inHtmlComment = true;
            } else if (m_inHtmlComment && startsWith("-->"_L1)) {
                m_at += 3;
                m_inHtmlComment = false;
            } else {
                break;
            }
        }
        return kept;
    }

    Token read()
    {
        const qsizetype start = m_at;
        const auto token = [&](Kind kind, qsizetype length = 0) {
            m_at += length;
            return Token{since(start), kind, start};
        };

        if (atEnd()) {
            return token(End);
        }
        const QChar c = peek();
        if (c == u'"' || c == u'\'' || c == u'`') {
            ++m_at;
            skipString(c);
            const bool closed = peek() == c;
            Token result = token(String, closed);
            result.closed = closed;
            return result;
        }
        if (c == u'#' && peek(1) == u'{') {
            return token(Opening, 2);
        }
        if (skipIdentifier()) {
            return token(isReserved(since(start)));
        }
        if (skipNumber()) {
            return token(Word);
        }
        if (QStringView(u"([{").contains(c)) {
            return token(Opening, 1);
        }
        if (QStringView(u")]}").contains(c)) {
            return token(Closing, 1);
        }
        if (c == u';') {
            return token(Semicolon, 1);
        }
        if (c == u',') {
            return token(Comma, 1);
        }
        if (c == u'.' && peek(1) != u'.') {
            return token(Dot, 1);
        }
        if (c == u'/' && allowsRegExp()) {
            skipRegExp();
            return token(String);
        }
        if (c == u'<' && allowsRegExp() && skipJsx()) {
            return token(String);
        }
        if (startsWith("?."_L1) && !isDigit(peek(2))) {
            return token(Dot, 2);
        }
        static constexpr std::array operators{
            ">>>="_L1, "..."_L1, ">>="_L1, "<<="_L1, "==="_L1, ">>>"_L1, "!=="_L1, "**="_L1, "&&="_L1, "?\?="_L1, "||="_L1, "=>"_L1, "^="_L1, "::"_L1,
            "/="_L1,   "<<"_L1,  "<="_L1,  "=="_L1,  "&&"_L1,  "-="_L1,  ">="_L1,  ">>"_L1,  "!="_L1,  "--"_L1,  "+="_L1,  "**"_L1, "||"_L1, "??"_L1,
            "++"_L1,   "%="_L1,  "&="_L1,  "*="_L1,  "|="_L1,  "|>"_L1,  "="_L1,   "!"_L1,   "?"_L1,   ">"_L1,   "<"_L1,   ":"_L1,  "/"_L1,  "^"_L1,
            "-"_L1,    "+"_L1,   "*"_L1,   "&"_L1,   "%"_L1,   "~"_L1,   "|"_L1,
        };
        for (const auto text : operators) {
            if (startsWith(text)) {
                return token(Operator, text.size());
            }
        }
        throw ToolError(_("Unexpected character"), m_text, start);
    }

    bool skipIdentifier()
    {
        static const QRegularExpression escape(uR"(\\u(?:[0-9a-fA-F]{4}|\{[0-9a-fA-F]+\}))"_s);
        const qsizetype start = m_at;
        while (!atEnd()) {
            const QChar c = peek();
            if (c == u'\\') {
                const auto match = escape.match(m_text, m_at, QRegularExpression::NormalMatch, MatchOptions);
                if (!match.hasMatch()) {
                    break;
                }
                m_at = match.capturedEnd();
                continue;
            }
            const bool pair = c.isHighSurrogate();
            const char32_t character = pair ? QChar::surrogateToUcs4(c, peek(1)) : c.unicode();
            const auto category = QChar::category(character);
            const bool letter = QChar::isLetter(character) || category == QChar::Number_Letter || character == U'_' || character == U'$';
            const bool first = character == U'#' || character == U'@';
            const bool later = QChar::isDigit(character) || category == QChar::Mark_NonSpacing || category == QChar::Mark_SpacingCombining
                || category == QChar::Punctuation_Connector || character == U'\u200C' || character == U'\u200D';
            if (!letter && !(m_at == start ? first : later)) {
                break;
            }
            m_at += pair ? 2 : 1;
        }
        return m_at > start;
    }

    Kind isReserved(const QString &word) const
    {
        static const QSet<QString> reserved{
            u"continue"_s, u"try"_s,    u"throw"_s,    u"return"_s, u"var"_s,   u"let"_s,    u"const"_s, u"if"_s,    u"switch"_s,
            u"case"_s,     u"default"_s, u"for"_s,     u"while"_s,  u"break"_s, u"function"_s, u"import"_s, u"export"_s, u"do"_s,
            u"in"_s,       u"of"_s,     u"else"_s,     u"get"_s,    u"set"_s,   u"new"_s,    u"catch"_s, u"finally"_s, u"typeof"_s,
            u"yield"_s,    u"async"_s,  u"await"_s,    u"from"_s,   u"as"_s,    u"class"_s,  u"extends"_s,
        };
        const Token &before = previous();
        if (before.kind == Dot || (before.kind == Reserved && isOneOf(before.text, {"get"_L1, "set"_L1})) || !reserved.contains(word)) {
            return Word;
        }
        const bool isOperator = isOneOf(word, {"in"_L1, "of"_L1}) && (before.kind == Word || before.kind == String);
        return isOperator ? Operator : Reserved;
    }

    bool skipNumber()
    {
        static const QRegularExpression number(
            uR"(0[xX][0-9a-fA-F_]*n?|0[oO][0-7_]*n?|0[bB][01_]*n?|[0-9][0-9_]*n|(?:\.[0-9][0-9_]*|[0-9][0-9_]*\.?[0-9_]*)(?:[eE][+-]?[0-9_]+)?)"_s);
        if (!isDigit(peek()) && !(peek() == u'.' && isDigit(peek(1)))) {
            return false;
        }
        m_at = number.match(m_text, m_at, QRegularExpression::NormalMatch, MatchOptions).capturedEnd();
        return true;
    }

    /// Goes to the end of a string or template, without its closing quote.
    void skipString(QChar quote)
    {
        const bool multiline = quote == u'`' || quote == u'}';
        while (!atEnd() && peek() != quote) {
            if (peek() == u'\\') {
                m_at += 2;
            } else if (!multiline && (peek() == u'\n' || peek() == u'\r')) {
                return;
            } else if (quote == u'`' && startsWith("${"_L1)) {
                m_at += 2;
                nested(u'}');
            } else if (quote == u'}' && peek() == u'`') {
                ++m_at;
                nested(u'`');
            } else {
                ++m_at;
            }
        }
        m_at = qMin(m_at, m_text.size());
    }

    void nested(QChar quote)
    {
        if (++m_depth > 200) {
            throw ToolError(_("The document is nested too deeply."));
        }
        skipString(quote);
        --m_depth;
        m_at = qMin(m_at + 1, m_text.size());
    }

    bool allowsRegExp() const
    {
        const Token &before = previous();
        switch (before.kind) {
        case Reserved:
            return isOneOf(before.text, {"return"_L1, "case"_L1, "throw"_L1, "else"_L1, "do"_L1, "typeof"_L1, "yield"_L1});
        case Closing:
            return before.text == "}"_L1 || before.beforeRegExp;
        case Word:
        case String:
        case Dot:
            return false;
        default:
            return true;
        }
    }

    void skipRegExp()
    {
        bool inClass = false;
        for (++m_at; !atEnd() && !isLineBreak(peek()) && (inClass || peek() != u'/'); ++m_at) {
            if (peek() == u'\\') {
                if (m_at + 1 < m_text.size() && !isLineBreak(peek(1))) {
                    ++m_at;
                }
            } else if (peek() == u'[') {
                inClass = true;
            } else if (peek() == u']') {
                inClass = false;
            }
        }
        if (peek() == u'/') {
            ++m_at;
            skipIdentifier();
        }
    }

    bool skipJsx()
    {
        static const QRegularExpression tagPattern(QStringLiteral(
            R"([\s\S]*?<(\/?)([-a-zA-Z:0-9_.]+|{[^}]+?}|!\[CDATA\[[^\]]*?\]\]|))"
            R"((\s*{[^}]+?}|\s+[-a-zA-Z:0-9_.]+|\s+[-a-zA-Z:0-9_.]+\s*=\s*('[^']*'|"[^"]*"|{([^{}]|{[^}]+?})+?}))*\s*(\/?)\s*>)"));
        const auto nextTag = [&] {
            return tagPattern.match(m_text, m_at, QRegularExpression::NormalMatch, MatchOptions);
        };
        QRegularExpressionMatch tag = nextTag();
        if (!tag.hasMatch() || !tag.capturedView(1).isEmpty()) {
            return false;
        }
        const QString root = tag.captured(2);
        int depth = 0;
        for (; tag.hasMatch(); tag = nextTag()) {
            const bool alone = !tag.capturedView(6).isEmpty() || tag.capturedView(2).startsWith("![CDATA["_L1);
            if (!alone && (tag.capturedView(2) == root || root.startsWith(u'{'))) {
                depth += tag.capturedView(1).isEmpty() ? 1 : -1;
            }
            m_at = tag.capturedEnd();
            if (depth <= 0) {
                return true;
            }
        }
        m_at = m_text.size(); // Not closed correctly; keep the rest as it is.
        return true;
    }

    /// Whether the "(" at the index belongs to if (, function (, function name (,
    /// function* name (, for await ( and so on.
    bool isHeader(size_t index) const
    {
        const auto word = [&](size_t back) {
            return back <= index ? QStringView(m_tokens[index - back].text) : QStringView();
        };
        if (word(2) == "."_L1) {
            return false;
        }
        return isOneOf(word(1), {"if"_L1, "for"_L1, "while"_L1, "switch"_L1, "catch"_L1, "with"_L1, "function"_L1}) || word(2) == "function"_L1
            || (word(3) == "function"_L1 && word(2) == "*"_L1) || (word(2) == "for"_L1 && word(1) == "await"_L1);
    }

    // The text was checked before; doing it for each match takes quadratic time.
    static constexpr auto MatchOptions = QRegularExpression::AnchorAtOffsetMatchOption | QRegularExpression::DontCheckSubjectStringMatchOption;

    const QString &m_text;
    std::vector<Token> m_tokens;
    qsizetype m_at = 0;
    int m_depth = 0;
    bool m_inHtmlComment = false;
};

std::vector<Token> tokenize(const QString &text)
{
    requireValidUnicode(text);
    std::vector<Token> tokens = Tokenizer(text).run();
    QList<Bracket> brackets;
    for (const Token &token : tokens) {
        if (token.kind == Opening || token.kind == Closing) {
            brackets.append({token.text.back(), token.offset});
        }
    }
    checkBrackets(text, brackets);
    for (const Token &token : tokens) {
        if (!token.closed) {
            throw ToolError(_("Unterminated string"), text, token.offset);
        }
    }
    return tokens;
}

/// A line break right after these starts a new statement.
bool isRestricted(const Token &token)
{
    return isOneOf(token.text, {"return"_L1, "throw"_L1, "break"_L1, "continue"_L1, "yield"_L1, "async"_L1});
}

/// Whether removing the line break might change how the code is parsed.
/// Errs on the side of keeping it: a line break costs as much as a semicolon.
bool breakMatters(const Token &before, const Token &after)
{
    if (isOneOf(before.text, {";"_L1, "{"_L1, "("_L1, "["_L1, ","_L1, "."_L1})) {
        return false;
    }
    if (before.kind == Operator && !isOneOf(before.text, {"++"_L1, "--"_L1, "*"_L1, "!"_L1, "?"_L1})) {
        return false;
    }
    // Something has to follow these, so a line break cannot end the statement.
    if (isOneOf(before.text, {"else"_L1, "do"_L1, "try"_L1, "finally"_L1}) || (before.headerEnd && after.text == "{"_L1)) {
        return false;
    }
    if (after.kind == End || isOneOf(after.text, {";"_L1, "}"_L1, ")"_L1, "]"_L1, ","_L1})) {
        return false;
    }
    // A binary operator continues the expression on the previous line.
    const bool binary = after.kind == Operator && !isOneOf(after.text, {"++"_L1, "--"_L1, "*"_L1, "!"_L1, "~"_L1, "=>"_L1});
    return !binary || isRestricted(before);
}

bool isWord(QChar c)
{
    return c.isLetterOrNumber() || c.unicode() >= 0x80 || QStringView(u"_$\\#@").contains(c);
}

bool spaceMatters(const Token &before, const Token &after)
{
    if (after.kind == End) {
        return false;
    }
    const QStringView a = before.text;
    const QStringView b = after.text;
    if (isWord(b.front())) {
        // After a regular expression, a word would become its flags.
        const bool regExp = a.startsWith(u'/') && a != "/"_L1 && a != "/="_L1;
        return regExp || isWord(a.back());
    }
    if (b.front() == u'.' && isDigit(a.back())) {
        return true; // 1 .toString()
    }
    if (a.back() == u'/' && (b.front() == u'/' || b.front() == u'*')) {
        return true;
    }
    if (before.kind == Operator && (after.kind == Operator || b.front() == u'<' || (a.back() == u'<' && b.front() == u'/'))) {
        const bool unary = isOneOf(b, {"-"_L1, "+"_L1, "!"_L1, "~"_L1});
        return !unary || a.back() == b.front() || a.back() == u'<';
    }
    return false;
}

bool isSameCode(const std::vector<Token> &before, const std::vector<Token> &after)
{
    if (!std::ranges::equal(before, after, {}, &Token::text, &Token::text)) {
        return false;
    }
    for (size_t i = 1; i < before.size(); ++i) {
        const Token &last = before[i - 1];
        const Token &token = before[i];
        if (token.newline && !after[i].newline && breakMatters(last, token)) {
            return false;
        }
        if (after[i].newline && !token.newline && token.kind != End && !isOneOf(token.text, {";"_L1, "}"_L1})) {
            const bool starts = isOneOf(last.text, {"{"_L1, "}"_L1, ";"_L1, "("_L1, ","_L1}); // not after an operand
            if (isRestricted(last) || (isOneOf(token.text, {"++"_L1, "--"_L1, "=>"_L1}) && !starts)) {
                return false;
            }
        }
    }
    return true;
}

QString withUnixLines(const QString &text)
{
    return QString(text).replace("\r\n"_L1, "\n"_L1).replace(u'\r', u'\n');
}

} // namespace

QString minify(const QString &text)
{
    const std::vector<Token> tokens = tokenize(withUnixLines(text));
    QString result;
    for (size_t i = 0; i < tokens.size(); ++i) {
        const Token &token = tokens[i];
        if (i > 0 && token.newline && breakMatters(tokens[i - 1], token)) {
            result += u'\n';
        } else if (i > 0 && token.spaced && spaceMatters(tokens[i - 1], token)) {
            result += u' ';
        }
        result += token.comments.join(QString()) + token.text;
    }
    return result.trimmed() + u'\n';
}

QString beautify(const QString &original, const QString &indent, const Beautifier &beautifier)
{
    const QString text = withUnixLines(original);
    const std::vector<Token> tokens = tokenize(text);
    // "none" leaves braces on their line, for code where moving them could matter.
    for (const QString &braceStyle : {u"collapse"_s, u"none"_s}) {
        const QString result = beautifier(text, {indent, braceStyle});
        try {
            if (isSameCode(tokens, tokenize(result))) {
                return result;
            }
        } catch (const ToolError &) {
            // Broken by the beautifier
        }
    }
    throw ToolError(_("This code cannot be formatted without changing its meaning"));
}

} // namespace caki::javascript
