#include "tools.h"

#include "core/categories.h"
#include "core/xml.h"

namespace caki {
namespace {

class XmlFormat : public Tool
{
public:
    XmlFormat()
    {
        id = u"xml-format"_s;
        icon = u"format-indent-more"_s;
        name = _("Format XML");
        category = categories::formatters();
        description = _("Indents or minifies XML. Whitespace in mixed content is left alone.");
        inputLanguage = outputLanguage = u"xml"_s;
        outputSuffix = u".xml"_s;
        options = {indentOption(true)};
    }

    Result run(const QString &text, const QVariantMap &options) const override
    {
        return {xml::format(text, indentUnit(options)), {}};
    }
};

class XmlValidate : public Tool
{
public:
    XmlValidate()
    {
        id = u"xml-validate"_s;
        icon = u"checkmark"_s;
        name = _("Validate XML");
        category = categories::validators();
        description = _("Checks the syntax and, optionally, an XSD, RELAX NG or DTD schema.");
        inputLanguage = u"xml"_s;
        hasOutput = false;
        options = {Option::file(u"schema"_s, _("Schema"), _("XML schemas") + " (*.xsd *.rng *.dtd)"_L1)};
    }

    Result run(const QString &text, const QVariantMap &options) const override
    {
        const QString schema = options[u"schema"_s].toString();
        const QList<Diagnostic> errors = xml::validate(text, schema);
        if (!errors.isEmpty()) {
            return {{}, errors};
        }
        return {{}, {{Severity::Ok, schema.isEmpty() ? _("XML syntax is valid") : _("XML matches the schema")}}};
    }
};

} // namespace

void addXmlTools(ToolList &tools)
{
    tools.push_back(std::make_unique<XmlFormat>());
    tools.push_back(std::make_unique<XmlValidate>());
}

} // namespace caki
