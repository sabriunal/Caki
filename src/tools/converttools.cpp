#include "tools.h"

#include "core/categories.h"
#include "core/yaml.h"

namespace caki {
namespace {

class Convert : public Tool
{
public:
    Convert()
    {
        id = u"convert"_s;
        icon = u"exchange-positions"_s;
        name = u"JSON ↔ YAML"_s;
        category = categories::flatpak();
        description = _("Made for Flatpak manifests: accepts JSON comments and keeps the key order.");
        action = _("Convert Text");
        converts = true;
        options = {
            Option::format(u"input"_s, _("Direction"), u"json"_s, {{u"json"_s, u"JSON → YAML"_s}, {u"yaml"_s, u"YAML → JSON"_s}}),
            Option::choice(u"indent"_s, _("Indent"), u"4"_s, {{u"2"_s, _("2 spaces")}, {u"4"_s, _("4 spaces")}}),
        };
    }

    static bool toYaml(const QVariantMap &options)
    {
        return options[u"input"_s] == u"json"_s;
    }

    Languages languages(const QVariantMap &options) const override
    {
        return toYaml(options) ? Languages{u"jsonc"_s, u"yaml"_s} : Languages{u"yaml"_s, u"json"_s};
    }

    QString suffix(const QVariantMap &options) const override
    {
        return toYaml(options) ? u".yml"_s : u".json"_s;
    }

    QStringList hiddenOptions(const QVariantMap &options) const override
    {
        return toYaml(options) ? QStringList{u"indent"_s} : QStringList{};
    }

    QVariantMap optionsForFile(const QString &suffix) const override
    {
        const QString lower = suffix.toLower();
        if (lower == ".json"_L1) {
            return {{u"input"_s, u"json"_s}};
        }
        if (lower == ".yml"_L1 || lower == ".yaml"_L1) {
            return {{u"input"_s, u"yaml"_s}};
        }
        return {};
    }

    Result run(const QString &text, const QVariantMap &options) const override
    {
        QList<Diagnostic> warnings;
        if (toYaml(options)) {
            const QString json = json::stripComments(text, warnings);
            const json::Value value = json::parse(json, warnings);
            return {yaml::dump(value), warnings};
        }
        const json::Value value = yaml::parse(text, warnings);
        return {json::dump(value, {.indent = indentUnit(options)}) + u'\n', warnings};
    }
};

} // namespace

void addConvertTools(ToolList &tools)
{
    tools.push_back(std::make_unique<Convert>());
}

} // namespace caki
