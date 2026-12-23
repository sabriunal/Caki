// Tests of the tools for JSON, YAML and XML, and of reading files

#include "core/textio.h"
#include "core/xml.h"
#include "core/yaml.h"
#include "tools/tools.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>

using namespace caki;

namespace {

const Tool &tool(QStringView id)
{
    static const ToolList tools = createTools();
    return **std::ranges::find(tools, id, &Tool::id);
}

Result run(const QString &id, const QString &text, const QVariantMap &options = {})
{
    return execute(tool(id), text, options);
}

QString output(const QString &id, const QString &text, const QVariantMap &options = {})
{
    const Result result = run(id, text, options);
    return result.failed() ? u"FAILED: "_s + result.diagnostics.first().message : result.output;
}

QString toYaml(const QString &json)
{
    return output(u"convert"_s, json);
}

Result fromYaml(const QString &yaml, const QString &indent = u"4"_s)
{
    return run(u"convert"_s, yaml, {{u"input"_s, u"yaml"_s}, {u"indent"_s, indent}});
}

QJsonValue parsed(const QString &json)
{
    return QJsonDocument::fromJson("[" + json.toUtf8() + "]").array().first();
}

void write(const QString &path, const QByteArray &data)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

const QStringList Tricky{
    u"yes"_s, u"on"_s, u"null"_s, u"~"_s, u""_s, u"1.10"_s, u"1e5"_s, u"0o17"_s, u"0x1F"_s, u"010"_s, u"2024-01-01"_s, u"1:30"_s, u"<<"_s, u"="_s,
    u" a "_s, u"a: b"_s, u"# c"_s, u"a\nb\n"_s, u"a \nb"_s, u"\tx\ny"_s, u"\u0085"_s, u"😀"_s, u"-"_s, QString(500, u'x'),
};

} // namespace

class CoreTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void toolsAndTheirOrder()
    {
        QStringList ids;
        for (const auto &tool : createTools()) {
            ids.append(tool->id);
        }
        QCOMPARE(ids,
                 QStringList({u"convert"_s, u"json-format"_s, u"xml-format"_s, u"json-validate"_s, u"xml-validate"_s, u"css-minify"_s, u"js-minify"_s,
                              u"css-beautify"_s, u"js-beautify"_s}));
    }

    void emptyAndGarbage()
    {
        const QStringList garbage{
            QString(QChar(0)), QString(QChar(0xD800)), u"{"_s, u"<"_s, QString(100'000, u'['), u"%"_s, u"&a [*a]"_s, u"`${"_s.repeated(5000), u"<a>"_s.repeated(5000),
        };
        for (const auto &tool : createTools()) {
            QVERIFY(execute(*tool, u" \n"_s).diagnostics.isEmpty());
            for (const QString &text : garbage) {
                execute(*tool, text);
                execute(*tool, text, {{u"input"_s, u"yaml"_s}});
            }
        }
    }

    // JSON

    void jsonFormatIsLossless()
    {
        const QString text = u"{\"b\":1.10,\"a\":[],\"b\":1e400,\"n\":123456789012345678901234567890,\"t\":\"ğ/\"}"_s;
        const Result result = run(u"json-format"_s, text, {{u"indent"_s, u"none"_s}});
        QCOMPARE(result.output, text + u'\n');
        QCOMPARE(result.diagnostics.size(), 1);
        QCOMPARE(result.diagnostics[0].severity, Severity::Warning);
    }

    void jsonLayout()
    {
        const QString text = u"{\"b\": [1, {\"c\": null}], \"a\": {}, \"ş\": [[], true]}"_s;
        QCOMPARE(output(u"json-format"_s, text),
                 u"{\n    \"b\": [\n        1,\n        {\n            \"c\": null\n        }\n    ],\n    \"a\": {},\n    \"ş\": [\n        [],\n        true\n    ]\n}\n"_s);
        QCOMPARE(output(u"json-format"_s, text, {{u"indent"_s, u"tab"_s}, {u"sort"_s, true}, {u"ascii"_s, true}}),
                 u"{\n\t\"a\": {},\n\t\"b\": [\n\t\t1,\n\t\t{\n\t\t\t\"c\": null\n\t\t}\n\t],\n\t\"\\u015f\": [\n\t\t[],\n\t\ttrue\n\t]\n}\n"_s);
    }

    void jsonErrors_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<int>("line");
        QTest::addColumn<int>("column");
        QTest::newRow("colon") << u"{\n  \"a\": 1,\n  \"b\" 2\n}"_s << 3 << 7;
        QTest::newRow("NaN") << u"[\"NaN\",\n NaN]"_s << 2 << 2;
        QTest::newRow("string") << u"[\n \"a"_s << 2 << 2;
        QTest::newRow("comma") << u"[1,\n]"_s << 1 << 3;
        QTest::newRow("number") << u"[01]"_s << 1 << 3;
        QTest::newRow("escape") << u"\"a\\x\""_s << 1 << 3;
        QTest::newRow("control") << u"\"a\tb\""_s << 1 << 3;
        QTest::newRow("extra") << u"1\n2"_s << 2 << 1;
        QTest::newRow("key") << u"{a: 1}"_s << 1 << 2;
    }

    void jsonErrors()
    {
        QFETCH(QString, text);
        const Diagnostic error = run(u"json-validate"_s, text).diagnostics.first();
        QCOMPARE(error.severity, Severity::Error);
        QTEST(error.line, "line");
        QTEST(error.column, "column");
    }

    void jsonLoneSurrogateSurvives()
    {
        QCOMPARE(output(u"json-format"_s, u"\"\\ud800\""_s), u"\"\\ud800\"\n"_s);
    }

    void comments()
    {
        const QString text = u"{ // x\n \"url\": \"https://a/*b*/\", /* ç\n */ \"a\": 1 }"_s;
        QList<Diagnostic> found;
        const QString stripped = json::stripComments(text, found);
        QCOMPARE(parsed(stripped), QJsonValue(QJsonObject{{u"url"_s, u"https://a/*b*/"_s}, {u"a"_s, 1}}));
        QCOMPARE(stripped.size(), text.size());
        QCOMPARE(found.size(), 2);
        QCOMPARE(std::pair(found[0].line, found[0].column), std::pair(1, 3));
        QCOMPARE(std::pair(found[1].line, found[1].column), std::pair(2, 27));
        QVERIFY(run(u"json-validate"_s, text).failed());
        QVERIFY(!run(u"json-validate"_s, text, {{u"comments"_s, true}}).failed());
    }

    // Cases from test_json_remove_comments in flatpak-json2yaml
    void upstreamComments_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("expected");
        QTest::newRow("empty") << u""_s << u""_s;
        QTest::newRow("glob") << u"\"/tmp/*.txt\""_s << u"\"/tmp/*.txt\""_s;
        QTest::newRow("before") << u"/*foo*/\nbar"_s << u"\nbar"_s;
        QTest::newRow("lines") << u"  /*fo\no*/   \nbar"_s << u"\n\nbar"_s;
        QTest::newRow("around") << u"/*foo*/\nquux\n/*bar*/"_s << u"\nquux\n"_s;
    }

    void upstreamComments()
    {
        QFETCH(QString, text);
        QList<Diagnostic> found;
        QStringList lines = json::stripComments(text, found).split(u'\n');
        for (QString &line : lines) {
            line = line.trimmed();
        }
        QTEST(lines.join(u'\n'), "expected");
    }

    // YAML

    void flatpakManifest()
    {
        const QString text = uR"({
    /* yorum */
    "id": "org.example.App",
    "runtime-version": "6.10",
    "finish-args": ["--share=ipc", "--filesystem=xdg-config/kdeglobals:ro"],
    "modules": [{"name": "a", "build-commands": ["echo ğ\nmake"]}]
})"_s;
        QCOMPARE(toYaml(text), uR"(id: org.example.App
runtime-version: '6.10'
finish-args:
  - --share=ipc
  - --filesystem=xdg-config/kdeglobals:ro
modules:
  - name: a
    build-commands:
      - |-
        echo ğ
        make
)"_s);
    }

    void blankLineBetweenModules()
    {
        const QString text = uR"({"modules": ["shared.json", "other.json",
            {"name": "a", "sources": [{"type": "dir"}, {"type": "file"}], "modules": [{"name": "a1"}, {"name": "a2"}]},
            {"name": "b", "build-commands": ["cat <<E\nmodules:\n  - name: x\n  - name: y\nE\n"]},
            {"name": "c", "post-install": ["keep\nme\n\n"]},
            {"name": "d"}]})"_s;
        const QString converted = toYaml(text);
        QCOMPARE(converted, uR"(modules:
  - shared.json
  - other.json

  - name: a
    sources:
      - type: dir
      - type: file
    modules:
      - name: a1

      - name: a2

  - name: b
    build-commands:
      - |
        cat <<E
        modules:
          - name: x
          - name: y
        E

  - name: c
    post-install:
      - |+
        keep
        me

  - name: d
)"_s);
        QCOMPARE(parsed(fromYaml(converted).output), parsed(text));
    }

    void jsonYamlJson()
    {
        QJsonObject data{{u"k"_s, QJsonArray::fromStringList(Tricky)}, {u"n"_s, QJsonArray{1, -2, 1.5, 1e5, 1e-7, 0, true, QJsonValue::Null, QJsonArray(), QJsonObject()}}};
        for (const QString &text : Tricky) {
            data[text] = text;
        }
        const QString json = QString::fromUtf8(QJsonDocument(data).toJson());
        QCOMPARE(parsed(fromYaml(toYaml(json)).output), QJsonValue(data));
    }

    void quotesForOldReaders()
    {
        // YAML 1.1 would not read these as strings.
        QCOMPARE(toYaml(u"[\"on\", \"2024-01-01\", \"1:30\", \"010\", \"1_0\", 1e5]"_s),
                 u"- 'on'\n- '2024-01-01'\n- '1:30'\n- '010'\n- '1_0'\n- 1.0e+5\n"_s);
    }

    void yamlCoreSchema()
    {
        const Result result = fromYaml(u"a: on\nb: 2024-01-01\nc: 1.10\nd: 0x1F\ne: 010\nf:\ng: True\nh: .5\n3: x\ni: 0xFFFFFFFFFFFFFFFFFF\nj: +1e16\n"_s, u"2"_s);
        QCOMPARE(result.output,
                 u"{\n  \"a\": \"on\",\n  \"b\": \"2024-01-01\",\n  \"c\": 1.10,\n  \"d\": 31,\n  \"e\": 10,\n  \"f\": null,\n  \"g\": true,\n  \"h\": 0.5,\n  \"3\": \"x\",\n"
                 "  \"i\": 4722366482869645213695,\n  \"j\": 1e+16\n}\n"_s);
    }

    void yamlMergeDuplicatesAndDocuments()
    {
        Result result = fromYaml(u"a: &x {p: 1, q: 2}\nb:\n  <<: *x\n  q: 3"_s);
        QCOMPARE(parsed(result.output)[u"b"_s], QJsonValue(QJsonObject{{u"p"_s, 1}, {u"q"_s, 3}}));
        QVERIFY(result.diagnostics.isEmpty());
        result = fromYaml(u"a: 1\na: 2"_s);
        QCOMPARE(parsed(result.output), QJsonValue(QJsonObject{{u"a"_s, 2}}));
        QCOMPARE(result.diagnostics.first().line, 2);
        QCOMPARE(parsed(fromYaml(u"a\n---\nb"_s).output), QJsonValue(QJsonArray{u"a"_s, u"b"_s}));
    }

    void yamlErrors()
    {
        for (const QString &text : {u".nan"_s, u"!foo x"_s, u"&a [*a]"_s, u"? [a]\n: b"_s, u"a: b: c"_s, u"\x01"_s, u"*b"_s, u"{<<: 1}"_s, u"!!int x"_s}) {
            const Result result = fromYaml(text);
            QVERIFY2(result.failed(), qPrintable(text));
            QCOMPARE(result.diagnostics.first().line, 1);
            QVERIFY(!result.diagnostics.first().message.contains("Unexpected"_L1));
        }
    }

    void yamlBomb()
    {
        QString text = u"a0: &a0 [x]\n"_s;
        for (int i = 1; i < 10; ++i) {
            text += u"a%1: &a%1 [%2]\n"_s.arg(i).arg(QStringList(9, u"*a%1"_s.arg(i - 1)).join(", "_L1));
        }
        QList<Diagnostic> warnings;
        QVERIFY_THROWS_EXCEPTION(ToolError, yaml::parse(text, warnings, 10'000));
        QVERIFY(fromYaml(text).diagnostics.first().message.contains("too large"_L1));
    }

    void convertOptions()
    {
        const Tool &convert = tool(u"convert");
        QVariantMap options = convert.defaults();
        QCOMPARE(convert.languages(options).input, u"jsonc"_s);
        QCOMPARE(convert.languages(options).output, u"yaml"_s);
        QCOMPARE(convert.suffix(options), u".yml"_s);
        QCOMPARE(convert.hiddenOptions(options), QStringList{u"indent"_s});
        QCOMPARE(convert.optionsForFile(u".YAML"_s), QVariantMap({{u"input"_s, u"yaml"_s}}));
        QVERIFY(convert.optionsForFile(u".txt"_s).isEmpty());
        options[u"input"_s] = u"yaml"_s;
        QCOMPARE(convert.languages(options).output, u"json"_s);
        QCOMPARE(convert.suffix(options), u".json"_s);
        QVERIFY(convert.hiddenOptions(options).isEmpty());
    }

    // XML

    void xmlFormat()
    {
        const QString text =
            u"<?xml version=\"1.0\" encoding=\"UTF-8\"?><!-- üst --><a><b x=\"1\"/><!--c-->"
            "<p>Merhaba <i>x</i> <b>y</b></p><c><![CDATA[<&]]></c><d> </d></a>"_s;
        const QString pretty = output(u"xml-format"_s, text);
        QCOMPARE(pretty, uR"(<?xml version="1.0" encoding="UTF-8"?>
<!-- üst -->
<a>
    <b x="1"/>
    <!--c-->
    <p>Merhaba <i>x</i> <b>y</b></p>
    <c><![CDATA[<&]]></c>
    <d> </d>
</a>
)"_s);
        QCOMPARE(output(u"xml-format"_s, pretty), pretty);
        QCOMPARE(output(u"xml-format"_s, u"<a> <b/>\n<c/> </a>"_s, {{u"indent"_s, u"none"_s}}), u"<a><b/><c/></a>\n"_s);
        QCOMPARE(output(u"xml-format"_s, u"<a>\u00a0<b/></a>"_s), u"<a>\u00a0<b/></a>\n"_s);
    }

    void xmlKeepsDoctypeEntitiesAndSpace()
    {
        const QString pretty = output(u"xml-format"_s, u"<!DOCTYPE a [\n<!ENTITY e \"x\">\n]>\n<a><b xml:space=\"preserve\"> <c/> </b><d>&e;</d></a>"_s);
        QVERIFY(pretty.contains("<!ENTITY e \"x\">"_L1));
        QVERIFY(pretty.contains("<d>&e;</d>"_L1));
        QVERIFY(pretty.contains("<b xml:space=\"preserve\"> <c/> </b>"_L1));
        const QString xhtml =
            u"<!DOCTYPE html PUBLIC \"-//W3C//DTD XHTML 1.0 Strict//EN\" \"http://www.w3.org/TR/xhtml1/DTD/xhtml1-strict.dtd\">\n"
            "<html xmlns=\"http://www.w3.org/1999/xhtml\">\n    <head/>\n    <br/>\n</html>\n"_s;
        QCOMPARE(output(u"xml-format"_s, xhtml), xhtml);
    }

    void xmlNodesOutsideRoot()
    {
        QCOMPARE(output(u"xml-format"_s, u"<!--1--><?p q?><!DOCTYPE a SYSTEM 'a.dtd'><!--2--><a>x</a><!--3--><!--4-->"_s),
                 u"<!--1-->\n<?p q?>\n<!DOCTYPE a SYSTEM \"a.dtd\">\n<!--2-->\n<a>x</a>\n<!--3-->\n<!--4-->\n"_s);
    }

    void xmlExternalEntityIsNotRead()
    {
        QTemporaryDir folder;
        write(folder.filePath(u"s"_s), "GIZLI");
        const QString text = u"<!DOCTYPE a [<!ENTITY e SYSTEM \"file://%1\">]><a>&e;</a>"_s.arg(folder.filePath(u"s"_s));
        QVERIFY(!output(u"xml-format"_s, text).contains("GIZLI"_L1));
        QVERIFY(output(u"xml-format"_s, text).contains("&e;"_L1));
    }

    void xmlValidate()
    {
        QCOMPARE(run(u"xml-validate"_s, u"<a/>"_s).diagnostics.first().severity, Severity::Ok);
        const Diagnostic error = run(u"xml-validate"_s, u"<a>\n<b></a>"_s).diagnostics.first();
        QCOMPARE(error.severity, Severity::Error);
        QCOMPARE(error.line, 2);
        QVERIFY(run(u"xml-validate"_s, u"<x:a/>"_s).failed());

        QTemporaryDir folder;
        write(folder.filePath(u"s.xsd"_s), "<xs:schema xmlns:xs=\"http://www.w3.org/2001/XMLSchema\"><xs:element name=\"a\" type=\"xs:int\"/></xs:schema>");
        write(folder.filePath(u"s.rng"_s), "<element name=\"a\" xmlns=\"http://relaxng.org/ns/structure/1.0\"><text/></element>");
        write(folder.filePath(u"s.dtd"_s), "<!ELEMENT a (#PCDATA)>");
        for (const QString &name : {u"s.xsd"_s, u"s.rng"_s, u"s.dtd"_s}) {
            const QVariantMap options{{u"schema"_s, folder.filePath(name)}};
            QVERIFY2(!run(u"xml-validate"_s, u"<a>1</a>"_s, options).failed(), qPrintable(name));
            const Result result = run(u"xml-validate"_s, u"<b>1</b>"_s, options);
            QVERIFY2(result.failed(), qPrintable(name));
            QCOMPARE(result.diagnostics.first().line, 1);
            QVERIFY(result.diagnostics.first().message != "libxml2"_L1);
        }
        write(folder.filePath(u"x.xsd"_s), "<a/>");
        write(folder.filePath(u"x.dtd"_s), "<!ELEMENT");
        const std::pair<QString, QLatin1StringView> broken[] = {
            {u"x.xsd"_s, "Invalid schema"_L1},
            {u"x.dtd"_s, "Invalid schema"_L1},
            {u"yok.xsd"_s, "Could not read the schema"_L1},
            {u"yok.dtd"_s, "Could not read the schema"_L1},
        };
        for (const auto &[name, message] : broken) {
            const Result result = run(u"xml-validate"_s, u"<a/>"_s, {{u"schema"_s, folder.filePath(name)}});
            QVERIFY2(result.diagnostics.first().message.startsWith(message), qPrintable(name + result.diagnostics.first().message));
        }
    }

    // Files

    void textEncoding()
    {
        const QString text = u"<?xml version=\"1.0\" encoding=\"ISO-8859-9\"?>\n<a>ğş</a>\n"_s;
        const QByteArray data = "<?xml version=\"1.0\" encoding=\"ISO-8859-9\"?>\n<a>\xF0\xFE</a>\n";
        QCOMPARE(textio::decode(data), text);
        QCOMPARE(textio::encode(text), data);
        QCOMPARE(output(u"xml-format"_s, text), text);
        QVERIFY(!textio::encode(u"<?xml version=\"1.0\" encoding=\"ISO-8859-1\"?><a>ğ</a>"_s));
        QVERIFY(!textio::encode(u"<?xml version=\"1.0\" encoding=\"ISO-8859-9\"?><a>😀</a>"_s));
        const QString wide = u"<?xml version=\"1.0\" encoding=\"UTF-16\"?><a>ğ</a>"_s;
        QCOMPARE(textio::decode(*textio::encode(wide)), wide);
        QCOMPARE(textio::decode("\xEF\xBB\xBF\xC3\xA7"), u"ç"_s);
        QCOMPARE(textio::decode(QByteArray("\xFF\xFE\xE7\x00", 4)), u"ç"_s);
        QVERIFY(!textio::decode(QByteArray("\xFF\xFE\x00\xD8\x01", 5)));
        QVERIFY(!textio::decode("\xF0\xFE"));
    }
};

QTEST_GUILESS_MAIN(CoreTest)
#include "coretest.moc"
