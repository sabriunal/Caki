#include "css.h"

#include "brackets.h"
#include "tool.h"

#include <QRegularExpression>

namespace caki::css {
namespace {

enum Kind { Comment, String, Url, Escape, Space, Word, Bad, Mark };

struct Token {
    Kind kind;
    QString text;
};

std::vector<Token> tokenize(const QString &text)
{
    // One group for each Kind. The possessive quantifiers (++) spare the
    // regular expression engine from remembering every character.
    static const QRegularExpression pattern(QStringLiteral(
        R"((/\*(?:[^*]++|\*(?!/))*+\*/))"
        R"(|("(?:[^"\\\n]++|\\.)*+"|'(?:[^'\\\n]++|\\.)*+'))"
        R"(|(\burl\(\s*+(?!["'])(?:[^"'()\\\s]++|\\.)*+\s*+\)))"
        R"(|(\\[0-9a-f]{1,6}[ \t\n\r\f]?|\\.))"
        R"(|([ \t\n\r\f]++))"
        R"(|([\w\-\x{80}-\x{10ffff}]++))"
        R"(|(/\*.*+|["']))"
        R"(|(.))"),
        QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption);

    requireValidUnicode(text);
    std::vector<Token> tokens;
    QList<Bracket> brackets;
    for (const QRegularExpressionMatch &match : pattern.globalMatch(text)) {
        const Kind kind = Kind(match.lastCapturedIndex() - 1);
        const QString value = match.captured();
        if (kind == Bad) {
            throw ToolError(value[0] == u'/' ? _("Unterminated comment") : _("Unterminated string"), text, match.capturedStart());
        }
        if (kind == Mark && QStringView(u"()[]{}").contains(value[0])) {
            brackets.append({value[0], match.capturedStart()});
        }
        tokens.push_back({kind, value});
    }
    checkBrackets(text, brackets);
    return tokens;
}

/// For each token, whether the part it belongs to leads up to a "{"
std::vector<bool> inSelector(const std::vector<Token> &tokens)
{
    std::vector<bool> flags(tokens.size());
    bool selector = false;
    for (size_t i = tokens.size(); i-- > 0;) {
        if (tokens[i].kind == Mark && QStringView(u"{};").contains(tokens[i].text[0])) {
            selector = tokens[i].text == "{"_L1;
        }
        flags[i] = selector;
    }
    return flags;
}

bool isWord(QChar c)
{
    return c.isLetterOrNumber() || c == u'_' || c == u'-' || c.isSurrogate();
}

} // namespace

QString minify(const QString &text, bool keepLicense)
{
    const std::vector<Token> tokens = tokenize(text);
    const std::vector<bool> selectors = inSelector(tokens);
    QStringList result;
    QString last; // of the result, without comments
    bool space = false; // whitespace was seen and not written yet
    bool comment = false; // a comment was removed since the last token
    int depth = 0; // parentheses and square brackets
    bool name = true; // in a declaration, before its ":"

    for (size_t i = 0; i < tokens.size(); ++i) {
        const Kind kind = tokens[i].kind;
        const bool selector = selectors[i];
        QString value = tokens[i].text;
        if (kind == Space) {
            space = true;
            continue;
        }
        if (kind == Comment) {
            if (keepLicense && value.startsWith("/*!"_L1)) {
                result.append(value);
            } else {
                comment = true;
            }
            continue;
        }
        if (kind == Url) {
            value = value.first(4) + value.sliced(4, value.size() - 5).trimmed() + u')';
        }
        const auto isMark = [&](QStringView marks) {
            return kind == Mark && marks.contains(value[0]);
        };
        const auto lastIs = [&](QStringView marks) {
            return last.size() == 1 && marks.contains(last[0]);
        };
        // Combinators need no spaces around them, but in values and brackets
        // the same characters are operators that do.
        QString tight = depth ? u",="_s : selector ? u"{};,=>~+"_s : u"{};,="_s;
        if (isMark(u"{};")) {
            name = true;
        } else if (isMark(u":") && !selector && name) {
            tight += u':';
            name = false;
        }
        // An empty custom property (--x:;) keeps its ";".
        if (value == "}"_L1 && !result.isEmpty() && result.last() == ";"_L1 && !(result.size() > 1 && result[result.size() - 2] == ":"_L1)) {
            result.removeLast();
        } else if (space) {
            const bool needless = last.isEmpty() || (lastIs(tight + "{};:(["_L1) && kind != Escape) || isMark(tight + "{};)]!"_L1)
                || (value == "("_L1 && QStringView(u"\"'").contains(last.back()));
            if (!needless) {
                result.append(u" "_s);
            }
        } else if (comment && !last.isEmpty() && isWord(last.back()) && (isWord(value[0]) || value[0] == u'(')) {
            result.append(u"/**/"_s); // Only the comment keeps these apart.
        }
        if (isMark(u"([")) {
            ++depth;
        } else if (isMark(u")]")) {
            --depth;
        }
        result.append(value);
        last = value;
        space = comment = false;
    }
    return result.join(QString()) + u'\n';
}

QString beautify(const QString &text, const QString &indent, const Beautifier &beautifier)
{
    const QString before = minify(text, false);
    const QString result = beautifier(text, {.indent = indent});
    if (minify(result, false) != before) {
        throw ToolError(_("This code cannot be formatted without changing its meaning"));
    }
    return result;
}

} // namespace caki::css
