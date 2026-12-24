// XML parsing, safe indentation and schema validation
#pragma once

#include "tool.h"

#include <functional>

struct _xmlNode;

namespace caki::xml {

/// Changes the children of the root and returns those to put a blank line before.
using Arrange = std::function<std::vector<_xmlNode *>(_xmlNode *root)>;

/// Indents nodes that contain only elements. Without a unit, whitespace that has
/// no meaning is removed.
QString format(const QString &text, const std::optional<QString> &unit, const Arrange &arrange = {});

/// Checks the text and, with a path, an XSD, RELAX NG or DTD schema.
/// Returns what does not fit the schema; throws if the text is no XML.
QList<Diagnostic> validate(const QString &text, const QString &schemaPath = {});

} // namespace caki::xml
