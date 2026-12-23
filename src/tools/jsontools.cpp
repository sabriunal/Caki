#include "tools.h"

#include "core/categories.h"
#include "core/json.h"

namespace caki {
namespace {

Option commentsOption()
{
    return Option::boolean(u"comments"_s, _("Allow comments"));
}

/// The value, and in `removed` what is said about its comments
json::Value parse(const QString &text, const QVariantMap &options, QList<Diagnostic> &removed, QList<Diagnostic> &warnings)
{
    return json::parse(options[u"comments"_s].toBool() ? json::stripComments(text, removed) : text, warnings);
}

class JsonFormat : public Tool
{
public:
    JsonFormat()
    {
        id = u"json-format"_s;
        icon = u"format-indent-more"_s;
        name = _("Format JSON");
        category = categories::formatters();
        description = _("Indents or minifies JSON. Number spelling and key order are kept.");
        inputLanguage = outputLanguage = u"json"_s;
        outputSuffix = u".json"_s;
        options = {
            indentOption(true),
            Option::boolean(u"sort"_s, _("Sort keys")),
            Option::boolean(u"ascii"_s, _("Escape non-ASCII")),
            commentsOption(),
        };
    }

    Result run(const QString &text, const QVariantMap &options) const override
    {
        QList<Diagnostic> removed;
        QList<Diagnostic> warnings;
        const json::Value value = parse(text, options, removed, warnings);
        const json::Style style{indentUnit(options), options[u"sort"_s].toBool(), options[u"ascii"_s].toBool()};
        return {json::dump(value, style) + u'\n', removed + warnings};
    }
};

class JsonValidate : public Tool
{
public:
    JsonValidate()
    {
        id = u"json-validate"_s;
        icon = u"checkmark"_s;
        name = _("Validate JSON");
        category = categories::validators();
        description = _("Checks the JSON syntax and reports duplicate keys.");
        inputLanguage = u"json"_s;
        hasOutput = false;
        options = {commentsOption()};
    }

    Result run(const QString &text, const QVariantMap &options) const override
    {
        QList<Diagnostic> removed;
        QList<Diagnostic> warnings{{Severity::Ok, _("JSON syntax is valid")}};
        parse(text, options, removed, warnings);
        return {{}, warnings};
    }
};

} // namespace

void addJsonTools(ToolList &tools)
{
    tools.push_back(std::make_unique<JsonFormat>());
    tools.push_back(std::make_unique<JsonValidate>());
}

} // namespace caki
