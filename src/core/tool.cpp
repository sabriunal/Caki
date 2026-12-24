#include "tool.h"

#include <algorithm>

namespace caki {

bool Result::failed() const
{
    return std::ranges::any_of(diagnostics, [](const Diagnostic &d) {
        return d.severity == Severity::Error;
    });
}

ToolError::ToolError(QList<Diagnostic> diagnostics)
    : diagnostics(std::move(diagnostics))
{
}

ToolError::ToolError(const QString &message, int line, int column)
    : diagnostics{{Severity::Error, message, line, column}}
{
}

ToolError::ToolError(const QString &message, QStringView text, qsizetype offset)
{
    const Position position = positionAt(text, offset);
    diagnostics.append({Severity::Error, message, position.line, position.column});
}

const char *ToolError::what() const noexcept
{
    return "ToolError";
}

Position positionAt(QStringView text, qsizetype offset)
{
    const QStringView before = text.first(offset);
    return {int(before.count(u'\n')) + 1, int(offset - before.lastIndexOf(u'\n'))};
}

void requireValidUnicode(const QString &text)
{
    if (!text.isValidUtf16()) {
        throw ToolError(_("The text contains invalid Unicode characters"));
    }
}

Option Option::boolean(const QString &key, const QString &label, bool defaultValue)
{
    return {Bool, key, label, defaultValue};
}

Option Option::choice(const QString &key, const QString &label, const QString &defaultValue, const QList<Choice> &choices)
{
    return {Choices, key, label, defaultValue, choices};
}

Option Option::format(const QString &key, const QString &label, const QString &defaultValue, const QList<Choice> &choices)
{
    return {Format, key, label, defaultValue, choices};
}

Option Option::file(const QString &key, const QString &label, const QString &fileFilter)
{
    return {File, key, label, QString(), {}, fileFilter};
}

Option indentOption(bool canMinify)
{
    QList<Choice> widths{{u"2"_s, _("2 spaces")}, {u"4"_s, _("4 spaces")}, {u"tab"_s, _("Tab")}};
    if (canMinify) {
        widths.append({u"none"_s, _("None (minify)")});
    }
    return Option::choice(u"indent"_s, _("Indent"), u"4"_s, widths);
}

std::optional<QString> indentUnit(const QVariantMap &options)
{
    const QString value = options[u"indent"_s].toString();
    if (value == "none"_L1) {
        return std::nullopt;
    }
    return value == "tab"_L1 ? u"\t"_s : QString(value.toInt(), u' ');
}

Tool::Languages Tool::languages(const QVariantMap &) const
{
    return {inputLanguage, outputLanguage};
}

QString Tool::suffix(const QVariantMap &) const
{
    return outputSuffix;
}

QStringList Tool::hiddenOptions(const QVariantMap &) const
{
    return {};
}

QVariantMap Tool::optionsForFile(const QString &) const
{
    return {};
}

QVariantMap Tool::defaults() const
{
    QVariantMap values;
    for (const Option &option : options) {
        values[option.key] = option.defaultValue;
    }
    return values;
}

Result Tool::run(const QString &, const QVariantMap &) const
{
    return {};
}

Result execute(const Tool &tool, const QString &text, const QVariantMap &options)
{
    if (QStringView(text).trimmed().isEmpty()) {
        return {};
    }
    QVariantMap values = tool.defaults();
    values.insert(options);
    try {
        return tool.run(text, values);
    } catch (const ToolError &error) {
        return {{}, error.diagnostics};
    } catch (const std::exception &error) { // A bug in one tool must not take the app down.
        const QString message = _("Unexpected error: {error}").replace("{error}"_L1, QString::fromUtf8(error.what()));
        return {{}, {{Severity::Error, message}}};
    }
}

} // namespace caki
