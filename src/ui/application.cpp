#include "application.h"

#include "decorations.h"

#include <QApplication>
#include <QIcon>
#include <QLoggingCategory>
#include <QQmlContext>

void caki::setupStyle()
{
    // The sandbox hides the disks, which Solid reports whenever it looks for them.
    // QT_LOGGING_RULES can still turn the message on.
    QLoggingCategory::setFilterRules(u"kf.solid.backends.udisks2.warning=false"_s);
    // Plasma sets this by itself; other desktops need the hint.
    if (qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE")) {
        qputenv("QT_QUICK_CONTROLS_STYLE", "org.kde.desktop");
    }
}

void caki::setupApplication()
{
    setupTranslations();

    const QString homepage = u"https://github.com/sabriunal/Caki"_s;
    KAboutData about(u"caki"_s, _("Caki"), QStringLiteral(VERSION), _("A pocket knife for developers."), KAboutLicense::GPL_V3, u"© 2026 Sabri Ünal"_s);
    about.setLicense(KAboutLicense::GPL_V3, KAboutLicense::OrLaterVersions);
    about.setHomepage(homepage);
    about.setBugAddress((homepage + "/issues"_L1).toUtf8());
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
