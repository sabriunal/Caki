#include "tools/tools.h"
#include "ui/application.h"

#include <QApplication>
#include <QLibraryInfo>
#include <QTranslator>

int main(int argc, char **argv)
{
    caki::setupStyle();
    // The org.kde.desktop style draws with QStyle, so QGuiApplication is not enough.
    QApplication app(argc, argv);
    caki::setupApplication();

    // Qt's own button and dialog texts
    QTranslator translator;
    if (translator.load(QLocale(), QStringLiteral("qtbase"), QStringLiteral("_"), QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
        QCoreApplication::installTranslator(&translator);
    }

    caki::Backend backend(caki::createTools());
    const auto engine = caki::createEngine(backend);
    if (engine->rootObjects().isEmpty()) {
        qCritical("The interface could not be loaded. Is Kirigami installed?");
        return 1;
    }
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &backend, &caki::Backend::shutdown);
    return QCoreApplication::exec();
}
