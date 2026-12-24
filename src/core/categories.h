// Headings of the sidebar
#pragma once

#include "i18n.h"

#include <QStringList>

namespace caki::categories {

inline QString flatpak() { return _("Flatpak"); }
inline QString formatters() { return _("Formatters"); }
inline QString validators() { return _("Validators"); }
inline QString minifiers() { return _("Minifiers"); }
inline QString beautifiers() { return _("Beautifiers"); }
inline QString files() { return _("Files"); }

/// The order in the sidebar, which is the same in every language
inline QStringList order() { return {flatpak(), formatters(), files(), validators(), minifiers(), beautifiers()}; }

} // namespace caki::categories
