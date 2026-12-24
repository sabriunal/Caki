// Tests of the tools for JSON, YAML and XML, and of reading files

#include "httpserver.h"

#include "core/checksum.h"
#include "core/nuget.h"
#include "core/textio.h"
#include "core/xml.h"
#include "core/yaml.h"
#include "tools/tools.h"

#include <QCryptographicHash>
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
                 QStringList({u"convert"_s, u"metainfo-sort"_s, u"nuget-sources"_s, u"json-format"_s, u"xml-format"_s, u"checksum"_s, u"json-validate"_s, u"xml-validate"_s, u"css-minify"_s, u"js-minify"_s,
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

    void metainfoSort()
    {
        const auto indent = QVariantMap{{u"indent"_s, u"2"_s}};
        const QString text =
            u"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!-- license -->\n<component type=\"desktop-application\">\n"
            "<!-- about the file -->\n\n"
            "<releases><release version=\"1\"/></releases> <!-- newest first -->\n"
            "<custom/>\n<!-- the long text -->\n<!-- in two comments -->\n<description><p>a <em>b</em></p></description>\n"
            "<url type=\"help\">h</url><url type=\"vcs-browser\">v</url><url type=\"homepage\">w</url>"
            "<summary>s</summary><name>N</name><name xml:lang=\"tr\">T</name><provides/><branding/><keywords/>"
            "<developer_name translate=\"no\">D</developer_name><developer_name xml:lang=\"tr\">E</developer_name>"
            "<content_rating/><project_license>MIT</project_license><metadata_license>CC0-1.0</metadata_license>"
            "<launchable/><id>org.example.App</id>\n<!-- end -->\n</component>"_s;
        const Result result = run(u"metainfo-sort"_s, text, indent);
        const QString expected =
            u"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!-- license -->\n<component type=\"desktop-application\">\n"
            "  <!-- about the file -->\n\n"
            "  <id>org.example.App</id>\n\n"
            "  <metadata_license>CC0-1.0</metadata_license>\n  <project_license>MIT</project_license>\n\n"
            "  <name>N</name>\n  <name xml:lang=\"tr\">T</name>\n  <summary>s</summary>\n\n"
            "  <developer id=\"org.example\">\n    <name translate=\"no\">D</name>\n    <name xml:lang=\"tr\">E</name>\n  </developer>\n\n"
            "  <url type=\"homepage\">w</url>\n  <url type=\"vcs-browser\">v</url>\n  <url type=\"help\">h</url>\n  <launchable/>\n  <content_rating/>\n\n"
            "  <keywords/>\n\n  <branding/>\n\n  <provides/>\n\n  <custom/>\n\n"
            "  <!-- the long text -->\n  <!-- in two comments -->\n  <description>\n    <p>a <em>b</em></p>\n  </description>\n\n"
            "  <!-- newest first -->\n  <releases>\n    <release version=\"1\"/>\n  </releases>\n  <!-- end -->\n</component>\n"_s;
        QCOMPARE(result.output, expected);
        QCOMPARE(result.diagnostics.size(), 2);
        QVERIFY(result.diagnostics[0].message.contains("org.example"_L1));
        QVERIFY(result.diagnostics[1].message.endsWith("<url type=\"bugtracker\">, <screenshots>"_L1));
        QVERIFY(!result.failed());
        QCOMPARE(output(u"metainfo-sort"_s, expected, indent), expected);
    }

    void metainfoOldFormats()
    {
        const auto indent = QVariantMap{{u"indent"_s, u"2"_s}};
        const QString text =
            u"<application>\n<!-- from 2013 -->\n<id type=\"desktop\">org.example.App.desktop</id><licence>CC0</licence>"
            "<project_license>GPL-2.0+ and LGPLv3+ and GPL-2.0-only</project_license>"
            "<name translatable=\"no\">N</name><description>a &amp; b</description>"
            "<screenshots><screenshot type=\"default\" width=\"8\" height=\"6\">https://x.org/?a&amp;b</screenshot></screenshots>"
            "<provides><mimetype>a/b</mimetype></provides><mimetypes><mimetype>a/b</mimetype><mimetype>c/d</mimetype></mimetypes>"
            "<updatecontact>x</updatecontact><metadata><value key=\"k\">v</value></metadata></application>"_s;
        const Result result = run(u"metainfo-sort"_s, text, indent);
        QCOMPARE(result.output,
                 u"<component type=\"desktop-application\">\n  <!-- from 2013 -->\n  <id>org.example.App.desktop</id>\n\n"
                 "  <metadata_license>CC0-1.0</metadata_license>\n  <project_license>GPL-2.0-or-later and LGPL-3.0-or-later and GPL-2.0-only</project_license>\n\n"
                 "  <name translate=\"no\">N</name>\n\n"
                 "  <launchable type=\"desktop-id\">org.example.App.desktop</launchable>\n\n"
                 "  <provides>\n    <mediatype>a/b</mediatype>\n    <mediatype>c/d</mediatype>\n  </provides>\n\n"
                 "  <update_contact>x</update_contact>\n  <custom>\n    <value key=\"k\">v</value>\n  </custom>\n\n"
                 "  <description>\n    <p>a &amp; b</p>\n  </description>\n\n"
                 "  <screenshots>\n    <screenshot type=\"default\">\n      <image width=\"8\" height=\"6\">https://x.org/?a&amp;b</image>\n    </screenshot>\n  </screenshots>\n"
                 "</component>\n"_s);
        QVERIFY(result.diagnostics.first().message.contains(u"<application> → <component type=\"desktop-application\">"_s));
        const Result again = run(u"metainfo-sort"_s, result.output, indent);
        QCOMPARE(again.output, result.output);
        QCOMPARE(again.diagnostics.size(), 1); // only what is missing

        QVERIFY(output(u"metainfo-sort"_s, u"<component type=\"webapp\"/>"_s).contains("web-application"_L1));
        QVERIFY(output(u"metainfo-sort"_s, u"<application><id type=\"font\">a</id></application>"_s).startsWith("<component type=\"font\">"_L1));
        const QString telegram = output(u"metainfo-sort"_s, u"<component><id>org.telegram.desktop</id><developer_name>T</developer_name></component>"_s);
        QVERIFY(telegram.contains("<developer id=\"org.telegram\">"_L1));
        const std::pair<QString, QString> sites[] = {
            {u"https://www.libreoffice.org/discover/"_s, u"<developer id=\"org.libreoffice\">"_s},
            {u"https://github.com/Intel/media-driver"_s, u"<developer id=\"io.github.intel\">"_s},
            {u"https://github.com/"_s, u"<developer>"_s},
            {u"nowhere"_s, u"<developer>"_s},
        };
        for (const auto &[site, developer] : sites) {
            const QString sorted = output(u"metainfo-sort"_s, u"<component><id>a.desktop</id><url type=\"homepage\">%1</url><developer_name>D</developer_name></component>"_s.arg(site));
            QVERIFY2(sorted.contains(developer), qPrintable(sorted));
        }
    }

    void metainfoWrapping()
    {
        const auto wrapped = [&](const QString &description, const QString &width = u"80"_s) {
            const QString text = output(u"metainfo-sort"_s, u"<component><description>%1</description></component>"_s.arg(description), {{u"width"_s, width}});
            return text.section(u"<description>\n"_s, 1).section(u"\n    </description>"_s, 0, 0);
        };
        const QString words = u"word "_s.repeated(20);
        const QString broken =
            u"        <p>\n"
            "            word word word word word word word word word word word word word\n"
            "            word word word word word word <em>a b</em>,\n"
            "            <code>x &amp;&amp; y</code>.\n"
            "        </p>"_s;
        const QString paragraph = u"<p>"_s + words.chopped(5) + u" <em>a\n   b</em>, <code>x &amp;&amp; y</code>.</p>"_s;
        QCOMPARE(wrapped(paragraph), broken);
        QCOMPARE(wrapped(broken), broken);
        QCOMPARE(wrapped(u"<ul><li>\n  short\n  text\n</li></ul>"_s), u"        <ul>\n            <li>short text</li>\n        </ul>"_s);
        // Exactly as long as allowed, and one more
        const QString fitting = u"        <p>"_s + u"a "_s.repeated(32) + u"b</p>"_s;
        QCOMPARE(fitting.size(), 80);
        QCOMPARE(wrapped(fitting), fitting);
        QCOMPARE(wrapped(u"<p>"_s + u"a "_s.repeated(32) + u"bc</p>"_s).count(u'\n'), 2);
        // A long word, a no-break space and CDATA stay whole.
        const QString address = u"https://example.org/"_s + QString(100, u'x');
        QVERIFY(wrapped(u"<p>a %1 b</p>"_s.arg(address)).contains(u"\n            "_s + address + u'\n'));
        const QString noBreak = u"a\u00a0"_s.repeated(50) + u"b"_s;
        QVERIFY(wrapped(u"<p>%1</p>"_s.arg(noBreak)).contains(noBreak));
        const QString data = u"        <p><![CDATA[%1]]></p>"_s.arg(words);
        QCOMPARE(wrapped(data), data);
        QCOMPARE(wrapped(paragraph, u"0"_s), u"        "_s + paragraph);
        // Elsewhere a line break would be part of the text.
        const QString summary = u"<summary>"_s + words + u"</summary>"_s;
        QVERIFY(output(u"metainfo-sort"_s, u"<component>%1</component>"_s.arg(summary)).contains(summary));
    }

    void metainfoEmptyReleases()
    {
        const auto sort = [&](const QString &release) {
            const Result result = run(u"metainfo-sort"_s, u"<component><metadata_license/><name/><summary/><id/><description/><releases>%1</releases></component>"_s.arg(release));
            return std::pair(result.output.section(u"<releases>\n        "_s, 1).section(u"\n    </releases>"_s, 0, 0), result.diagnostics.size());
        };
        const QString single = u"<release version=\"1\" date=\"2026-01-01\"/>"_s;
        const QString begin = single.chopped(2) + u'>';
        for (const QString &empty : {u"<description></description>"_s, u"\n <description/>\n"_s, u"<description>\n<p> </p>\n</description><description xml:lang=\"tr\"/>"_s}) {
            QCOMPARE(sort(begin + empty + u"</release>"_s), std::pair(single, 1));
        }
        QCOMPARE(sort(begin + u"\n</release>"_s), std::pair(single, 0));
        QCOMPARE(sort(single), std::pair(single, 0));
        // What has content stays, and so does the rest of the release.
        QCOMPARE(sort(begin + u"<description/><url>x</url></release>"_s).first, begin + u"\n            <url>x</url>\n        </release>"_s);
        for (const QString &kept : {u"<description><p>a</p></description>"_s, u"<description><!--a--></description>"_s, u"<!--a-->"_s}) {
            const auto [text, warnings] = sort(begin + kept + u"</release>"_s);
            QVERIFY2(text.contains(u'a') && text.endsWith("</release>"_L1), qPrintable(text));
            QCOMPARE(warnings, 0);
        }
    }

    void metainfoLaunchables()
    {
        const auto sort = [&](const QString &launchables) {
            return run(u"metainfo-sort"_s, u"<component><metadata_license/><name/><summary/><id>org.example.App</id>%1</component>"_s.arg(launchables));
        };
        const QString app = u"<launchable type=\"desktop-id\">org.example.App.desktop</launchable>"_s;
        const QString other = u"<launchable type=\"desktop-id\">org.example.App-extra.desktop</launchable>"_s;
        QVERIFY(sort(app).diagnostics.isEmpty());

        // The same one twice is a mistake that can be repaired.
        Result result = sort(app + app);
        QCOMPARE(result.output.count("<launchable"_L1), 1);
        QCOMPARE(result.diagnostics.size(), 1);
        QVERIFY(result.diagnostics.first().message.startsWith("A repeated"_L1));

        // Of different ones none is lost.
        result = sort(other + app);
        QCOMPARE(result.output.count("<launchable"_L1), 2);
        QCOMPARE(result.diagnostics.size(), 1);
        QVERIFY(result.diagnostics.first().message.endsWith("there are 2. Keep the main one, probably org.example.App.desktop"_L1));

        // A component may have several services.
        QVERIFY(sort(u"<launchable type=\"service\">a.service</launchable><launchable type=\"service\">b.service</launchable>"_s).diagnostics.isEmpty());
    }

    void metainfoProblems()
    {
        QVERIFY(run(u"metainfo-sort"_s, u"<a/>"_s).failed());
        const Diagnostic error = run(u"metainfo-sort"_s, u"<component>\n<id>a</id>\n<name>b</name> note\n</component>"_s).diagnostics.first();
        QCOMPARE(error.severity, Severity::Error);
        QCOMPARE(error.line, 3);
        // Only applications need all tags, and only open source has a tracker.
        QCOMPARE(run(u"metainfo-sort"_s, u"<component type=\"addon\"/>"_s).diagnostics.first().message,
                 u"Required tags are missing: <id>, <metadata_license>, <name>, <summary>"_s);
        QVERIFY(!run(u"metainfo-sort"_s, u"<component type=\"desktop\"><project_license>LicenseRef-proprietary=x</project_license></component>"_s)
                     .diagnostics.first().message.contains("bugtracker"_L1));
        const QString both = output(u"metainfo-sort"_s, u"<component><developer id=\"x\"/><developer_name>D</developer_name></component>"_s);
        QVERIFY(!both.contains("developer_name"_L1));
        QCOMPARE(both.count("<developer"_L1), 1);
        QVERIFY(output(u"metainfo-sort"_s, u"<component><_summary>s</_summary><_name>n</_name></component>"_s).contains("<_name>n</_name>\n    <_summary>"_L1));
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

    // Checksums

    void checksumOfFile()
    {
        QTemporaryDir folder;
        const QByteArray data(3'000'001, 'x');
        write(folder.filePath(u"x"_s), data);
        for (const Choice &algorithm : checksum::algorithms()) {
            const checksum::Sums sums = checksum::ofFile(folder.filePath(u"x"_s), algorithm.value);
            QCOMPARE(sums.size, data.size());
            QCOMPARE(sums.hashes.keys(), QStringList{algorithm.value});
        }
        QCOMPARE(checksum::ofFile(folder.filePath(u"x"_s), u"sha256"_s).hashes[u"sha256"_s],
                 QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()));
        QVERIFY_THROWS_EXCEPTION(ToolError, checksum::ofFile(folder.path(), u"sha256"_s));
        QVERIFY_THROWS_EXCEPTION(ToolError, checksum::ofFile(folder.filePath(u"y"_s), u"sha256"_s));
        QVERIFY_THROWS_EXCEPTION(ToolError, checksum::ofFile(u"/dev/zero"_s, u"sha256"_s));
        QCOMPARE(tool(u"checksum").defaults(), QVariantMap({{u"algorithm"_s, u"sha256"_s}}));
    }

    void checksumOfDownload()
    {
        HttpServer server;
        const QByteArray data(5'000'000, 'x');
        const QString hash = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
        server.answer("/x", data);
        server.answer("/moved", "elsewhere", "302 Found", "Location: /x\r\n");
        const checksum::Sums sums = checksum::ofDownload(server.url(u"/x"_s));
        QCOMPARE(sums.hashes[u"sha256"_s], hash);
        QCOMPARE(sums.hashes.size(), checksum::algorithms().size());
        QCOMPARE(sums.size, data.size());
        QCOMPARE(checksum::ofDownload(server.url(u"/moved"_s)).hashes[u"sha256"_s], hash);

        // A compressed answer is the file, and must not be unpacked.
        const QByteArray packed = QByteArray::fromHex("1f8b08000000000000034b4c4a0600c241243503000000");
        server.answer("/abc.gz", packed, "200 OK", "Content-Encoding: gzip\r\n");
        QCOMPARE(checksum::ofDownload(server.url(u"/abc.gz"_s)).hashes[u"sha256"_s],
                 QString::fromLatin1(QCryptographicHash::hash(packed, QCryptographicHash::Sha256).toHex()));
    }

    void brokenDownloads()
    {
        HttpServer server;
        const auto error = [&](const QString &path) {
            try {
                checksum::ofDownload(server.url(path));
            } catch (const ToolError &failure) {
                return failure.diagnostics.first().message;
            }
            return QString();
        };
        server.answer("/gone", "a page about the error", "404 Not Found");
        QCOMPARE(error(u"/gone"_s), u"The server answered: 404 Not Found"_s);
        server.answer("/short", "abc");
        server.answers["/short"].chop(1);
        QVERIFY(!error(u"/short"_s).isEmpty());
        server.close();
        QVERIFY(!error(u"/gone"_s).isEmpty());
    }

    void nugetPackages()
    {
        const QList<nuget::Package> packages = nuget::parse(u"[\"A.B.linux-x64\", 'c_d']\nE/1.2.3 F@10.0.0-rc.1.25\n"_s);
        QCOMPARE(packages.size(), 4);
        QCOMPARE(packages[0].name, u"A.B.linux-x64"_s);
        QVERIFY(packages[1].version.isEmpty());
        QCOMPARE(packages[2].version, u"1.2.3"_s);
        QCOMPARE(packages[3].version, u"10.0.0-rc.1.25"_s);
        QVERIFY(nuget::parse(u" \n"_s).isEmpty());
        for (const QString &text : {u"a/b"_s, u"a/"_s, u"/1.0"_s, u"../x"_s, u"a?b"_s, u"https://x.org/"_s}) {
            QVERIFY_THROWS_EXCEPTION(ToolError, nuget::parse(text));
        }

        const nuget::Package package{u"Microsoft.NETCore.App.Ref"_s, u"8.0.26-RC"_s};
        const QUrl url = nuget::url(nuget::server(), package);
        const QString expected =
            u"[\n"
            u"    {\n"
            u"        \"type\": \"file\",\n"
            u"        \"url\": \"https://api.nuget.org/v3-flatcontainer/microsoft.netcore.app.ref/8.0.26-rc/microsoft.netcore.app.ref.8.0.26-rc.nupkg\",\n"
            u"        \"sha512\": \"00\",\n"
            u"        \"dest\": \"nuget-sources\",\n"
            u"        \"dest-filename\": \"Microsoft.NETCore.App.Ref.8.0.26-RC.nupkg\"\n"
            u"    }\n"
            u"]\n"_s;
        QCOMPARE(nuget::manifest({{package, url, u"00"_s}, {package, url, u"00"_s}}), expected);
    }

    void checksumLine()
    {
        QCOMPARE(checksum::line(u"00"_s, u"a b"_s), u"00  a b\n"_s);
        QCOMPARE(checksum::line(u"00"_s, u"a\\\nb"_s), u"\\00  a\\\\\\nb\n"_s);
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
