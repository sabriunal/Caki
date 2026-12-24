#include "tools.h"

#include "core/categories.h"
#include "core/metainfo.h"

namespace caki {
namespace {

class MetainfoSort : public Tool
{
public:
    MetainfoSort()
    {
        id = u"metainfo-sort"_s;
        icon = u"view-sort-ascending"_s;
        name = _("Sort MetaInfo");
        category = categories::flatpak();
        description = _("Sorts the tags of an AppStream metainfo file by importance, updates old formats and tells which required tags are missing.");
        action = _("Sort");
        inputLanguage = outputLanguage = u"xml"_s;
        outputSuffix = u".xml"_s;
        options = {
            indentOption(false),
            Option::choice(u"width"_s, _("Line length"), u"100"_s, {{u"80"_s, u"80"_s}, {u"100"_s, u"100"_s}, {u"120"_s, u"120"_s}, {u"0"_s, _("Do not wrap")}}),
        };
    }

    Result run(const QString &text, const QVariantMap &options) const override
    {
        return metainfo::sort(text, indentUnit(options), options[u"width"_s].toInt());
    }
};

class NugetSources : public Tool
{
public:
    NugetSources()
    {
        id = u"nuget-sources"_s;
        view = View::Nuget;
        icon = u"package-x-generic-symbolic"_s;
        name = _("NuGet Sources");
        category = categories::flatpak();
        description = _("Makes the sources of a Flatpak manifest from the names of NuGet packages.");
        hasOutput = false;
    }
};

} // namespace

void addFlatpakTools(ToolList &tools)
{
    tools.push_back(std::make_unique<MetainfoSort>());
    tools.push_back(std::make_unique<NugetSources>());
}

} // namespace caki
