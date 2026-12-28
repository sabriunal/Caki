#include "application.h"

#include "decorations.h"

#include <QApplication>
#include <QIcon>
#include <QLocale>
#include <QLoggingCategory>
#include <QQmlContext>
#include <QStandardPaths>
#include <QTranslator>

using namespace Qt::StringLiterals;

namespace {

// KDE Frameworks load their translations when the interface loads the libraries. That is too late
// for the first window, whose tooltips and menus would stay English.
void loadLibraryTranslations()
{
    for (const QString &catalog : {u"libkirigami6_qt"_s, u"qqc2desktopstyle_qt"_s}) {
        for (QString language : QLocale().uiLanguages()) {
            language.replace(u'-', u'_');
            const QString file = QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"locale/%1/LC_MESSAGES/%2.qm"_s.arg(language, catalog));
            auto translator = std::make_unique<QTranslator>();
            if (!file.isEmpty() && translator->load(file)) {
                translator->setParent(qApp);
                QCoreApplication::installTranslator(translator.release());
                break;
            }
        }
    }
}

} // namespace

void caki::setupStyle()
{
    // The sandbox hides the disks, which Solid reports whenever it looks for them.
    // QT_LOGGING_RULES can still turn the message on.
    QLoggingCategory::setFilterRules(u"kf.solid.backends.udisks2.warning=false"_s);
    // Qt keeps compiled QML and tells by the time of a file whether it has changed. In a
    // Flatpak all files have the same time, so after an update the old ones would be used.
    // What Kirigami and others have compiled in advance is still used.
    if (qEnvironmentVariableIsEmpty("QML_DISK_CACHE")) {
        qputenv("QML_DISK_CACHE", "aot");
    }
    // Plasma sets this by itself; other desktops need the hint.
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        qputenv("QT_QUICK_CONTROLS_STYLE", "org.kde.desktop");
    }
}

void caki::setupApplication()
{
    setupTranslations();
    loadLibraryTranslations();

    KAboutData about(u"caki"_s, _("Caki"), QStringLiteral(VERSION), _("A pocket knife for developers."), KAboutLicense::GPL_V3, u"© 2026 Sabri Ünal"_s);
    about.setLicense(KAboutLicense::GPL_V3, KAboutLicense::OrLaterVersions);
    about.setHomepage(u"https://sabriunal.github.io/Caki/"_s);
    about.setBugAddress("https://github.com/sabriunal/Caki/issues");
    about.setDesktopFileName(QStringLiteral(APP_ID));
    about.addAuthor(u"Sabri Ünal"_s);
    about.addCredit(u"Christoph Reiter"_s, _("flatpak-json2yaml, the basis of the JSON → YAML conversion"), {}, u"https://github.com/flatpak/flatpak-builder-tools"_s);
    about.addCredit(u"Einar Lielmanis, Liam Newman"_s, _("js-beautify, which indents JavaScript and CSS"), {}, u"https://beautifier.io"_s);
    KAboutData::setApplicationData(about);

    // Path of the settings: ~/.config/caki/caki.conf
    QCoreApplication::setOrganizationName(u"caki"_s);
    QCoreApplication::setApplicationName(u"caki"_s);
    QIcon::setFallbackThemeName(u"breeze"_s);
    QGuiApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral(APP_ID)));
}

std::unique_ptr<QQmlApplicationEngine> caki::createEngine(Backend &backend)
{
    qmlRegisterType<LineDecorations>("io.github.sabriunal.caki", 1, 0, "LineDecorations");
    auto engine = std::make_unique<QQmlApplicationEngine>();
    // The context object provides `tools`, `i18n()` and the rest to every QML file.
    engine->rootContext()->setContextObject(&backend);
    engine->load(QUrl(u"qrc:/qml/Main.qml"_s));
    return engine;
}
