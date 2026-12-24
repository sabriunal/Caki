#include "tools.h"

#include "core/categories.h"

#include <algorithm>

caki::ToolList caki::createTools()
{
    ToolList tools;
    addConvertTools(tools);
    addFileTools(tools);
    addFlatpakTools(tools);
    addJsonTools(tools);
    addWebTools(tools);
    addXmlTools(tools);

    const QStringList order = categories::order();
    std::ranges::sort(tools, {}, [&](const std::unique_ptr<Tool> &tool) {
        const qsizetype place = order.indexOf(tool->category);
        return std::pair(place < 0 ? order.size() : place, tool->id);
    });
    return tools;
}
