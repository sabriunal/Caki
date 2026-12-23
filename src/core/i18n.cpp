#include "i18n.h"

#include <libintl.h>

// libintl.h may define these as macros.
#undef ngettext

namespace {
constexpr const char *Domain = "caki";
}

void caki::setupTranslations()
{
    bindtextdomain(Domain, LOCALEDIR);
    bind_textdomain_codeset(Domain, "UTF-8");
}

QString caki::_(const char *text)
{
    return QString::fromUtf8(dgettext(Domain, text));
}

QString caki::ngettext(const char *singular, const char *plural, int count)
{
    return QString::fromUtf8(dngettext(Domain, singular, plural, count));
}
