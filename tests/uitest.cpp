// Drives the real QML interface.

#include "httpserver.h"

#include "tools/tools.h"
#include "ui/application.h"
#include "ui/checksumcontroller.h"
#include "ui/nugetcontroller.h"
#include "ui/textcontroller.h"
#include "ui/language.h"

#include <KFontChooserDialog>

#include <QApplication>
#include <QClipboard>
#include <QFontDatabase>
#include <QMimeData>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPalette>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickTextDocument>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QLocale>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

using namespace caki;

namespace {

QStringList messages; // what Qt printed during the test

void collect(QtMsgType, const QMessageLogContext &, const QString &message)
{
    messages.append(message);
}

QList<QQuickItem *> itemsOf(QQuickItem *root)
{
    QList<QQuickItem *> found{root};
    for (qsizetype i = 0; i < found.size(); ++i) {
        found += found[i]->childItems();
    }
    return found;
}

QQuickItem *find(QQuickItem *root, const QString &name)
{
    for (QQuickItem *item : itemsOf(root)) {
        if (item->objectName() == name) {
            return item;
        }
    }
    qFatal("There is no %s", qPrintable(name));
}

class Window
{
public:
    Window()
        : backend(createTools())
        , engine(createEngine(backend))
        , root(engine->rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(engine->rootObjects().first()))
    {
    }

    template<typename Controller = TextController>
    Controller *select(const QString &id)
    {
        for (int i = 0; i < backend.controllers().size(); ++i) {
            if (backend.controllers()[i]->toolId() == id) {
                backend.setCurrentIndex(i);
                QTest::qWait(20);
                return qobject_cast<Controller *>(backend.controllers()[i]);
            }
        }
        qFatal("There is no tool %s", qPrintable(id));
    }

    QQuickItem *page() const { return root->findChild<QQuickItem *>(u"toolPage"_s); }

    /// An item of the view of the current tool
    QQuickItem *item(const QString &name) const { return find(page()->property("view").value<QQuickItem *>(), name); }
    QQuickItem *editor() const { return item(u"input"_s); }
    QQuickItem *area() const { return item(u"inputArea"_s); }
    bool isHighlighted() const { return editor()->property("highlighted").toBool(); }

    Backend backend;
    std::unique_ptr<QQmlApplicationEngine> engine;
    QQuickWindow *root;
};

void write(const QString &path, const QByteArray &data)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QString severity(const TextController *controller)
{
    const QVariantList found = controller->diagnostics();
    return found.isEmpty() ? QString() : found.first().toMap()[u"severity"_s].toString();
}

} // namespace

class UiTest : public QObject
{
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<Window> window;

    QString path(const QString &name) const { return folder->filePath(name); }

    struct Dialog {
        QQuickItem *page = nullptr;
        QWindow *window = nullptr;
    };

    /// Opens a dialog as the menu does.
    Dialog openDialog(const QString &action, const QString &page)
    {
        QMetaObject::invokeMethod(window->root->findChild<QObject *>(action), "trigger");
        QTest::qWait(500);
        Dialog dialog{window->root->findChild<QQuickItem *>(page)};
        for (QWindow *other : QGuiApplication::topLevelWindows()) {
            if (other->isVisible() && other != window->root) {
                dialog.window = other;
            }
        }
        return dialog;
    }

private Q_SLOTS:
    void init()
    {
        if (qEnvironmentVariable("CAKI_SKIP").split(u',').contains(QString::fromLatin1(QTest::currentTestFunction()))) {
            QSKIP("Runs in another process");
        }
        // Leave the real settings alone.
        folder = std::make_unique<QTemporaryDir>();
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, folder->filePath(u"settings"_s));
        messages.clear();
        qInstallMessageHandler(collect);
        window = std::make_unique<Window>();
        QVERIFY2(window->root, qPrintable(messages.join(u'\n')));
    }

    void cleanup()
    {
        window.reset();
        qInstallMessageHandler(nullptr);
        const QStringList ours = messages.filter(u"qrc:/qml"_s);
        QVERIFY2(ours.isEmpty(), qPrintable(ours.join(u'\n')));
    }

    void everyToolOpens()
    {
        for (const ToolController *controller : window->backend.controllers()) {
            window->select(controller->toolId());
            QCOMPARE(window->page()->property("title").toString(), controller->name());
            QVERIFY(window->item(controller->view() == "TextView.qml"_L1 ? u"inputArea"_s : u"files"_s)->isVisible());
        }
    }

    void typing()
    {
        TextController *controller = window->select(u"json-format"_s);
        QQuickItem *area = window->area();
        area->forceActiveFocus();
        for (const Qt::Key key : {Qt::Key_BracketLeft, Qt::Key_1, Qt::Key_BracketRight}) {
            QTest::keyClick(window->root, key);
        }
        QTRY_VERIFY(controller->isReady());
        QCOMPARE(controller->text(), u"[1]"_s); // not touched while typing
        QTest::keyClick(window->root, Qt::Key_Return, Qt::ControlModifier);
        QTRY_COMPARE(controller->text(), u"[\n    1\n]\n"_s);
        QCOMPARE(area->property("cursorPosition").toInt(), 0);
        QMetaObject::invokeMethod(area, "undo");
        QCOMPARE(controller->text(), u"[1]"_s);
    }

    void minifyInPlace()
    {
        const QString original = u"a { b: \"x\u00a0y\" }"_s;
        const QString minified = u"a{b:\"x\u00a0y\"}\n"_s;
        const QString source = path(u"style.css"_s);
        write(source, original.toUtf8());
        TextController *controller = window->select(u"css-minify"_s);
        controller->load(QUrl::fromLocalFile(source));
        QTRY_COMPARE(controller->text(), minified);
        QTest::qWait(400);
        const QVariantList message = controller->diagnostics();
        QCOMPARE(severity(controller), u"ok"_s);
        QVERIFY(controller->isReady() && !controller->canApply());
        controller->apply(); // must not minify, and measure, a second time
        QTest::qWait(50);
        QCOMPARE(controller->diagnostics(), message);
        controller->copy();
        QCOMPARE(QGuiApplication::clipboard()->text(), minified);
        const QUrl target = controller->suggestedFile();
        QCOMPARE(target.toLocalFile(), path(u"style.min.css"_s));
        controller->save(target);
        QCOMPARE(read(target.toLocalFile()), minified.toUtf8());
        QCOMPARE(read(source), original.toUtf8());

        QMetaObject::invokeMethod(window->area(), "undo");
        QTRY_VERIFY(controller->isReady() && controller->canApply());
        QCOMPARE(controller->text(), original);
        QVERIFY(controller->diagnostics().isEmpty());
        QCOMPARE(controller->suggestedFile().toLocalFile(), source);

        // The same text loaded again is measured anew.
        write(source, minified.toUtf8());
        controller->load(QUrl::fromLocalFile(source));
        QTRY_VERIFY(!controller->diagnostics().isEmpty());
        QVERIFY(controller->diagnostics().first().toMap()[u"text"_s].toString().contains("100%"_L1));
    }

    void beautifyInPlace_data()
    {
        QTest::addColumn<QString>("tool");
        QTest::addColumn<QString>("text");
        QTest::newRow("JavaScript") << u"js-beautify"_s << u"if(a){b()}"_s;
        QTest::newRow("CSS") << u"css-beautify"_s << u"a{b:c}"_s;
    }

    void beautifyInPlace()
    {
        QFETCH(QString, tool);
        QFETCH(QString, text);
        TextController *controller = window->select(tool);
        controller->replaceText(text);
        QTRY_VERIFY(controller->isReady());
        QCOMPARE(controller->text(), text);
        controller->apply();
        QTRY_VERIFY(controller->text().contains("\n    b"_L1));
        controller->setOption(u"indent"_s, u"2"_s);
        QTRY_VERIFY(controller->text().contains("\n  b"_L1));
        controller->replaceText(u"a { ("_s);
        controller->apply();
        QTRY_VERIFY(!controller->diagnostics().isEmpty());
        QCOMPARE(controller->text(), u"a { ("_s);
        // An option that was changed meanwhile applies to the text from before.
        controller->setOption(u"indent"_s, u"4"_s);
        QMetaObject::invokeMethod(window->area(), "undo");
        QTRY_VERIFY(controller->canApply() && controller->isReady());
        controller->apply();
        QTRY_VERIFY(controller->text().contains("\n    b"_L1));
    }

    void fileErrorsAreShown()
    {
        TextController *controller = window->select(u"json-format"_s);
        const QString binary = path(u"x"_s);
        write(binary, QByteArray("\xff\xfe\x00\xd8\x01", 5));
        const QQuickItem *message = window->root->findChild<QQuickItem *>(u"errorMessage"_s);
        for (const QString &file : {path(u"missing"_s), folder->path(), binary}) {
            controller->load(QUrl::fromLocalFile(file));
            QVERIFY(message->isVisible());
            QVERIFY(message->property("text").toString().contains(file));
        }
        write(binary, "[]");
        controller->load(QUrl::fromLocalFile(binary));
        QVERIFY(message->property("text").toString().isEmpty());
        QTRY_VERIFY(controller->isReady());
        controller->save(QUrl::fromLocalFile(folder->path()));
        QVERIFY(message->property("text").toString().contains(folder->path()));
    }

    void errorClickMovesCursor()
    {
        TextController *controller = window->select(u"json-validate"_s);
        controller->replaceText(u"{\n \"a\" 1}"_s);
        QTRY_VERIFY(!controller->diagnostics().isEmpty());
        QQuickItem *list = window->item(u"messages"_s);
        QTRY_COMPARE(list->property("count").toInt(), 1);
        QQuickItem *delegate = nullptr;
        QTRY_VERIFY(QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, delegate), Q_ARG(int, 0)) && delegate);
        QMetaObject::invokeMethod(delegate, "clicked");
        QCOMPARE(window->area()->property("cursorPosition").toInt(), 7);
    }

    void optionsRerunAndPersist()
    {
        TextController *controller = window->select(u"json-format"_s);
        controller->replaceText(u"{\"b\":1,\"a\":2}"_s);
        QTRY_VERIFY(controller->isReady());
        controller->setOption(u"indent"_s, u"none"_s);
        QTRY_COMPARE(controller->text(), u"{\"b\":1,\"a\":2}\n"_s);
        controller->setOption(u"sort"_s, true);
        QTRY_COMPARE(controller->text(), u"{\"a\":2,\"b\":1}\n"_s);
        const Window other;
        QCOMPARE(other.backend.controllers()[other.backend.currentIndex()]->toolId(), u"json-format"_s);
        QCOMPARE(other.item(u"option-indent"_s)->property("currentValue").toString(), u"none"_s);
        QVERIFY(other.item(u"option-sort"_s)->property("checked").toBool());
    }

    void formatInPlace()
    {
        TextController *controller = window->select(u"json-format"_s);
        controller->setOption(u"comments"_s, true);
        const QString source = path(u"a.json"_s);
        write(source, "{\"a\":1 /* x */}");
        controller->load(QUrl::fromLocalFile(source));
        QTRY_COMPARE(controller->text(), u"{\n    \"a\": 1\n}\n"_s);
        QCOMPARE(severity(controller), u"warning"_s);
        QCOMPARE(controller->diagnostics().first().toMap()[u"line"_s].toInt(), 0);
        QTest::qWait(400);
        QVERIFY(!controller->diagnostics().isEmpty()); // still tells which comment is gone
        controller->save(controller->suggestedFile());
        QCOMPARE(read(source), controller->text().toUtf8());
        // Broken text is reported and left alone.
        controller->replaceText(u"[1"_s);
        controller->apply();
        QTRY_COMPARE(severity(controller), u"error"_s);
        QCOMPARE(controller->text(), u"[1"_s);
        QVERIFY(!controller->isReady());
    }

    void convertInPlace()
    {
        TextController *controller = window->select(u"convert"_s);
        const auto button = [&](const QString &text) {
            for (QQuickItem *item : itemsOf(window->item(u"option-input"_s))) {
                if (item->property("text") == text && item->property("checkable").toBool()) {
                    return item;
                }
            }
            qFatal("There is no button %s", qPrintable(text));
        };
        const auto isChecked = [&](const QString &text) {
            return button(text)->property("checked").toBool();
        };
        const auto language = [&] {
            return window->editor()->property("language").toString();
        };

        QString source = path(u"a.json"_s);
        write(source, "{\"a\": 1} // x");
        controller->load(QUrl::fromLocalFile(source));
        QTRY_COMPARE(controller->text(), u"a: 1\n"_s);
        QTest::qWait(400);
        QVERIFY(controller->isReady() && !controller->canApply());
        QCOMPARE(language(), u"yaml"_s);
        QCOMPARE(severity(controller), u"warning"_s);
        QCOMPARE(controller->suggestedFile().toLocalFile(), path(u"a.yml"_s));
        controller->apply(); // nothing left to do
        QVERIFY(controller->isReady());
        QCOMPARE(controller->text(), u"a: 1\n"_s);

        // Undo and redo switch between the formats.
        QMetaObject::invokeMethod(window->area(), "undo");
        QTRY_VERIFY(language() == "jsonc"_L1 && controller->canApply());
        QCOMPARE(controller->text(), u"{\"a\": 1} // x"_s);
        QVERIFY(!controller->isReady());
        QMetaObject::invokeMethod(window->area(), "redo");
        QTRY_VERIFY(controller->isReady());
        QCOMPARE(language(), u"yaml"_s);
        QVERIFY(!controller->canApply());

        // The converted text can be edited, and converted back.
        controller->replaceText(u"a: 2\n"_s);
        QTRY_VERIFY(controller->isReady());
        QCOMPARE(language(), u"yaml"_s);
        QVERIFY(controller->diagnostics().isEmpty());
        QMetaObject::invokeMethod(button(u"YAML → JSON"_s), "click");
        QTRY_COMPARE(controller->text(), u"{\n    \"a\": 2\n}\n"_s);
        QVERIFY(isChecked(u"YAML → JSON"_s) && !isChecked(u"JSON → YAML"_s));
        QCOMPARE(language(), u"json"_s);
        controller->setOption(u"indent"_s, u"2"_s);
        QTRY_COMPARE(controller->text(), u"{\n  \"a\": 2\n}\n"_s);
        QMetaObject::invokeMethod(button(u"JSON → YAML"_s), "click");
        QTRY_COMPARE(controller->text(), u"a: 2\n"_s);

        // New input over converted text
        controller->replaceText(u"{\"b\": 3}"_s);
        QTRY_VERIFY(controller->canApply());
        controller->apply();
        QTRY_COMPARE(controller->text(), u"b: 3\n"_s);

        // Broken input is reported and left alone; the extension picks the direction.
        controller->clear();
        QTRY_COMPARE(language(), u"jsonc"_s);
        QVERIFY(!controller->canApply());
        controller->replaceText(u"{"_s);
        controller->apply();
        QTRY_VERIFY(!controller->diagnostics().isEmpty());
        QCOMPARE(controller->text(), u"{"_s);
        QVERIFY(!controller->isReady());
        source = path(u"b.yaml"_s);
        write(source, "- 1\n");
        controller->load(QUrl::fromLocalFile(source));
        QTRY_COMPARE(controller->text(), u"[\n  1\n]\n"_s);
        QVERIFY(isChecked(u"YAML → JSON"_s));
    }

    void schemaOption()
    {
        write(path(u"s.dtd"_s), "<!ELEMENT a EMPTY>");
        TextController *controller = window->select(u"xml-validate"_s);
        controller->setOption(u"schema"_s, QUrl::fromLocalFile(path(u"s.dtd"_s)));
        controller->replaceText(u"<b/>"_s);
        QTRY_COMPARE(severity(controller), u"error"_s);
        controller->setOption(u"schema"_s, u""_s);
        QTRY_COMPARE(severity(controller), u"ok"_s);
    }

    void checksums()
    {
        const QString empty = u"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"_s;
        const QString abc = u"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"_s;
        auto *controller = window->select<ChecksumController>(u"checksum"_s);
        QAbstractItemModel *files = controller->files();
        const auto value = [&](int row, int role) {
            return files->index(row, 0).data(role).toString();
        };
        const auto states = [&] {
            QStringList found;
            for (int row = 0; row < files->rowCount(); ++row) {
                found.append(value(row, FileModel::State));
            }
            return found.join(u' ');
        };
        const auto shown = [&](const QString &name) {
            QStringList texts;
            for (const QQuickItem *item : itemsOf(window->item(u"files"_s))) {
                if (item->objectName() == name && item->isVisible()) {
                    texts.append(item->property("text").toString());
                }
            }
            return texts;
        };

        // Files, one of which is missing
        write(path(u"empty"_s), "");
        write(path(u"abc.txt"_s), "abc");
        QVERIFY(!controller->isReady());
        controller->addFiles({QUrl::fromLocalFile(path(u"empty"_s)), QUrl::fromLocalFile(path(u"abc.txt"_s)), QUrl::fromLocalFile(path(u"missing"_s))});
        QTRY_COMPARE(states(), u"ok ok error"_s);
        QTRY_COMPARE(shown(u"hash"_s), QStringList({empty, abc}));
        controller->copyAll();
        QCOMPARE(QGuiApplication::clipboard()->text(), empty + u"  empty\n"_s + abc + u"  abc.txt\n"_s);
        controller->copy(1);
        QCOMPARE(QGuiApplication::clipboard()->text(), abc);

        // Adding a file again reads it again.
        write(path(u"missing"_s), "abc");
        controller->addFiles({QUrl::fromLocalFile(path(u"missing"_s))});
        QTRY_COMPARE(states(), u"ok ok ok"_s);
        QCOMPARE(value(2, FileModel::Hash), abc);

        // A download, entered in the field
        HttpServer server;
        server.answer("/a/abc.tar.gz", "abc");
        QQuickItem *address = window->item(u"address"_s);
        address->setProperty("text", server.url(u"/a/abc.tar.gz"_s).toString());
        QMetaObject::invokeMethod(window->item(u"addAddress"_s), "clicked");
        QVERIFY(address->property("text").toString().isEmpty());
        QTRY_COMPARE(states(), u"ok ok ok ok"_s);
        QCOMPARE(value(3, FileModel::Name), u"abc.tar.gz"_s);
        QCOMPARE(value(3, FileModel::Hash), abc);

        // Another algorithm reads the files again, but downloads nothing.
        controller->setOption(u"algorithm"_s, u"md5"_s);
        QTRY_COMPARE(states(), u"ok ok ok ok"_s);
        QCOMPARE(value(1, FileModel::Hash), u"900150983cd24fb0d6963f7d28e17f72"_s);
        QCOMPARE(value(3, FileModel::Hash), u"900150983cd24fb0d6963f7d28e17f72"_s);
        QCOMPARE(server.requests.size(), 1);

        // Something that is no address stays in the field.
        const QQuickItem *message = window->root->findChild<QQuickItem *>(u"errorMessage"_s);
        address->setProperty("text", u"ftp://example.org/x"_s);
        QMetaObject::invokeMethod(window->item(u"addAddress"_s), "clicked");
        QVERIFY(message->isVisible());
        QVERIFY(message->property("text").toString().contains("ftp://example.org/x"_L1));
        QCOMPARE(address->property("text").toString(), u"ftp://example.org/x"_s);
        QCOMPARE(files->rowCount(), 4);

        // A server that never answers can be cancelled.
        QVERIFY(controller->addAddresses(server.url(u"/slow"_s).toString()));
        QTRY_COMPARE(server.requests.size(), 2);
        QCOMPARE(value(4, FileModel::State), u"running"_s);
        controller->remove(4);
        QCOMPARE(files->rowCount(), 4);
        controller->clear();
        QCOMPARE(files->rowCount(), 0);
        QVERIFY(!controller->isReady());
        // cleanup() closes the window while this one is running.
        controller->addAddresses(server.url(u"/slow"_s).toString());
        QTRY_COMPARE(server.requests.size(), 3);
    }

    void checksumsAreKept()
    {
        const QString abc = u"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"_s;
        HttpServer server;
        server.answer("/abc", "abc");
        const auto open = [&] {
            window.reset();
            window = std::make_unique<Window>();
            return window->select<ChecksumController>(u"checksum"_s);
        };
        const auto value = [](ChecksumController *controller, int row, int role) {
            return controller->files()->index(row, 0).data(role).toString();
        };
        const auto state = [&](ChecksumController *controller, int row) {
            return value(controller, row, FileModel::State);
        };
        auto *controller = window->select<ChecksumController>(u"checksum"_s);
        write(path(u"a b.txt"_s), "abc");
        controller->addFiles({QUrl::fromLocalFile(path(u"a b.txt"_s)), QUrl::fromLocalFile(path(u"missing"_s)), server.url(u"/abc"_s)});
        QTRY_VERIFY(state(controller, 0) == "ok"_L1 && state(controller, 1) == "error"_L1 && state(controller, 2) == "ok"_L1);
        const QString error = value(controller, 1, FileModel::Detail);
        QUrl secret = server.url(u"/slow"_s);
        secret.setUserInfo(u"me:secret"_s);
        controller->addAddresses(secret.toString());
        QTRY_COMPARE(server.requests.size(), 2);

        // Everything is there again without reading anything, even if the file is gone.
        QVERIFY(QFile::remove(path(u"a b.txt"_s)));
        controller = open();
        QCOMPARE(controller->files()->rowCount(), 4);
        QVERIFY(controller->isReady());
        QCOMPARE(value(controller, 0, FileModel::Name), u"a b.txt"_s);
        QCOMPARE(value(controller, 0, FileModel::Hash), abc);
        QCOMPARE(value(controller, 1, FileModel::Detail), error);
        QCOMPARE(value(controller, 2, FileModel::Hash), abc);
        QCOMPARE(state(controller, 3), u"error"_s); // was not finished
        QCOMPARE(server.requests.size(), 2);
        const QString saved = QSettings(QSettings::IniFormat, QSettings::UserScope, u"caki"_s, u"checksums"_s).value("files").toString();
        QVERIFY(saved.contains("/slow"_L1) && !saved.contains("secret"_L1));

        // An algorithm that cannot be computed any more does not cost the known hash.
        controller->setOption(u"algorithm"_s, u"md5"_s);
        QTRY_COMPARE(state(controller, 0), u"error"_s);
        QCOMPARE(value(controller, 2, FileModel::Hash), u"900150983cd24fb0d6963f7d28e17f72"_s);
        controller->setOption(u"algorithm"_s, u"sha256"_s);
        QCOMPARE(state(controller, 0), u"ok"_s);
        QCOMPARE(value(controller, 0, FileModel::Hash), abc);

        // What the user removes stays away.
        controller->remove(1);
        controller = open();
        QCOMPARE(controller->files()->rowCount(), 3);
        controller->clear();
        controller = open();
        QCOMPARE(controller->files()->rowCount(), 0);
        QVERIFY(!controller->isReady());
    }

    void dropFiles_data()
    {
        // Without the portal, or with a key it does not know, the paths have to do.
        QTest::addColumn<QByteArray>("key");
        QTest::newRow("paths") << QByteArray();
        QTest::newRow("unknown key") << QByteArray("0\0", 2);
    }

    void dropFiles()
    {
        QFETCH(const QByteArray, key);
        write(path(u"a.json"_s), "[1]");
        QMimeData data;
        data.setUrls({QUrl::fromLocalFile(path(u"a.json"_s))});
        if (!key.isEmpty()) {
            data.setData(u"application/vnd.portal.filetransfer"_s, key);
        }
        const auto drop = [&](const QQuickItem *target) {
            const QPointF place = target->mapToScene(QPointF(target->width() / 2, target->height() / 2));
            QDragEnterEvent enter(place.toPoint(), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(window->root, &enter);
            QDropEvent event(place, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(window->root, &event);
        };
        const TextController *text = window->select(u"json-format"_s);
        drop(window->area());
        QTRY_COMPARE(text->text(), u"[\n    1\n]\n"_s);
        auto *checksums = window->select<ChecksumController>(u"checksum"_s);
        drop(window->item(u"files"_s));
        QTRY_VERIFY(checksums->isReady());
        QCOMPARE(checksums->files()->index(0, 0).data(FileModel::Name).toString(), u"a.json"_s);
    }

    void metainfoSort()
    {
        TextController *controller = window->select(u"metainfo-sort"_s);
        const QString source = path(u"org.example.App.metainfo.xml.in"_s);
        write(source, "<component><name>N</name><id>org.example.App</id></component>");
        controller->load(QUrl::fromLocalFile(source));
        QTRY_COMPARE(controller->text(), u"<component>\n    <id>org.example.App</id>\n\n    <name>N</name>\n</component>\n"_s);
        QCOMPARE(severity(controller), u"warning"_s); // tells what is missing
        QCOMPARE(controller->suggestedFile(), QUrl::fromLocalFile(source));
        QMetaObject::invokeMethod(window->area(), "undo");
        QVERIFY(controller->text().startsWith("<component><name>"_L1));
    }

    void nugetSources()
    {
        HttpServer server;
        for (const char *path : {"/a.ref/8.0.1/a.ref.8.0.1.nupkg", "/a.ref/8.0.2/a.ref.8.0.2.nupkg", "/b/8.0.2/b.8.0.2.nupkg", "/c/1.2.3-rc.1/c.1.2.3-rc.1.nupkg"}) {
            server.answer(path, "abc");
        }
        server.answer("/b/8.0.1/b.8.0.1.nupkg", "", "404 Not Found");
        auto *controller = window->select<NugetController>(u"nuget-sources"_s);
        controller->setServer(server.url(u"/"_s));
        const auto states = [&] {
            QStringList found;
            for (int row = 0; row < controller->files()->rowCount(); ++row) {
                found.append(controller->files()->index(row, 0).data(FileModel::State).toString());
            }
            return found.join(u' ');
        };
        const QQuickItem *message = window->root->findChild<QQuickItem *>(u"errorMessage"_s);
        QQuickItem *packages = window->item(u"packages"_s);
        const auto add = [&] {
            QMetaObject::invokeMethod(window->item(u"addPackages"_s), "clicked");
        };

        // A list from a script, with line breaks, while the version is missing
        QGuiApplication::clipboard()->setText(u"\"A.Ref\",\n    \"B\",\n    C/1.2.3-rc.1\n"_s);
        QMetaObject::invokeMethod(packages, "paste");
        add();
        QVERIFY(message->isVisible());
        QCOMPARE(controller->files()->rowCount(), 0);
        window->item(u"version"_s)->setProperty("text", u"8.0.1"_s);
        add();
        QVERIFY(!message->isVisible());
        QVERIFY(packages->property("text").toString().isEmpty());
        QTRY_COMPARE(states(), u"ok error ok"_s);
        QCOMPARE(controller->files()->index(1, 0).data(FileModel::Detail).toString(), u"There is no such package or version"_s);
        QVERIFY(!controller->isReady()); // one is missing

        // Another version is fetched for all but those with their own.
        const qsizetype requests = server.requests.size();
        QVERIFY(controller->setVersion(u"8.0.2"_s));
        QTRY_COMPARE(states(), u"ok ok ok"_s);
        QCOMPARE(server.requests.size(), requests + 2);
        QVERIFY(controller->isReady());
        const QString file = path(u"sources.json"_s);
        controller->save(QUrl::fromLocalFile(file));
        controller->copyAll();
        QCOMPARE(QString::fromUtf8(read(file)), QGuiApplication::clipboard()->text());
        const QJsonArray sources = QJsonDocument::fromJson(read(file)).array();
        QCOMPARE(sources.size(), 3);
        QCOMPARE(sources[0][u"dest-filename"].toString(), u"A.Ref.8.0.2.nupkg"_s);
        QCOMPARE(sources[2][u"url"].toString(), server.url(u"/c/1.2.3-rc.1/c.1.2.3-rc.1.nupkg"_s).toString());

        QVERIFY(!controller->setVersion(u"8/0"_s));
        QVERIFY(message->isVisible());

        // The list and version are there after a restart, without another download.
        window.reset();
        window = std::make_unique<Window>();
        controller = window->select<NugetController>(u"nuget-sources"_s);
        QCOMPARE(states(), u"ok ok ok"_s);
        QCOMPARE(window->item(u"version"_s)->property("text").toString(), u"8.0.2"_s);
        QVERIFY(controller->isReady());
        controller->copyAll();
        QCOMPARE(QGuiApplication::clipboard()->text(), QString::fromUtf8(read(file)));
        QCOMPARE(server.requests.size(), requests + 2);
    }

    void changedFileLosesOldHashes()
    {
        auto *controller = window->select<ChecksumController>(u"checksum"_s);
        const auto wait = [&](const QString &hash) {
            return QTest::qWaitFor([&] {
                return controller->files()->index(0, 0).data(FileModel::Hash).toString().startsWith(hash);
            });
        };
        write(path(u"x"_s), "abc");
        controller->addFiles({QUrl::fromLocalFile(path(u"x"_s))});
        QVERIFY(wait(u"ba7816bf"_s));
        QTest::qWait(20);
        write(path(u"x"_s), "");
        controller->setOption(u"algorithm"_s, u"md5"_s);
        QVERIFY(wait(u"d41d8cd9"_s));
        controller->setOption(u"algorithm"_s, u"sha256"_s);
        QVERIFY(wait(u"e3b0c442"_s));
    }

    void pasteIsUndoable()
    {
        TextController *controller = window->select(u"css-minify"_s);
        controller->replaceText(u"a{}"_s);
        QGuiApplication::clipboard()->setText(u"b{}"_s);
        controller->paste();
        QCOMPARE(controller->text(), u"b{}"_s);
        QMetaObject::invokeMethod(window->area(), "undo");
        QCOMPARE(controller->text(), u"a{}"_s);
    }

    void largeInput()
    {
        TextController *controller = window->select(u"json-format"_s);
        controller->replaceText(u'[' + QStringList(20'000, u"{\"i\":1,\"s\":\"%1\"}"_s.arg(QString(40, u'x'))).join(u',') + u']');
        controller->apply();
        QTRY_COMPARE_WITH_TIMEOUT(controller->text().count(u'\n'), 80'002, 20'000);
        QVERIFY(!window->isHighlighted());
        controller->replaceText(u"[1]"_s);
        QTRY_VERIFY(window->isHighlighted());

        controller = window->select(u"css-minify"_s);
        controller->replaceText(u"a { b: c }\n"_s.repeated(30'000));
        QTRY_VERIFY_WITH_TIMEOUT(controller->isReady(), 20'000);
        controller->replaceText(u"a{}"_s);
        controller->apply();
        QTRY_COMPARE(controller->text(), u"a{}\n"_s);
        QTRY_VERIFY(window->isHighlighted());
    }

    void undoToLargeText()
    {
        TextController *controller = window->select(u"css-beautify"_s);
        const QString text = u"a{b:c}"_s.repeated(3000); // one long line
        controller->replaceText(text);
        controller->apply();
        QTRY_VERIFY_WITH_TIMEOUT(controller->text().count(u'\n') > 3000 && window->isHighlighted(), 20'000);
        window->area()->forceActiveFocus();
        QList<bool> seen;
        const auto connection = connect(controller->document(), &QTextDocument::contentsChanged, this, [&] {
            if (controller->text() == text) {
                seen.append(window->isHighlighted());
            }
        });
        QTest::keyClick(window->root, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(controller->text(), text);
        QVERIFY(!seen.isEmpty() && !seen.contains(true));
        QTest::qWait(300);
        QVERIFY(!window->isHighlighted());
        disconnect(connection);
        QTest::keyClick(window->root, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(controller->text() != text && window->isHighlighted());

        // Changing the colors of long text must not take quadratic time.
        const QString pretty = controller->text();
        window->area()->setProperty("cursorPosition", 100);
        window->backend.colorThemes()->setCurrent(u"dark"_s);
        QTRY_COMPARE(window->editor()->property("theme").toString(), u"Breeze Dark"_s);
        QVERIFY(window->isHighlighted());
        QCOMPARE(controller->text(), pretty);
        QCOMPARE(window->area()->property("cursorPosition").toInt(), 100);
        window->backend.colorThemes()->setCurrent(u"system"_s);
    }

    void largePasteWithTheKeyboard()
    {
        TextController *controller = window->select(u"json-format"_s);
        window->area()->forceActiveFocus();
        QGuiApplication::clipboard()->setText(u'[' + u"1,\n"_s.repeated(200'000) + u"1]"_s);
        QTest::keyClick(window->root, Qt::Key_V, Qt::ControlModifier);
        QTRY_VERIFY_WITH_TIMEOUT(controller->isReady(), 20'000);
        QVERIFY(!window->isHighlighted());
    }

    void closeRightAfterTyping()
    {
        window->select(u"convert"_s)->replaceText(u"[1]"_s);
        window->backend.shutdown();
        QTest::qWait(300);
        window->select(u"js-beautify"_s)->replaceText(u"a=1;"_s.repeated(20'000));
        window->select(u"js-beautify"_s)->apply();
        // cleanup() closes the window while the tool is running.
    }

    void colorTheme()
    {
        Backend &backend = window->backend;
        QCOMPARE(backend.colorThemes()->current(), u"system"_s);
        window->select(u"json-format"_s);
        const auto check = [&](bool dark) {
            QTest::qWait(200);
            QCOMPARE(window->editor()->property("dark").toBool(), dark);
            QCOMPARE(window->area()->property("color").value<QColor>().lightness() > 128, dark);
            QCOMPARE(window->root->grabWindow().pixelColor(5, window->root->height() / 2).lightness() < 128, dark);
        };
        backend.colorThemes()->setCurrent(u"dark"_s);
        check(true);
        QCOMPARE(Window().backend.colorThemes()->current(), u"dark"_s);
        backend.colorThemes()->setCurrent(u"light"_s);
        check(false);
        backend.colorThemes()->setCurrent(u"dark"_s);
        window->select(u"convert"_s); // a page that is created after the switch
        check(true);
        backend.colorThemes()->setCurrent(u"system"_s);
        QVERIFY(!qApp->dynamicPropertyNames().contains("KDE_COLOR_SCHEME_PATH"));
    }

    void languageFromTheSettings()
    {
        const QByteArray before = qgetenv("LANGUAGE");
        const QLocale locale;
        const auto restore = qScopeGuard([&] {
            QSettings().remove("language"_L1);
            language::apply();
            qputenv("LANGUAGE", before);
            QLocale::setDefault(locale);
        });
        Backend &settings = window->backend;
        QCOMPARE(settings.language(), QString());
        QVERIFY(!settings.languageNeedsRestart());
        const QVariantList choices = settings.languages();
        QVERIFY(choices.size() >= 2);
        QCOMPARE(choices[0].toMap()[u"value"_s].toString(), QString());
        QCOMPARE(choices[1].toMap()[u"text"_s].toString(), u"English"_s);

        settings.setLanguage(u"en"_s);
        QVERIFY(settings.languageNeedsRestart());
        qputenv("LANGUAGE", "tr");
        language::apply(); // as at the next start
        QVERIFY(!settings.languageNeedsRestart());
        QCOMPARE(qgetenv("LANGUAGE"), "en");
        QCOMPARE(QLocale().language(), QLocale::English);

        // There is no such translation, so nothing changes.
        qputenv("LANGUAGE", "tr");
        QSettings().setValue("language"_L1, u"xx"_s);
        language::apply();
        QCOMPARE(language::current(), QString());
        QCOMPARE(qgetenv("LANGUAGE"), "tr");
    }

    /// Runs in Turkish and alone, since the texts of the first window were English.
    void textsOfTheLibraries()
    {
        if (QLocale().language() != QLocale::Turkish || QStandardPaths::locate(QStandardPaths::GenericDataLocation, u"locale/tr/LC_MESSAGES/libkirigami6_qt.qm"_s).isEmpty()) {
            QSKIP("Needs the Turkish translations of KDE");
        }
        QTest::qWait(500);
        QStringList texts;
        QObjectList objects = window->root->findChildren<QObject *>();
        QList<QQuickItem *> items{window->root->contentItem()};
        for (qsizetype i = 0; i < items.size(); ++i) {
            objects.append(items[i]);
            items += items[i]->childItems();
        }
        for (const QObject *object : std::as_const(objects)) {
            texts.append(object->property("text").toString().remove(u'&'));
            texts.append(object->property("tooltip").toString());
        }
        QVERIFY(texts.contains(u"Daha fazla eylem"_s));
        // Not those that the application has too, whose translations may not be installed yet
        for (const QString &text : {u"More Actions"_s, u"Select All"_s, u"Close"_s, u"Close drawer"_s}) {
            QVERIFY2(!texts.contains(text), qPrintable(text));
        }
        // A standard key was only a number in the tooltips.
        QVERIFY(texts.filter(QRegularExpression(u"kısayolu ile"_s)).filter(QRegularExpression(u" \\d+ "_s)).isEmpty());
        QVERIFY(texts.filter(QRegularExpression(u"… \\(\\d+\\)$"_s)).isEmpty());
    }

    void menu()
    {
        Backend &backend = window->backend;
        QTest::qWait(300);
        const auto button = [&]() -> QQuickItem * {
            for (QQuickItem *item : itemsOf(window->root->contentItem())) {
                const auto *action = item->property("action").value<QObject *>();
                if (item->isVisible() && action && action->objectName() == "menuButton"_L1) {
                    return item;
                }
            }
            return nullptr;
        };
        const auto click = [&](const QQuickItem *item) {
            QTest::mouseClick(window->root, Qt::LeftButton, {}, item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint());
        };
        const auto visible = [&](const QString &name) -> QQuickItem * {
            QQuickItem *item = find(window->root->contentItem(), name);
            return item && item->isVisible() ? item : nullptr;
        };
        // It is at the right end, also in a narrow window, and has text like the other buttons.
        for (const int width : {window->root->minimumWidth(), 960}) {
            window->root->setWidth(width);
            QTest::qWait(400);
            for (const bool text : {false, true}) {
                backend.setShowActionText(text);
                QTRY_VERIFY(button());
                QTRY_COMPARE(button()->property("display").toInt() != 0, text);
                const double end = button()->mapToScene({button()->width(), 0}).x();
                QVERIFY(end <= width && end > width - 20);
            }
        }
        click(button());
        QTRY_VERIFY(visible(u"quick-dark"_s));
        QTest::qWait(300);
        for (const QString &mode : {u"dark"_s, u"light"_s, u"dark"_s}) {
            click(visible("quick-"_L1 + mode));
            QTRY_COMPARE(backend.colorThemes()->mode(), mode);
            QTRY_VERIFY(visible("quick-"_L1 + mode) && visible("quick-"_L1 + mode)->property("checked").toBool());
        }
        if (const QString pictures = qEnvironmentVariable("CAKI_PICTURES"); !pictures.isEmpty()) {
            QTest::qWait(400);
            window->root->grabWindow().save(pictures + "/menu.png"_L1);
        }
        backend.colorThemes()->setCurrent(u"system"_s);
        // The last entry is about Caki.
        const auto entry = [&]() -> QQuickItem * {
            for (QQuickItem *item : itemsOf(window->root->contentItem())) {
                const auto *action = item->property("action").value<QObject *>();
                if (item->isVisible() && action && action->objectName() == "aboutAction"_L1) {
                    return item;
                }
            }
            return nullptr;
        };
        QTRY_VERIFY(entry());
        click(entry());
        QTRY_VERIFY(window->root->findChild<QQuickItem *>(u"aboutPage"_s));
        auto *about = window->root->findChild<QQuickItem *>(u"aboutPage"_s);
        QTRY_VERIFY(about->window() && about->window() != window->root && about->window()->isVisible());
        about->window()->close();
        QTRY_VERIFY(!window->root->findChild<QQuickItem *>(u"aboutPage"_s));
    }

    void shortcuts()
    {
        // The menu does not show them, but the page does, and they work.
        for (const QString &name : {u"settingsAction"_s, u"shortcutsAction"_s, u"aboutAction"_s}) {
            const auto *action = window->root->findChild<QObject *>(name);
            QVERIFY(action && action->property("shortcut").value<QKeySequence>().isEmpty());
        }
        const auto opens = [&](const QKeySequence &keys, const QString &name) {
            window->root->requestActivate();
            QTRY_VERIFY(window->root->isActive());
            QTest::keySequence(window->root, keys);
            QTRY_VERIFY(window->root->findChild<QQuickItem *>(name));
            auto *page = window->root->findChild<QQuickItem *>(name);
            QTRY_VERIFY(page->window() && page->window() != window->root && page->window()->isVisible());
            if (name == "shortcutsPage"_L1) {
                QStringList texts;
                for (const QQuickItem *item : itemsOf(page)) {
                    texts.append(item->property("text").toString());
                }
                for (const QKeySequence &known : {QKeySequence(u"Ctrl+F1"_s), QKeySequence(u"Ctrl+Return"_s), QKeySequence(u"Ctrl+Shift+C"_s), QKeySequence(QKeySequence::Save)}) {
                    QVERIFY2(texts.contains(known.toString(QKeySequence::NativeText)), qPrintable(known.toString()));
                }
                if (const QString pictures = qEnvironmentVariable("CAKI_PICTURES"); !pictures.isEmpty()) {
                    QTest::qWait(400);
                    page->window()->grabWindow().save(pictures + "/shortcuts.png"_L1);
                }
            }
            page->window()->close();
            QTRY_VERIFY(!window->root->findChild<QQuickItem *>(name));
        };
        opens(QKeySequence(u"Ctrl+F1"_s), u"shortcutsPage"_s);
        // Not every platform has keys for the settings.
        if (const QKeySequence keys(QKeySequence::Preferences); !keys.isEmpty()) {
            opens(keys, u"settingsPage"_s);
        } else {
            qInfo("No keys for the settings here");
        }
    }

    void dialogsOpenAndClose_data()
    {
        QTest::addColumn<QString>("action");
        QTest::addColumn<QString>("page");
        QTest::newRow("about") << u"aboutAction"_s << u"aboutPage"_s;
        QTest::newRow("settings") << u"settingsAction"_s << u"settingsPage"_s;
        QTest::newRow("shortcuts") << u"shortcutsAction"_s << u"shortcutsPage"_s;
    }

    void dialogsOpenAndClose()
    {
        QFETCH(QString, action);
        QFETCH(QString, page);
        for (int i = 0; i < 2; ++i) {
            const Dialog dialog = openDialog(action, page);
            QVERIFY(dialog.page && dialog.window);
            dialog.window->close();
            QTRY_VERIFY(!window->root->findChild<QQuickItem *>(page));
        }
        QVERIFY(messages.filter(u"graphics scene"_s).isEmpty());
        QVERIFY(messages.filter(u"Error"_s).isEmpty());
    }

    void settingsLeaveTheWindowMaximized()
    {
        window->root->showMaximized();
        QTRY_COMPARE(window->root->visibility(), QWindow::Maximized);
        const Dialog dialog = openDialog(u"settingsAction"_s, u"settingsPage"_s);
        QVERIFY(dialog.page);
        QTest::qWait(300); // for what the page does a moment later
        QCOMPARE(window->root->visibility(), QWindow::Maximized);

        // The colors that were chosen for the code are shown for the dark and the light themes.
        Backend &backend = window->backend;
        const QVariantList dark = backend.codeSchemes(true);
        backend.setDarkCodeScheme(dark.at(3).toMap().value(u"value"_s).toString());
        backend.colorThemes()->setCurrent(u"light"_s);
        QTRY_COMPARE(find(dialog.page, u"schemeSetting"_s)->property("currentIndex").toInt(), 0);
        backend.colorThemes()->setCurrent(u"dark"_s);
        QTRY_COMPARE(find(dialog.page, u"schemeSetting"_s)->property("currentIndex").toInt(), 3);
        QCOMPARE(window->root->visibility(), QWindow::Maximized);
        dialog.window->close();
        window->root->showNormal();
    }

    void fontOfTheText()
    {
        Backend &backend = window->backend;
        window->select(u"json-format"_s)->replaceText(u"[1, 2]"_s);
        const auto used = [this] {
            return window->area()->property("font").value<QFont>();
        };
        const QFont system = used();
        QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        font.setPointSize(20);
        font.setBold(true);
        backend.setCodeFont(font);
        QCOMPARE(used(), system); // It only counts if that of the system is not wanted.

        const Dialog dialog = openDialog(u"settingsAction"_s, u"settingsPage"_s);
        QVERIFY(dialog.page);
        find(dialog.page, u"settingsTabs"_s)->setProperty("currentIndex", 1);
        QTRY_VERIFY(find(dialog.page, u"systemFontSetting"_s)->isVisible());
        QVERIFY(!find(dialog.page, u"fontSetting"_s)->isVisible());
        QMetaObject::invokeMethod(find(dialog.page, u"systemFontSetting"_s), "click");
        QVERIFY(!backend.usesSystemFont());
        QTRY_VERIFY(find(dialog.page, u"fontSetting"_s)->isVisible());
        QTRY_VERIFY(used().pointSize() == 20 && used().bold());
        QCOMPARE(window->area()->property("text").toString(), u"[1, 2]"_s);

        // The dialog of KDE
        const auto chooser = [] {
            for (QWidget *widget : QApplication::topLevelWidgets()) {
                if (widget->objectName() == "fontDialog"_L1) {
                    return qobject_cast<KFontChooserDialog *>(widget);
                }
            }
            return static_cast<KFontChooserDialog *>(nullptr);
        };
        for (const bool accept : {false, true}) {
            QMetaObject::invokeMethod(find(dialog.page, u"fontSetting"_s), "click");
            QTRY_VERIFY(chooser() && chooser()->isVisible());
            QCOMPARE(chooser()->windowHandle()->transientParent(), dialog.page->window());
            QCOMPARE(chooser()->font().pointSize(), 20);
            QFont other = font;
            other.setPointSize(17);
            chooser()->setFont(other, true);
            accept ? chooser()->accept() : chooser()->reject();
            QTRY_VERIFY(!chooser());
            QTRY_COMPARE(used().pointSize(), accept ? 17 : 20);
        }
        if (const QString pictures = qEnvironmentVariable("CAKI_PICTURES"); !pictures.isEmpty()) {
            QTest::qWait(300);
            dialog.page->window()->grabWindow().save(pictures + "/font.png"_L1);
        }
        {
            const Window other;
            QVERIFY(!other.backend.usesSystemFont());
            QCOMPARE(other.backend.codeFont(), backend.codeFont());
        }
        dialog.window->close();
    }

    void editorOptions()
    {
        Backend &backend = window->backend;
        TextController *controller = window->select(u"json-format"_s);
        controller->replaceText(u"[\"%1\"]\n\t2"_s.arg(u"word "_s.repeated(400)));
        QQuickItem *area = window->area();
        QTRY_VERIFY(window->isHighlighted());
        const auto lines = [&] {
            return area->property("contentHeight").toDouble();
        };
        const double height = lines();
        QVERIFY(area->property("contentWidth").toDouble() > 5000);
        backend.setWrapsLines(true);
        QTRY_VERIFY(lines() > height * 2);
        QVERIFY(area->property("contentWidth").toDouble() <= area->width() + 1);
        QCOMPARE(controller->text().count(u'\n'), 1);
        if (const QString pictures = qEnvironmentVariable("CAKI_PICTURES"); !pictures.isEmpty()) {
            QTest::qWait(300);
            window->root->grabWindow().save(pictures + "/wrap.png"_L1);
        }
        backend.setWrapsLines(false);
        QTRY_COMPARE(lines(), height);

        const double tab = area->property("tabStopDistance").toDouble();
        backend.setTabWidth(8);
        QVERIFY(std::abs(area->property("tabStopDistance").toDouble() - 2 * tab) < 5);
        const double left = area->mapToScene({0, 0}).x();
        QVERIFY(window->item(u"lineNumbers"_s)->isVisible());
        backend.setShowsLineNumbers(false);
        QTRY_VERIFY(!window->item(u"lineNumbers"_s)->isVisible() && area->mapToScene({0, 0}).x() < left - 20);

        const auto theme = [this] {
            return window->editor()->property("theme").toString();
        };
        backend.setHighlightsCode(false);
        QVERIFY(!window->isHighlighted());
        controller->replaceText(u"[1]"_s);
        QTest::qWait(50);
        QVERIFY(!window->isHighlighted());
        backend.setHighlightsCode(true);
        QVERIFY(window->isHighlighted());
        // Each kind of interface has its own scheme.
        const bool dark = window->editor()->property("dark").toBool();
        const QString usual = theme();
        dark ? backend.setLightCodeScheme(u"Solarized Light"_s) : backend.setDarkCodeScheme(u"Dracula"_s);
        QTest::qWait(50);
        QCOMPARE(theme(), usual);
        const QString wanted = dark ? u"Dracula"_s : u"Solarized Light"_s;
        QVERIFY(std::ranges::any_of(backend.codeSchemes(dark), [&](const QVariant &scheme) {
            return scheme.toMap()[u"value"_s] == wanted;
        }));
        dark ? backend.setDarkCodeScheme(wanted) : backend.setLightCodeScheme(wanted);
        QTRY_COMPARE(theme(), wanted);

        // The first tool
        window->select(u"css-minify"_s);
        QCOMPARE(Window().backend.currentIndex(), backend.currentIndex());
        backend.setStartTool(u"json-format"_s);
        {
            const Window other;
            QCOMPARE(other.backend.controllers()[other.backend.currentIndex()]->toolId(), u"json-format"_s);
            QVERIFY(!other.backend.showsLineNumbers());
            QCOMPARE(other.backend.tabWidth(), 8);
        }
        backend.setStartTool(u"gone"_s); // from another version
        QCOMPARE(Window().backend.currentIndex(), backend.currentIndex());
    }

    void largeTextDoesNotWrap()
    {
        window->backend.setWrapsLines(true);
        TextController *controller = window->select(u"json-format"_s);
        // Each change of the width would take long.
        controller->replaceText(u'[' + u"1,"_s.repeated(300'000) + u"1]"_s);
        QTRY_VERIFY(window->area()->property("contentWidth").toDouble() > 100'000);
        controller->replaceText(u'[' + u"1,"_s.repeated(20'000) + u"1]"_s);
        QTRY_VERIFY(window->area()->property("contentWidth").toDouble() <= window->area()->width() + 1);
        QCOMPARE(window->item(u"lineNumbers"_s)->property("lineCount").toInt(), 1);
    }

    void settingsAreReset()
    {
        Backend &backend = window->backend;
        auto *controller = window->select(u"convert"_s);
        controller->setOption(u"indent"_s, u"2"_s);
        const Dialog dialog = openDialog(u"settingsAction"_s, u"settingsPage"_s);
        QMetaObject::invokeMethod(find(dialog.page, u"actionTextSetting"_s), "click");
        QMetaObject::invokeMethod(find(dialog.page, u"systemFontSetting"_s), "click");
        backend.setLanguage(u"de"_s);
        backend.colorThemes()->setCurrent(u"dracula"_s);
        QFont font = backend.codeFont();
        font.setPointSize(20);
        backend.setCodeFont(font);
        QVERIFY(!backend.showActionText() && !backend.usesSystemFont());

        // Nothing happens without an answer.
        auto *question = dialog.page->findChild<QObject *>(u"resetDialog"_s);
        QMetaObject::invokeMethod(find(dialog.page, u"resetSettings"_s), "click");
        QTRY_VERIFY(question->property("opened").toBool());
        QCOMPARE(question->property("parent").value<QQuickItem *>()->window(), dialog.page->window());
        if (const QString pictures = qEnvironmentVariable("CAKI_PICTURES"); !pictures.isEmpty()) {
            QTest::qWait(300);
            dialog.page->window()->grabWindow().save(pictures + "/reset.png"_L1);
        }
        QMetaObject::invokeMethod(question, "close");
        QTRY_VERIFY(!question->property("visible").toBool());
        QVERIFY(!backend.showActionText());

        QMetaObject::invokeMethod(find(dialog.page, u"resetSettings"_s), "click");
        QTRY_VERIFY(question->property("opened").toBool());
        QMetaObject::invokeMethod(dialog.page->findChild<QObject *>(u"confirmReset"_s), "trigger");
        QVERIFY(backend.showActionText() && backend.usesSystemFont());
        QCOMPARE(backend.language(), QString());
        QCOMPARE(backend.colorThemes()->current(), u"system"_s);
        QVERIFY(backend.codeFont().pointSize() != 20);
        backend.colorThemes()->setMode(u"dark"_s);
        QCOMPARE(backend.colorThemes()->current(), u"dark"_s); // and not Dracula
        backend.resetSettings(false);
        QTest::qWait(100);
        QVERIFY(find(dialog.page, u"actionTextSetting"_s)->property("checked").toBool());
        // Only what is no setting is left.
        QCOMPARE(controller->optionValues()[u"indent"_s].toString(), u"2"_s);
        QCOMPARE(QSettings().allKeys(), QStringList{u"tools/convert/indent"_s});
        // The options of the tools only if wanted
        QMetaObject::invokeMethod(find(dialog.page, u"resetSettings"_s), "click");
        QTRY_VERIFY(question->property("opened").toBool());
        QObject *withTools = dialog.page->findChild<QObject *>(u"resetTools"_s);
        QVERIFY(withTools && !withTools->property("checked").toBool());
        withTools->setProperty("checked", true);
        controller->replaceText(u"{\"a\": 1}"_s);
        QMetaObject::invokeMethod(dialog.page->findChild<QObject *>(u"confirmReset"_s), "trigger");
        QCOMPARE(controller->optionValues()[u"indent"_s].toString(), u"4"_s);
        QCOMPARE(controller->text(), u"{\"a\": 1}"_s); // It is not converted by this.
        QCOMPARE(QSettings().allKeys(), QStringList());
        {
            // A new window has the same as this one.
            Window other;
            QVERIFY(other.backend.showActionText() && other.backend.usesSystemFont());
            QCOMPARE(other.backend.colorThemes()->current(), u"system"_s);
        }
        dialog.window->close();
    }

    void settings()
    {
        Backend &backend = window->backend;
        window->select(u"json-format"_s)->replaceText(u"[1]"_s);
        const Dialog dialog = openDialog(u"settingsAction"_s, u"settingsPage"_s);
        QVERIFY(dialog.page && dialog.window);

        QVERIFY(backend.showActionText());
        QStringList labels;
        for (const QQuickItem *item : itemsOf(window->editor())) {
            if (item->isVisible()) {
                labels.append(item->property("text").toString().remove(u'&'));
            }
        }
        for (const QString &text : {u"Format"_s, u"Open…"_s, u"Paste"_s, u"Clear"_s, u"Save…"_s, u"Copy"_s}) {
            QVERIFY2(labels.contains(backend.i18n(text)), qPrintable(text));
        }
        QMetaObject::invokeMethod(find(dialog.page, u"actionTextSetting"_s), "click");
        QVERIFY(!backend.showActionText());

        // The themes have tabs, each of which starts at its top.
        QQuickItem *tabs = find(dialog.page, u"settingsTabs"_s);
        QCOMPARE(tabs->property("count").toInt(), 4);
        const auto take = [&](const QString &name) {
            if (const QString folder = qEnvironmentVariable("CAKI_PICTURES"); !folder.isEmpty()) {
                QTest::qWait(500);
                dialog.page->window()->grabWindow().save(folder + u'/' + name);
            }
        };
        take(u"general.png"_s);
        tabs->setProperty("currentIndex", 1);
        QTRY_VERIFY(find(dialog.page, u"wrapSetting"_s)->isVisible() && !find(dialog.page, u"languageSetting"_s)->isVisible());
        take(u"editor.png"_s);
        QMetaObject::invokeMethod(find(dialog.page, u"wrapSetting"_s), "click");
        QVERIFY(backend.wrapsLines());
        backend.setWrapsLines(false);
        tabs->setProperty("currentIndex", 0);
        // The tabs are as wide as the settings, with and without a scroll bar.
        const auto isBelowTabs = [&](const QString &name) {
            const auto isAt = [](const QQuickItem *item, double left, double right) {
                return std::abs(item->mapToScene({0, 0}).x() - left) < 3 && std::abs(item->mapToScene({item->width(), 0}).x() - right) < 3;
            };
            const double left = tabs->mapToScene({0, 0}).x();
            const double right = left + tabs->width();
            QQuickItem *last = nullptr;
            QMetaObject::invokeMethod(tabs, "itemAt", Q_RETURN_ARG(QQuickItem *, last), Q_ARG(int, 3));
            const QQuickItem *setting = find(dialog.page, name);
            // The cards of the themes are in a grid with a margin.
            const bool matches = name.startsWith("theme-"_L1) ? isAt(setting->parentItem()->parentItem(), left, right) || isAt(setting->parentItem(), left + 8, right - 8) : isAt(setting, left, right);
            return last && isAt(last, right - tabs->width() / 4, right) && matches;
        };
        QTRY_VERIFY(isBelowTabs(u"languageSetting"_s));
        // The tabs stay above the settings when the window gets larger.
        const int width = dialog.page->window()->width();
        dialog.page->window()->setWidth(1800);
        QTRY_VERIFY(dialog.page->width() == 1800 && std::abs(tabs->mapToScene({tabs->width() / 2, 0}).x() - 900) < 2);
        QTRY_VERIFY(isBelowTabs(u"languageSetting"_s));
        take(u"wide.png"_s);
        dialog.page->window()->setWidth(width);
        QTRY_COMPARE(dialog.page->width(), width);
        QVERIFY(find(dialog.page, u"languageSetting"_s)->isVisible() && !find(dialog.page, u"theme-dracula"_s)->isVisible());
        tabs->setProperty("currentIndex", 2);
        QTRY_VERIFY(!find(dialog.page, u"languageSetting"_s)->isVisible() && find(dialog.page, u"theme-dracula"_s)->isVisible());
        QTRY_VERIFY(isBelowTabs(u"theme-dracula"_s));
        auto *flickable = dialog.page->property("flickable").value<QQuickItem *>();
        QTRY_COMPARE(flickable->property("contentY").toDouble(), flickable->property("originY").toDouble() - flickable->property("topMargin").toDouble());

        const auto cards = [&](bool onlyChecked) {
            QStringList names;
            for (const QQuickItem *item : itemsOf(dialog.page)) {
                if (item->objectName().startsWith("theme-"_L1) && (!onlyChecked || item->property("checked").toBool())) {
                    names.append(item->objectName());
                }
            }
            return names;
        };
        QCOMPARE(cards(false).size(), civit::Themes::ids().size());
        QCOMPARE(cards(true), QStringList());
        QMetaObject::invokeMethod(find(dialog.page, u"theme-dracula"_s), "click");
        QTRY_COMPARE(window->editor()->property("theme").toString(), u"Dracula"_s);
        QCOMPARE(cards(true), QStringList{u"theme-dracula"_s});
        take(u"dark.png"_s);
        QVERIFY(window->editor()->property("dark").toBool() && window->isHighlighted());
        {
            Window other;
            QCOMPARE(other.backend.colorThemes()->current(), u"dracula"_s);
            QVERIFY(!other.backend.showActionText());
        }
        // Light and dark bring back what was chosen last.
        backend.colorThemes()->setMode(u"light"_s);
        QCOMPARE(backend.colorThemes()->current(), u"light"_s);
        backend.colorThemes()->setMode(u"dark"_s);
        QCOMPARE(backend.colorThemes()->current(), u"dracula"_s);
        tabs->setProperty("currentIndex", 0);
        take(u"remembered.png"_s);
        QMetaObject::invokeMethod(find(dialog.page, u"theme-dark"_s), "click"); // Breeze again
        QCOMPARE(cards(true), QStringList{u"theme-dark"_s});
        backend.colorThemes()->setCurrent(u"system"_s);
        dialog.window->close();
    }

    void lightAndDarkThemesAreRemembered()
    {
        Backend &backend = window->backend;
        backend.colorThemes()->setCurrent(u"dracula"_s);
        backend.colorThemes()->setCurrent(u"solarized-light"_s);
        QCOMPARE(backend.colorThemes()->mode(), u"light"_s);
        backend.colorThemes()->setMode(u"system"_s);
        QCOMPARE(backend.colorThemes()->current(), u"system"_s);
        {
            Window other; // They are kept, too.
            QCOMPARE(other.backend.colorThemes()->mode(), u"system"_s);
            other.backend.colorThemes()->setMode(u"dark"_s);
            QCOMPARE(other.backend.colorThemes()->current(), u"dracula"_s);
            other.backend.colorThemes()->setMode(u"light"_s);
            QCOMPARE(other.backend.colorThemes()->current(), u"solarized-light"_s);
        }
        QSettings settings;
        settings.setValue("darkTheme"_L1, u"solarized-light"_s); // not a dark one
        settings.setValue("lightTheme"_L1, u"gone"_s);
        settings.setValue("theme"_L1, u"nord"_s); // as from a version that did not remember
        {
            Window other;
            QCOMPARE(other.backend.colorThemes()->mode(), u"dark"_s);
            other.backend.colorThemes()->setMode(u"light"_s);
            QCOMPARE(other.backend.colorThemes()->current(), u"light"_s);
            other.backend.colorThemes()->setMode(u"dark"_s);
            QCOMPARE(other.backend.colorThemes()->current(), u"nord"_s);
        }
        backend.colorThemes()->setCurrent(u"light"_s);
        backend.colorThemes()->setCurrent(u"dark"_s);
        backend.colorThemes()->setCurrent(u"system"_s);
    }

    void themesOfKate()
    {
        QQmlComponent component(qmlEngine(window->editor()));
        component.setData("import QtQml; import org.kde.syntaxhighlighting; QtObject { property var names: Repository.themes.map(theme => theme.name) }", {});
        const std::unique_ptr<QObject> object(component.create());
        QVERIFY2(object, qPrintable(component.errorString()));
        QVariant value = object->property("names");
        if (value.canConvert<QJSValue>()) {
            value = value.value<QJSValue>().toVariant();
        }
        QStringList names = value.toStringList();
        QStringList ours;
        for (const QString &id : civit::Themes::ids()) {
            ours.append(civit::Themes::name(id));
        }
        names.sort();
        ours.sort();
        QCOMPARE(ours, names);
    }
};

int main(int argc, char **argv)
{
    QStandardPaths::setTestModeEnabled(true);
    setupStyle();
    QApplication app(argc, argv);
    setupApplication();
    UiTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "uitest.moc"
