// Keeps the translation files complete.

#include <QDir>
#include <QDirIterator>
#include <QRegularExpression>
#include <QTest>

using namespace Qt::StringLiterals;

class PoTest : public QObject
{
    Q_OBJECT

    const QDir m_root{QStringLiteral(SOURCE_ROOT)};

    QString read(const QString &path) const
    {
        QFile file(m_root.filePath(path));
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
    }

    QStringList sources(const QStringList &patterns) const
    {
        QStringList found;
        QDirIterator files(m_root.filePath(u"src"_s), patterns, QDir::Files, QDirIterator::Subdirectories);
        while (files.hasNext()) {
            found.append(m_root.relativeFilePath(files.next()));
        }
        return found;
    }

private Q_SLOTS:
    void potfilesIsComplete()
    {
        static const QRegularExpression translated(u"\\b(_|ngettext|i18n)\\(\\s*\""_s);
        QStringList expected;
        for (const QString &name : QDir(m_root.filePath(u"data"_s)).entryList({u"*.in"_s}, QDir::Files)) {
            expected.append("data/"_L1 + name);
        }
        for (const QString &path : sources({u"*.cpp"_s, u"*.h"_s, u"*.qml"_s})) {
            if (read(path).contains(translated)) {
                expected.append(path);
            }
        }
        std::ranges::sort(expected);
        QStringList listed = read(u"po/POTFILES"_s).split(u'\n', Qt::SkipEmptyParts);
        listed.removeIf([](const QString &line) {
            return line.startsWith(u'#');
        });
        QCOMPARE(listed, expected);
    }

    void templateHasTheQmlStrings()
    {
        // xgettext does not know QML and reads it as C.
        static const QRegularExpression string(u"\\bi18n\\((\"(?:[^\"\\\\]|\\\\.)*\")"_s);
        const QString messages = read(u"po/caki.pot"_s).remove("\"\n\""_L1);
        for (const QString &path : sources({u"*.qml"_s})) {
            const QString text = read(path);
            for (const auto &match : string.globalMatch(text)) {
                QVERIFY2(messages.contains("msgid "_L1 + match.captured(1) + u'\n'), qPrintable(path + match.captured(1)));
            }
        }
    }

    void resourcesHaveAllQml()
    {
        const QString resources = read(u"src/caki.qrc"_s);
        for (const QString &path : sources({u"*.qml"_s})) {
            QVERIFY2(resources.contains(path.sliced(4)), qPrintable(path));
        }
    }
};

QTEST_GUILESS_MAIN(PoTest)
#include "potest.moc"
