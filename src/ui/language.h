// The language of the interface, which can be another one than that of the desktop
#pragma once

#include <QVariantList>

namespace caki::language {

/// What can be chosen, each with a `value` and a `text`: the language of the system, whose value
/// is empty, English, and those with a translation.
QVariantList choices();

/// Uses the language from the settings. Call before creating the application object, since Qt and
/// the libraries of KDE read it only once.
void apply();

/// The one that apply() has found
QString current();

/// Ends the application and lets restartIfWanted() start it again, with an argument if not empty.
void restart(const QString &argument = {});

/// Call when the application object is gone. Only returns if there is nothing to start.
void restartIfWanted(const char *program);

} // namespace caki::language
