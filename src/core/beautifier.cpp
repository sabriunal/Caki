#include "beautifier.h"

#include <QFile>
#include <QJSEngine>

#include <stdexcept>

using namespace Qt::StringLiterals;

namespace {

// The engine of Qt 6.11 and 6.12 puts a second backslash before a slash, so /\//.source
// is not the pattern it was made from. js-beautify copies its patterns that way
// and would never find the end of a comment.
constexpr auto SourceFix = uR"(
    if (/\//.source !== '\\/') {
        const get = Object.getOwnPropertyDescriptor(RegExp.prototype, 'source').get;
        Object.defineProperty(RegExp.prototype, 'source', {
            get() { return get.call(this).replace(/\\(?=[/])/g, ''); }
        });
    }
)";

QString run(const QString &file, const QString &function, const QString &text, const caki::BeautifyOptions &options)
{
    const auto check = [](const QJSValue &value) {
        if (value.isError()) {
            throw std::runtime_error(value.toString().toStdString());
        }
        return value;
    };

    QFile source(u":/js-beautify/"_s + file);
    if (!source.open(QIODevice::ReadOnly)) {
        throw std::runtime_error("js-beautify is missing");
    }
    // An engine belongs to its thread and is quick to create.
    QJSEngine engine;
    // Where the scripts leave their function
    engine.globalObject().setProperty(u"global"_s, engine.globalObject());
    check(engine.evaluate(QString(SourceFix)));
    check(engine.evaluate(QString::fromUtf8(source.readAll()), file));

    QJSValue settings = engine.newObject();
    settings.setProperty(u"indent_with_tabs"_s, options.indent == "\t"_L1);
    settings.setProperty(u"indent_size"_s, int(options.indent.size()));
    settings.setProperty(u"brace_style"_s, options.braceStyle);
    settings.setProperty(u"e4x"_s, true); // JSX
    settings.setProperty(u"end_with_newline"_s, true);
    return check(engine.globalObject().property(function).call({text, settings})).toString();
}

} // namespace

QString caki::beautifyJavaScript(const QString &text, const BeautifyOptions &options)
{
    return run(u"beautify.js"_s, u"js_beautify"_s, text, options);
}

QString caki::beautifyCss(const QString &text, const BeautifyOptions &options)
{
    return run(u"beautify-css.js"_s, u"css_beautify"_s, text, options);
}
