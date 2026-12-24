// The order of the tags in AppStream metainfo files
#pragma once

#include "tool.h"

namespace caki::metainfo {

/// Sorts the tags of the component by their importance, with a blank line between
/// the groups, and turns outdated tags and AppData files into the current format.
/// Paragraphs and list items get line breaks after `width` characters, unless it
/// is 0. The warnings tell what was changed and which required tags are missing.
Result sort(const QString &text, const std::optional<QString> &indent, int width = 100);

} // namespace caki::metainfo
