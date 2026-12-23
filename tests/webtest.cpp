// Tests of the tools for JavaScript and CSS

#include "core/css.h"
#include "core/javascript.h"
#include "tools/tools.h"

#include <QTest>

using namespace caki;

namespace {
const QStringList Tools{u"js-beautify"_s, u"js-minify"_s, u"css-beautify"_s, u"css-minify"_s};

Result run(const QString &id, const QString &text)
{
    static const ToolList tools = createTools();
    return execute(**std::ranges::find(tools, id, &Tool::id), text);
}
} // namespace

class WebTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void jsMinify_data()
    {
        QTest::addColumn<QString>("source");
        QTest::addColumn<QString>("expected");
        const std::pair<const char *, const char *> cases[] = {
            {"let a = `x  ${ b ? `in  // y ${c}` : '' }  z`; // c", "let a=`x  ${ b ? `in  // y ${c}` : '' }  z`;"},
            {"let r = /[/]\\/ \"/g . test( s );", "let r=/[/]\\/ \"/g.test(s);"},
            {"if (a) /re  x/.test(b)", "if(a)/re  x/.test(b)"},
            {"x = /a/ in b", "x=/a/ in b"},
            {"a = b / c / d; x = a++ + ++b; y = a - -b; z = a + -b", "a=b/c/d;x=a++ + ++b;y=a- -b;z=a+-b"},
            {"x = a / /b/.c", "x=a/ /b/.c"},
            {"x = a < !--b", "x=a< !--b"},
            {"x = 1 .toString()", "x=1 .toString()"},
            {"x = c ? .5 : d?.e ?? f", "x=c?.5:d?.e??f"},
            {"let a = 1\nlet b = 2\nfoo\n(1)", "let a=1\nlet b=2\nfoo\n(1)"},
            {"return /* x */\n5", "return\n5"},
            {"a = 1 /* m\n */ b = 2", "a=1\nb=2"},
            {"x = a\n++b", "x=a\n++b"},
            {"x = a\n  || b\n  ? c\n  : -d", "x=a||b?c:-d"},
            {"yield\n-a", "yield\n-a"},
            {"if (a)\n{ b() }\nelse\n{ c() }", "if(a){b()}\nelse{c()}"},
            {"f(a)\n{ b }", "f(a)\n{b}"},
            {"a.if(b)\n{ c }", "a.if(b)\n{c}"},
            {"f(\n  a,\n  b\n)", "f(a,b)"},
            {"/*! lic */ a = 1 /* x */", "/*! lic */a=1"},
            {"class A { static #p = 1; get x() { return this.#p } }", "class A{static #p=1;get x(){return this.#p}}"},
            {"#!/usr/bin/env node\nfoo ( )", "#!/usr/bin/env node\nfoo()"},
            {"this.#includes = 1", "this.#includes=1"},
            {"a = b /* beautify ignore:start */ + c /* beautify ignore:end */", "a=b+c"},
        };
        for (const auto &[source, expected] : cases) {
            QTest::newRow(source) << QString::fromUtf8(source) << QString::fromUtf8(expected);
        }
    }

    void jsMinify()
    {
        QFETCH(QString, source);
        const QString result = javascript::minify(source);
        QTEST(result.chopped(1), "expected");
        QCOMPARE(javascript::minify(result), result);
    }

    void cssMinify_data()
    {
        QTest::addColumn<QString>("source");
        QTest::addColumn<QString>("expected");
        const std::pair<const char *, const char *> cases[] = {
            {"a:hover , b > c { color : red ; width: calc( 1px + 2px ) ; }", "a:hover,b>c{color:red;width:calc(1px + 2px)}"},
            {"a{b:url( 'x  y' );c:\"a  /* b */\";d:url( data:x;a,//b )}", "a{b:url('x  y');c:\"a  /* b */\";d:url(data:x;a,//b)}"},
            {".a :not(.b) .c{}", ".a :not(.b) .c{}"},
            {".a/* x */.b p/**/ q{c:d/**/e}", ".a.b p q{c:d/**/e}"},
            {"@media (min-width: 1px) and (width > 2px) { a { b: c !important } }", "@media (min-width:1px) and (width > 2px){a{b:c!important}}"},
            {".\\31 0 , .a\\:b { c: d }", ".\\31 0,.a\\:b{c:d}"},
            {".\\31  .b{}", ".\\31  .b{}"},
            {":root { --x: ; --y: a  b; }", ":root{--x:;--y:a b}"},
            {":root { --x: ; }", ":root{--x:;}"},
            {"/*! k */ a { } /* z */", "/*! k */a{}"},
            {"a[ b = 'c' ] ~ d + e {}", "a[b='c']~d+e{}"},
            {"a { --x: 1px + 2px; --y: b > c; & :hover { d : e } }", "a{--x:1px + 2px;--y:b > c;& :hover{d:e}}"},
        };
        for (const auto &[source, expected] : cases) {
            QTest::newRow(source) << QString::fromUtf8(source) << QString::fromUtf8(expected);
        }
    }

    void cssMinify()
    {
        QFETCH(QString, source);
        const QString result = css::minify(source);
        QTEST(result.chopped(1), "expected");
        QCOMPARE(css::minify(result), result);
    }

    void beautify()
    {
        const QString code = u"function f(a){if(a){return `x  ${a}`}\nreturn\n1}/* z */"_s;
        QCOMPARE(javascript::beautify(code, u"  "_s), u"function f(a) {\n  if (a) {\n    return `x  ${a}`\n  }\n  return\n  1\n} /* z */\n"_s);
        QCOMPARE(css::beautify(u"/* z */a,b>c{color:red;d:url('x y')}"_s, u"\t"_s), u"/* z */\na,\nb>c {\n\tcolor: red;\n\td: url('x y')\n}\n"_s);
    }

    void errorsHavePositions()
    {
        const QStringList texts{u"a {\n b("_s, u"a\n}"_s, u"a {\n (]\n}"_s, u"a\n'b"_s, u"a\n/* b"_s};
        for (const QString &tool : Tools) {
            for (const QString &text : texts) {
                const Result result = run(tool, text);
                QVERIFY2(result.failed(), qPrintable(tool + text));
                QCOMPARE(result.diagnostics.first().line, 2);
            }
        }
    }

    void changedCodeIsRefused()
    {
        const Beautifier broken = [](const QString &, const BeautifyOptions &) {
            return u"b{}"_s;
        };
        QVERIFY_THROWS_EXCEPTION(ToolError, javascript::beautify(u"a{}"_s, u" "_s, broken));
        QVERIFY_THROWS_EXCEPTION(ToolError, css::beautify(u"a{}"_s, u" "_s, broken));
    }

    void largeText()
    {
        // Must not take quadratic time, nor run out of stack in a long string.
        const QString url = u"a{b:url(data:x;"_s + QString(2'000'000, u'a') + u")}\n"_s;
        QCOMPARE(css::minify(url), url);
        const QString code = u"var a = 'x' + 1; // y\n"_s.repeated(40'000);
        QCOMPARE(javascript::minify(code).size(), 40'000 * u"var a='x'+1;"_s.size() + 1);
    }
};

QTEST_GUILESS_MAIN(WebTest)
#include "webtest.moc"
