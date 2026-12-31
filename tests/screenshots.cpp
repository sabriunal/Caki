// Takes the screenshots of the store and the web page: screenshots FOLDER
// tools/screenshots.sh runs it in a hidden KWin, which draws the window frames.

#include "tools/tools.h"
#include "ui/application.h"
#include "ui/textcontroller.h"

#include <QApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusUnixFileDescriptor>
#include <QFile>
#include <QPainter>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>

#include <unistd.h>

using namespace caki;

namespace {

struct Example {
    QString theme;
    QString tool;
    QString text;
};

const QString Manifest = uR"({
    // Flatpak manifest
    "id": "org.example.Notes",
    "runtime": "org.kde.Platform",
    "runtime-version": "6.11",
    "sdk": "org.kde.Sdk",
    "command": "notes",
    "finish-args": ["--share=ipc", "--socket=wayland"],
    "modules": [
        {"name": "libnotes", "buildsystem": "cmake-ninja"},
        {"name": "notes", "buildsystem": "meson"}
    ]
}
)"_s;
const QString Script = uR"(// Saves the note a moment after typing
const DELAY=250;let timer=null;
export function onInput(note){clearTimeout(timer);timer=setTimeout(async()=>{
try{await save(note);show(`Saved ${note.title}`)}catch(error){show(error.message)}},DELAY)}
)"_s;
const QString Style = uR"(/* Notes */ :root{--accent:#b81b27;--gap:1rem}
.note{display:grid;gap:var(--gap);border:1px solid #cfd4d8}.note>h2,.note>time{margin:0;color:var(--accent)}
@media (max-width:48rem){.note{border-width:1px 0}})"_s;
const QString Metainfo = uR"(<component type="desktop-application"><name>Notes</name><summary>Write things down</summary><description><p>A place for your notes, with tags and a search that finds them again.</p></description><url type="homepage">https://example.org/notes</url><developer_name>The Notes Team</developer_name><project_license>GPL-3.0+</project_license><metadata_license>CC0-1.0</metadata_license><id>org.example.Notes</id></component>)"_s;
const QString Data = uR"({"title":"Sharpen the knife","price":12.50,"done":true,"tags":["home","tools"],"due":null,"steps":[{"text":"Find the stone","minutes":5},{"text":"Sharpen","minutes":20}]})"_s;

const QString Broken = uR"({
    "title": "Sharpen the knife",
    "price": 12.50,
    "done": true,
    "tags": ["home", "tools"]
    "due": null
}
)"_s;

/// The active window with its frame and shadow, as KWin draws it
QImage capture()
{
    int ends[2];
    if (pipe(ends) != 0) {
        return {};
    }
    QDBusMessage call = QDBusMessage::createMethodCall(u"org.kde.KWin.ScreenShot2"_s, u"/org/kde/KWin/ScreenShot2"_s, u"org.kde.KWin.ScreenShot2"_s, u"CaptureActiveWindow"_s);
    call << QVariantMap{{u"include-decoration"_s, true}, {u"include-shadow"_s, true}, {u"native-resolution"_s, true}}
         << QVariant::fromValue(QDBusUnixFileDescriptor(ends[1]));
    close(ends[1]);
    const QDBusMessage reply = QDBusConnection::sessionBus().call(call);
    call = {}; // holds the other end of the pipe
    QFile file;
    if (reply.type() != QDBusMessage::ReplyMessage || !file.open(ends[0], QIODevice::ReadOnly, QFileDevice::AutoCloseHandle)) {
        qWarning().noquote() << reply.errorMessage();
        return {};
    }
    const QByteArray data = file.readAll();
    const QVariantMap image = qdbus_cast<QVariantMap>(reply.arguments().first());
    const auto number = [&](const QString &key) {
        return image[key].toInt();
    };
    if (data.size() < qsizetype(number(u"stride"_s)) * number(u"height"_s)) {
        return {};
    }
    return QImage(reinterpret_cast<const uchar *>(data.constData()), number(u"width"_s), number(u"height"_s), number(u"stride"_s), QImage::Format(number(u"format"_s)))
        .convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

/// The windows in rows, close enough for their shadows to overlap
QImage collage(const QList<QImage> &images, int columns, int windowWidth)
{
    constexpr int Gap = 40;
    constexpr int Width = 2000;
    const QSize size = images.first().size();
    const int shadow = size.width() - windowWidth;
    const QSize step = size - QSize(shadow - Gap, shadow - Gap);
    const int rows = int((images.size() + columns - 1) / columns);
    QImage result(size + QSize(step.width() * (columns - 1), step.height() * (rows - 1)), QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    for (int i = 0; i < images.size(); ++i) {
        painter.drawImage(i % columns * step.width(), i / columns * step.height(), images[i]);
    }
    return result.scaledToWidth(Width, Qt::SmoothTransformation);
}

} // namespace

int main(int argc, char **argv)
{
    setupStyle();
    QApplication app(argc, argv);
    setupApplication();
    // Leave the settings of the user alone.
    const QTemporaryDir settings;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());

    Backend backend(createTools());
    const auto engine = createEngine(backend);
    if (argc < 2 || engine->rootObjects().isEmpty()) {
        return 1;
    }
    const QString folder = app.arguments().at(1);
    auto *window = qobject_cast<QQuickWindow *>(engine->rootObjects().first());

    const auto take = [&](const Example &example) {
        for (int i = 0; i < backend.controllers().size(); ++i) {
            auto *controller = qobject_cast<TextController *>(backend.controllers()[i]);
            if (controller && controller->toolId() == example.tool) {
                backend.setCurrentIndex(i);
                backend.colorThemes()->setCurrent(example.theme);
                controller->replaceText(example.text);
                controller->apply();
            }
        }
        QTest::qWait(1200);
        const QImage image = capture();
        if (image.isNull()) {
            qFatal("KWin gave no picture. Run tools/screenshots.sh.");
        }
        return image;
    };

    window->resize(960, 800); // shows the whole sidebar
    QTest::qWait(1500);
    take({u"light"_s, u"convert"_s, Manifest}).save(folder + "/light.png"_L1);
    take({u"dark"_s, u"convert"_s, Manifest}).save(folder + "/dark.png"_L1);

    window->resize(700, 500);
    QTest::qWait(500);
    QList<QImage> images;
    for (const Example &example : {
             Example{u"dracula"_s, u"css-beautify"_s, Style},
             Example{u"solarized-light"_s, u"metainfo-sort"_s, Metainfo},
             Example{u"nord"_s, u"json-format"_s, Data},
             Example{u"catppuccin-latte"_s, u"js-beautify"_s, Script},
             Example{u"gruvbox-dark"_s, u"convert"_s, Manifest},
             Example{u"tokyo-night"_s, u"json-validate"_s, Broken},
         }) {
        images.append(take(example));
    }
    collage(images, 3, window->width()).save(folder + "/themes.png"_L1);
    return 0;
}
