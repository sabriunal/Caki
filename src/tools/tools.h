// The list of the tools. A new tool needs a function here and a line in tools.cpp.
#pragma once

#include "core/tool.h"

namespace caki {

void addConvertTools(ToolList &tools);
void addFileTools(ToolList &tools);
void addFlatpakTools(ToolList &tools);
void addJsonTools(ToolList &tools);
void addWebTools(ToolList &tools);
void addXmlTools(ToolList &tools);

/// All tools in the order of the sidebar, which does not depend on the language
ToolList createTools();

} // namespace caki
