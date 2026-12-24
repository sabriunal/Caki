// Headings of the sidebar
#pragma once

#include "i18n.h"

#include <QStringList>

namespace caki::categories {

inline QString convert() { return _("Convert"); }
inline QString formatters() { return _("Formatters"); }
inline QString validators() { return _("Validators"); }
inline QString minifiers() { return _("Minifiers"); }
inline QString beautifiers() { return _("Beautifiers"); }
inline QString files() { return _("Files"); }
inline QString flatpak() { return _("Flatpak"); }

/// The order in the sidebar, which is the same in every language
inline QStringList order() { return {convert(), formatters(), files(), flatpak(), validators(), minifiers(), beautifiers()}; }

} // namespace caki::categories
