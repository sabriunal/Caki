// Writes YAML in the layout of flatpak-json2yaml, which uses PyYAML.
//
// libyaml cannot indent the items of a list inside a mapping, so this follows
// the emitter of PyYAML (MIT, Kirill Simonov and Ingy döt Net; see LICENSES/).

#include "yaml.h"

#include <QHash>
#include <QRegularExpression>

namespace caki::yaml {
namespace {

using json::Value;
using Text = std::u32string_view;

bool isBreak(char32_t c)
{
    return c == U'\n' || c == U'\x85' || c == U'\u2028' || c == U'\u2029';
}

bool isSpace(char32_t c)
{
    return c == U'\0' || c == U' ' || c == U'\t' || c == U'\r' || isBreak(c);
}

bool isPrintable(char32_t c)
{
    return (c >= 0x20 && c <= 0x7E) || (c >= 0xA0 && c <= 0xD7FF) || (c >= 0xE000 && c <= 0xFFFD && c != 0xFEFF);
}

/// Which ways to write a string keep it intact
struct Styles {
    bool plain = true;
    bool singleQuoted = true;
    bool literal = true;
    bool multiline = false;
};

Styles analyze(Text text)
{
    if (text.empty()) {
        return {.literal = false};
    }
    bool indicators = text.starts_with(U"---") || text.starts_with(U"...");
    bool special = false;
    bool breakThenSpace = false;
    bool spaceThenBreak = false;
    Styles styles;
    for (size_t i = 0; i < text.size(); ++i) {
        const char32_t c = text[i];
        const bool spaceBefore = i == 0 || isSpace(text[i - 1]);
        const bool spaceAfter = i + 1 >= text.size() || isSpace(text[i + 1]);
        if (i == 0) {
            indicators |= Text(U"#,[]{}&*!|>'\"%@`").find(c) != Text::npos || (Text(U"?:-").find(c) != Text::npos && spaceAfter);
        } else {
            indicators |= (c == U':' && spaceAfter) || (c == U'#' && spaceBefore);
        }
        styles.multiline |= isBreak(c);
        special |= c != U'\n' && c != U'\x85' && !isPrintable(c) && !(c >= 0x10000 && c < 0x10FFFF);
        if (i > 0) {
            breakThenSpace |= c == U' ' && isBreak(text[i - 1]);
            spaceThenBreak |= isBreak(c) && text[i - 1] == U' ';
        }
    }
    const auto isEdge = [](char32_t c) {
        return c == U' ' || isBreak(c);
    };
    styles.literal = text.back() != U' ' && !spaceThenBreak && !special;
    styles.singleQuoted = !breakThenSpace && !spaceThenBreak && !special;
    styles.plain = styles.singleQuoted && !isEdge(text.front()) && !isEdge(text.back()) && !styles.multiline && !indicators;
    return styles;
}

/// Whether a YAML reader would take the plain text for something else than a string
bool isAmbiguous(const QString &text)
{
    // YAML 1.1, then the numbers that only YAML 1.2 knows, such as 1e5 and 0o17
    static const QRegularExpression pattern(QStringLiteral(
        R"(\A(?:yes|Yes|YES|no|No|NO|true|True|TRUE|false|False|FALSE|on|On|ON|off|Off|OFF|~|null|Null|NULL||<<|=)"
        R"(|[-+]?[0-9][0-9_]*\.[0-9_]*(?:[eE][-+][0-9]+)?|\.[0-9][0-9_]*(?:[eE][-+][0-9]+)?)"
        R"(|[-+]?[0-9][0-9_]*(?::[0-5]?[0-9])+\.[0-9_]*|[-+]?\.(?:inf|Inf|INF)|\.(?:nan|NaN|NAN))"
        R"(|[-+]?0b[0-1_]+|[-+]?0[0-7_]+|[-+]?(?:0|[1-9][0-9_]*)|[-+]?0x[0-9a-fA-F_]+|[-+]?[1-9][0-9_]*(?::[0-5]?[0-9])+)"
        R"(|[0-9]{4}-[0-9]{2}-[0-9]{2})"
        R"(|[0-9]{4}-[0-9]{1,2}-[0-9]{1,2}(?:[Tt]|[ \t]+)[0-9]{1,2}:[0-9]{2}:[0-9]{2}(?:\.[0-9]*)?(?:[ \t]*(?:Z|[-+][0-9]{1,2}(?::[0-9]{2})?))?)"
        R"(|[-+]?(?:\.[0-9]+|[0-9]+(?:\.[0-9]*)?)(?:[eE][-+]?[0-9]+)?|0o[0-7]+)\z)"));
    return text.isEmpty() || (QStringView(u"yYnNtTfFoO~<=-+.0123456789").contains(text[0]) && pattern.match(text).hasMatch());
}

QString spell(const QString &number)
{
    // YAML 1.1 requires a dot and a sign in exponents: 1e5 -> 1.0e+5
    const QString text = number.toLower();
    const qsizetype e = text.indexOf(u'e');
    if (e < 0) {
        return text;
    }
    const QString mantissa = text.first(e);
    const QString power = text.sliced(e + 1);
    return mantissa + (mantissa.contains(u'.') ? ""_L1 : ".0"_L1) + u'e' + (power[0] == u'+' || power[0] == u'-' ? ""_L1 : "+"_L1) + power;
}

class Writer
{
public:
    QString document(const Value &value)
    {
        node(value);
        m_indent = 0;
        writeIndent();
        return m_out;
    }

private:
    static constexpr int Step = 2;

    void indicator(QStringView text, bool needsSpace, bool isSpace = false, bool isIndention = false)
    {
        if (needsSpace && !m_whitespace) {
            append(u" ");
        }
        append(text);
        m_whitespace = isSpace;
        m_indention = m_indention && isIndention;
    }

    void append(QStringView text)
    {
        m_out += text;
        m_column += int(text.size());
    }

    void append(Text text)
    {
        const QString converted = QString::fromUcs4(text.data(), text.size());
        append(QStringView(converted));
    }

    void lineBreak(char32_t character = U'\n')
    {
        m_out += QChar(char16_t(character));
        m_whitespace = true;
        m_indention = true;
        m_column = 0;
    }

    void writeIndent()
    {
        const int indent = qMax(m_indent, 0);
        if (!m_indention || m_column > indent || (m_column == indent && !m_whitespace)) {
            lineBreak();
        }
        if (m_column < indent) {
            m_whitespace = true;
            append(QString(indent - m_column, u' '));
        }
    }

    void node(const Value &value)
    {
        const int indent = m_indent;
        switch (value.type) {
        case Value::Array:
            if (value.items.empty()) {
                indicator(u"[]", true);
                break;
            }
            m_indent = indent < 0 ? 0 : indent + Step;
            for (const Value &item : value.items) {
                this->item(item);
            }
            break;
        case Value::Object:
            if (value.members.empty()) {
                indicator(u"{}", true);
                break;
            }
            m_indent = indent < 0 ? 0 : indent + Step;
            mapping(value);
            break;
        default:
            m_indent = qMax(indent, 0) + Step;
            if (value.type == Value::String) {
                string(value.text, false);
            } else {
                const QString text = value.type == Value::Number ? spell(value.text)
                    : value.type == Value::Null                  ? u"null"_s
                    : value.boolean                              ? u"true"_s
                                                                 : u"false"_s;
                plain(text);
            }
        }
        m_indent = indent;
    }

    void item(const Value &value)
    {
        writeIndent();
        indicator(u"-", true, false, true);
        node(value);
    }

    void mapping(const Value &value)
    {
        // Of duplicate keys the last value counts, at the place of the first.
        QHash<QString, const Value *> last;
        for (const json::Member &member : value.members) {
            last[member.key] = &member.value;
        }
        for (const json::Member &member : value.members) {
            const Value *content = last.take(member.key);
            if (!content) {
                continue;
            }
            writeIndent();
            const std::u32string key = toText(member.key);
            // As long as PyYAML allows, which counts the tag "!!str"
            if (!key.empty() && key.size() < 123 && !analyze(key).multiline) {
                const int indent = m_indent;
                m_indent += Step;
                string(member.key, true);
                m_indent = indent;
                indicator(u":", false);
            } else {
                indicator(u"?", true, false, true);
                node({.type = Value::String, .text = member.key});
                writeIndent();
                indicator(u":", true, false, true);
            }
            if (member.key == "modules"_L1 && content->type == Value::Array && !content->items.empty()) {
                modules(content->items);
            } else {
                node(*content);
            }
        }
    }

    /// Writes a list with a blank line around each item that is a mapping.
    void modules(const std::vector<Value> &items)
    {
        const auto last = [](const Value *value) {
            while (!value->items.empty() || !value->members.empty()) {
                value = value->type == Value::Array ? &value->items.back() : &value->members.back().value;
            }
            return value;
        };
        m_indent += Step;
        for (size_t i = 0; i < items.size(); ++i) {
            if (i > 0 && (items[i].type == Value::Object || items[i - 1].type == Value::Object)
                // After a "|+" scalar a blank line would become content.
                && !last(&items[i - 1])->text.endsWith("\n\n"_L1)) {
                if (m_column > 0) {
                    lineBreak();
                }
                lineBreak();
            }
            item(items[i]);
        }
        m_indent -= Step;
    }

    static std::u32string toText(const QString &text)
    {
        const QList<uint> characters = text.toUcs4();
        return {characters.begin(), characters.end()};
    }

    void string(const QString &value, bool isKey)
    {
        const std::u32string text = toText(value);
        const Styles styles = analyze(text);
        const size_t end = text.find_last_not_of(U'\n');
        // These are lost as line breaks in other styles.
        const bool quoted = text.find_first_of(U"\x85\u2028\u2029") != text.npos;
        const bool block = !quoted && end != text.npos && text.find(U'\n') < end;
        if (quoted) {
            doubleQuoted(text);
        } else if (block) {
            if (styles.literal && !isKey) {
                literal(text);
            } else {
                doubleQuoted(text);
            }
        } else if (styles.plain && !isAmbiguous(value)) {
            plain(value);
        } else if (styles.singleQuoted && !(isKey && styles.multiline)) {
            singleQuoted(text);
        } else {
            doubleQuoted(text);
        }
    }

    void plain(QStringView text)
    {
        if (!m_whitespace) {
            append(u" ");
        }
        append(text);
        m_whitespace = false;
        m_indention = false;
    }

    void singleQuoted(Text text)
    {
        indicator(u"'", true);
        for (size_t i = 0; i < text.size();) {
            const size_t start = i;
            if (isBreak(text[i])) {
                if (text[i] == U'\n') {
                    lineBreak();
                }
                for (; i < text.size() && isBreak(text[i]); ++i) {
                    lineBreak(text[i]);
                }
                writeIndent();
            } else {
                for (; i < text.size() && !isBreak(text[i]) && text[i] != U'\''; ++i) { }
                append(text.substr(start, i - start));
                if (i < text.size() && text[i] == U'\'') {
                    append(u"''");
                    ++i;
                }
            }
        }
        indicator(u"'", false);
    }

    void doubleQuoted(Text text)
    {
        static const QHash<char32_t, char16_t> names{
            {U'\0', u'0'}, {U'\a', u'a'}, {U'\b', u'b'}, {U'\t', u't'}, {U'\n', u'n'},   {U'\v', u'v'},     {U'\f', u'f'},     {U'\r', u'r'},
            {0x1B, u'e'},  {U'"', u'"'},  {U'\\', u'\\'}, {0x85, u'N'}, {0xA0, u'_'}, {U'\u2028', u'L'}, {U'\u2029', u'P'},
        };
        indicator(u"\"", true);
        for (const char32_t c : text) {
            if (isPrintable(c) && c != U'"' && c != U'\\' && !isBreak(c)) {
                append(Text(&c, 1));
            } else if (const auto name = names.constFind(c); name != names.cend()) {
                append(QString(u'\\') + QChar(*name));
            } else {
                const int digits = c <= 0xFF ? 2 : c <= 0xFFFF ? 4 : 8;
                append(QString(u'\\') + (digits == 2 ? u'x' : digits == 4 ? u'u' : u'U') + QString::number(c, 16).toUpper().rightJustified(digits, u'0'));
            }
        }
        indicator(u"\"", false);
    }

    void literal(Text text)
    {
        QString hints = u"|"_s;
        if (text[0] == U' ' || isBreak(text[0])) {
            hints += QString::number(Step);
        }
        if (!isBreak(text.back())) {
            hints += u'-';
        } else if (text.size() == 1 || isBreak(text[text.size() - 2])) {
            hints += u'+';
        }
        indicator(hints, true);
        lineBreak();
        for (size_t i = 0; i < text.size();) {
            const size_t start = i;
            for (; i < text.size() && !isBreak(text[i]); ++i) { }
            if (i > start) {
                writeIndent();
                m_out += QString::fromUcs4(text.data() + start, i - start);
            }
            lineBreak();
            ++i;
        }
    }

    QString m_out;
    int m_indent = -1;
    int m_column = 0;
    bool m_whitespace = true;
    bool m_indention = true;
};

} // namespace

QString dump(const Value &value)
{
    return Writer().document(value);
}

} // namespace caki::yaml
