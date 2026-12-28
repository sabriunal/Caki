#include "language.h"

#include "core/i18n.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QLocale>
#include <QSettings>

#include <optional>

#include <unistd.h>

using namespace Qt::StringLiterals;

namespace caki::language {
namespace {

QString used;
std::optional<QByteArray> systemLanguage; // LANGUAGE as it was, if it was changed
bool wantsRestart = false;
QByteArray restartArgument;

QStringList codes()
{
    QStringList found{u"en"_s};
    const QDir folder(QStringLiteral(LOCALEDIR));
    for (const QString &code : folder.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (code != "en"_L1 && QFile::exists(folder.filePath(code + "/LC_MESSAGES/caki.mo"_L1))) {
            found.append(code);
        }
    }
    return found;
}

} // namespace

QVariantList choices()
{
    const auto choice = [](const QString &value, const QString &text) {
        return QVariantMap{{u"value"_s, value}, {u"text"_s, text}};
    };
    QVariantList list{choice({}, _("Follow System"))};
    for (const QString &code : codes()) {
        // In their own language, so that one can find it. Qt has "American English".
        QString name = code == "en"_L1 ? u"English"_s : QLocale(code).nativeLanguageName();
        list.append(choice(code, name.isEmpty() ? code : name.first(1).toUpper() + name.sliced(1)));
    }
    return list;
}

void apply()
{
    // The same settings as those of Backend
    QCoreApplication::setOrganizationName(u"caki"_s);
    QCoreApplication::setApplicationName(u"caki"_s);
    const QString code = QSettings().value("language"_L1).toString();
    used = codes().contains(code) ? code : QString();
    if (used.isEmpty()) {
        return;
    }
    systemLanguage = qgetenv("LANGUAGE");
    qputenv("LANGUAGE", used.toUtf8()); // for gettext and the libraries
    // Dates and numbers, as they are written in the country of the user if that is known
    QLocale::setDefault(QLocale(QLocale(used).language(), QLocale::system().territory()));
}

QString current()
{
    return used;
}

void restart(const QString &argument)
{
    wantsRestart = true;
    restartArgument = argument.toUtf8();
    QCoreApplication::quit();
}

void restartIfWanted(const char *program)
{
    if (!wantsRestart) {
        return;
    }
    if (systemLanguage && systemLanguage->isEmpty()) {
        qunsetenv("LANGUAGE");
    } else if (systemLanguage) {
        qputenv("LANGUAGE", *systemLanguage);
    }
    // The same process goes on, because a sandbox ends with its first one.
    char *arguments[] = {const_cast<char *>(program), restartArgument.isEmpty() ? nullptr : restartArgument.data(), nullptr};
    execv("/proc/self/exe", arguments);
    qCritical("Caki could not start again");
}

} // namespace caki::language
