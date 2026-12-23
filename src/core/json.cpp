#include "json.h"

#include <algorithm>

namespace caki::json {

void throwTooDeep()
{
    throw ToolError(_("The document is nested too deeply."));
}

// Based on the idea of json_remove_comments in flatpak-json2yaml (MIT,
// Christoph Reiter); unlike it, comments at the end of a line are recognised too.
QString stripComments(const QString &text, QList<Diagnostic> &removed)
{
    QString result = text;
    int line = 1;
    qsizetype lineStart = 0;

    const auto stringEnd = [&](qsizetype start) {
        for (qsizetype i = start + 1; i < text.size(); ++i) {
            if (text[i] == u'\\') {
                ++i;
            } else if (text[i] == u'"') {
                return i + 1;
            }
        }
        return start + 1; // Not closed, which the parser will report.
    };
    const auto countLines = [&](qsizetype from, qsizetype to) {
        for (qsizetype i = from; i < to; ++i) {
            if (text[i] == u'\n') {
                ++line;
                lineStart = i + 1;
            }
        }
    };

    for (qsizetype i = 0; i < text.size();) {
        qsizetype end = i + 1;
        const QStringView rest = QStringView(text).sliced(i);
        if (text[i] == u'"') {
            end = stringEnd(i);
        } else if (rest.startsWith("//"_L1) || rest.startsWith("/*"_L1)) {
            const bool block = text[i + 1] == u'*';
            const qsizetype close = block ? text.indexOf("*/"_L1, i + 2) : text.indexOf(u'\n', i);
            if (!block || close >= 0) {
                end = close < 0 ? text.size() : close + (block ? 2 : 0);
                QString summary = text.sliced(i, end - i).simplified();
                if (summary.size() > 60) {
                    summary.truncate(summary[58].isHighSurrogate() ? 58 : 59);
                    summary += u'…';
                }
                const QString message = _("Comment removed: {comment}").replace("{comment}"_L1, summary);
                removed.append({Severity::Warning, message, line, int(i - lineStart) + 1});
                for (qsizetype j = i; j < end; ++j) {
                    if (text[j] != u'\n') {
                        result[j] = u' ';
                    }
                }
            }
        }
        countLines(i, end);
        i = end;
    }
    return result;
}

namespace {

class Parser
{
public:
    Parser(const QString &text, QList<Diagnostic> &warnings)
        : m_text(text)
        , m_warnings(warnings)
    {
    }

    Value document()
    {
        skipSpace();
        Value result = value(0);
        skipSpace();
        if (m_at < m_text.size()) {
            fail(_("Extra data after the end of the document"), m_at);
        }
        return result;
    }

private:
    [[noreturn]] void fail(const QString &message, qsizetype offset) const
    {
        throw ToolError(message, m_text, offset);
    }

    QChar peek(qsizetype ahead = 0) const
    {
        return m_at + ahead < m_text.size() ? m_text[m_at + ahead] : QChar();
    }

    void skipSpace()
    {
        while (m_at < m_text.size() && QStringView(u" \t\r\n").contains(m_text[m_at])) {
            ++m_at;
        }
    }

    bool take(QLatin1StringView word)
    {
        if (!QStringView(m_text).sliced(m_at).startsWith(word)) {
            return false;
        }
        m_at += word.size();
        return true;
    }

    Value value(int depth)
    {
        if (depth > MaxDepth) {
            throwTooDeep();
        }
        const qsizetype start = m_at;
        switch (peek().unicode()) {
        case u'{':
            return object(depth);
        case u'[':
            return array(depth);
        case u'"':
            return {.type = Value::String, .text = string()};
        default:
            break;
        }
        if (take("null"_L1)) {
            return {};
        }
        if (take("true"_L1)) {
            return {.type = Value::Bool, .boolean = true};
        }
        if (take("false"_L1)) {
            return {.type = Value::Bool};
        }
        for (const auto word : {"NaN"_L1, "Infinity"_L1, "-Infinity"_L1}) {
            if (take(word)) {
                fail(_("{value} is not a valid JSON value").replace("{value}"_L1, word), start);
            }
        }
        return number();
    }

    static bool isDigit(QChar c)
    {
        return c >= u'0' && c <= u'9';
    }

    void digits()
    {
        while (isDigit(peek())) {
            ++m_at;
        }
    }

    Value number()
    {
        const qsizetype start = m_at;
        if (peek() == u'-') {
            ++m_at;
        }
        if (!isDigit(peek())) {
            fail(_("Expected a value"), start);
        }
        if (peek() == u'0') {
            ++m_at;
        } else {
            digits();
        }
        if (peek() == u'.' && isDigit(peek(1))) {
            ++m_at;
            digits();
        }
        if (peek() == u'e' || peek() == u'E') {
            const int sign = peek(1) == u'+' || peek(1) == u'-';
            if (isDigit(peek(1 + sign))) {
                m_at += 1 + sign;
                digits();
            }
        }
        return {.type = Value::Number, .text = m_text.sliced(start, m_at - start)};
    }

    QString string()
    {
        const qsizetype start = m_at++;
        QString result;
        while (true) {
            const qsizetype from = m_at;
            while (m_at < m_text.size() && m_text[m_at] != u'"' && m_text[m_at] != u'\\' && m_text[m_at] >= u' ') {
                ++m_at;
            }
            result += QStringView(m_text).sliced(from, m_at - from);
            if (m_at >= m_text.size()) {
                fail(_("Unterminated string"), start);
            }
            const QChar c = m_text[m_at++];
            if (c == u'"') {
                return result;
            }
            if (c != u'\\') {
                fail(_("Unescaped control character in a string"), m_at - 1);
            }
            if (m_at >= m_text.size()) {
                fail(_("Unterminated string"), start);
            }
            result += escape();
        }
    }

    QChar escape()
    {
        const QChar c = m_text[m_at++];
        switch (c.unicode()) {
        case u'"':
        case u'\\':
        case u'/':
            return c;
        case u'b':
            return u'\b';
        case u'f':
            return u'\f';
        case u'n':
            return u'\n';
        case u'r':
            return u'\r';
        case u't':
            return u'\t';
        case u'u': {
            const QStringView digits = QStringView(m_text).sliced(m_at, qMin(qsizetype(4), m_text.size() - m_at));
            const auto isHex = [](QChar d) {
                return isDigit(d) || (d >= u'a' && d <= u'f') || (d >= u'A' && d <= u'F');
            };
            if (digits.size() < 4 || !std::ranges::all_of(digits, isHex)) {
                fail(_("Invalid \\uXXXX escape sequence"), m_at - 1);
            }
            m_at += 4;
            return QChar(digits.toUShort(nullptr, 16));
        }
        default:
            fail(_("Invalid escape sequence"), m_at - 2);
        }
    }

    Value object(int depth)
    {
        Value result{.type = Value::Object};
        QSet<QString> seen;
        ++m_at;
        skipSpace();
        if (peek() == u'}') {
            ++m_at;
            return result;
        }
        while (true) {
            if (peek() != u'"') {
                fail(_("Expected a key in double quotes"), m_at);
            }
            QString key = string();
            if (seen.contains(key)) {
                m_warnings.append({Severity::Warning, _("Duplicate key in the same object: {key}").replace("{key}"_L1, u'\'' + key + u'\'')});
            }
            seen.insert(key);
            skipSpace();
            if (peek() != u':') {
                fail(_("Expected ':'"), m_at);
            }
            ++m_at;
            skipSpace();
            result.members.push_back({std::move(key), value(depth + 1)});
            if (!next(u'}', _("Trailing comma at the end of an object"))) {
                return result;
            }
        }
    }

    Value array(int depth)
    {
        Value result{.type = Value::Array};
        ++m_at;
        skipSpace();
        if (peek() == u']') {
            ++m_at;
            return result;
        }
        while (true) {
            result.items.push_back(value(depth + 1));
            if (!next(u']', _("Trailing comma at the end of an array"))) {
                return result;
            }
        }
    }

    /// Reads "," or the closing bracket and tells whether another item follows.
    bool next(QChar closing, const QString &trailingComma)
    {
        skipSpace();
        if (peek() == closing) {
            ++m_at;
            return false;
        }
        if (peek() != u',') {
            fail(_("Expected ','"), m_at);
        }
        const qsizetype comma = m_at++;
        skipSpace();
        if (peek() == closing) {
            fail(trailingComma, comma);
        }
        return true;
    }

    const QString &m_text;
    QList<Diagnostic> &m_warnings;
    qsizetype m_at = 0;
};

class Writer
{
public:
    explicit Writer(const Style &style)
        : m_style(style)
    {
    }

    void write(const Value &value, int level)
    {
        switch (value.type) {
        case Value::Null:
            m_out += "null"_L1;
            break;
        case Value::Bool:
            m_out += value.boolean ? "true"_L1 : "false"_L1;
            break;
        case Value::Number:
            m_out += value.text;
            break;
        case Value::String:
            string(value.text);
            break;
        case Value::Array:
            block(value.items, u'[', u']', level, [&](const Value &item) {
                write(item, level + 1);
            });
            break;
        case Value::Object: {
            std::vector<const Member *> members;
            for (const Member &member : value.members) {
                members.push_back(&member);
            }
            if (m_style.sortKeys) {
                std::ranges::stable_sort(members, [](const Member *a, const Member *b) {
                    return a->key.toUcs4() < b->key.toUcs4();
                });
            }
            block(members, u'{', u'}', level, [&](const Member *member) {
                string(member->key);
                m_out += m_style.indent ? ": "_L1 : ":"_L1;
                write(member->value, level + 1);
            });
            break;
        }
        }
    }

    QString m_out;

private:
    void newLine(int level)
    {
        if (m_style.indent) {
            m_out += u'\n';
            for (int i = 0; i < level; ++i) {
                m_out += *m_style.indent;
            }
        }
    }

    void block(const auto &items, QChar open, QChar close, int level, auto writeItem)
    {
        m_out += open;
        bool first = true;
        for (const auto &item : items) {
            if (!first) {
                m_out += u',';
            }
            first = false;
            newLine(level + 1);
            writeItem(item);
        }
        if (!first) {
            newLine(level);
        }
        m_out += close;
    }

    void string(const QString &text)
    {
        // Lone surrogates (\ud800) must stay escaped.
        const bool ascii = m_style.asciiOnly || !text.isValidUtf16();
        m_out += u'"';
        for (const QChar c : text) {
            switch (c.unicode()) {
            case u'"':
                m_out += "\\\""_L1;
                break;
            case u'\\':
                m_out += "\\\\"_L1;
                break;
            case u'\n':
                m_out += "\\n"_L1;
                break;
            case u'\r':
                m_out += "\\r"_L1;
                break;
            case u'\t':
                m_out += "\\t"_L1;
                break;
            case u'\f':
                m_out += "\\f"_L1;
                break;
            case u'\b':
                m_out += "\\b"_L1;
                break;
            default:
                if (c < u' ' || (ascii && c > u'~')) {
                    m_out += "\\u"_L1 + QString::number(c.unicode(), 16).rightJustified(4, u'0');
                } else {
                    m_out += c;
                }
            }
        }
        m_out += u'"';
    }

    const Style &m_style;
};

} // namespace

Value parse(const QString &text, QList<Diagnostic> &warnings)
{
    return Parser(text, warnings).document();
}

QString dump(const Value &value, const Style &style)
{
    Writer writer(style);
    writer.write(value, 0);
    return writer.m_out;
}

} // namespace caki::json
