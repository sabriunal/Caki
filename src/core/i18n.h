// Translations. Source strings are English; see po/ for the others.
#pragma once

#include <QString>

namespace caki {

/// Call after creating the application object, which sets the locale.
void setupTranslations();

QString _(const char *text);
QString ngettext(const char *singular, const char *plural, int count);

} // namespace caki
