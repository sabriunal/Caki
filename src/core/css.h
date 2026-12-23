// CSS beautifying and minifying
#pragma once

#include "beautifier.h"

namespace caki::css {

/// Removes comments and whitespace; values and selectors stay as they are.
/// /*! ... */ comments are kept since they usually hold the license.
QString minify(const QString &text, bool keepLicense = true);

/// Throws a ToolError if the beautifier would change the styles themselves.
QString beautify(const QString &text, const QString &indent, const Beautifier &beautifier = beautifyCss);

} // namespace caki::css
