// JavaScript beautifying and minifying
#pragma once

#include "beautifier.h"

namespace caki::javascript {

/// Removes comments and whitespace; names and statements stay as they are.
/// /*! ... */ comments are kept since they usually hold the license.
QString minify(const QString &text);

/// Throws a ToolError if the beautifier would change the code itself.
QString beautify(const QString &text, const QString &indent, const Beautifier &beautifier = beautifyJavaScript);

} // namespace caki::javascript
