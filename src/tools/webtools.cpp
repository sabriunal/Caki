#include "tools.h"

#include "core/categories.h"
#include "core/css.h"
#include "core/javascript.h"

namespace caki {
namespace {

class Beautify : public Tool
{
public:
    Beautify()
    {
        icon = u"format-indent-more"_s;
        action = _("Beautify");
        category = categories::beautifiers();
        options = {indentOption(false)};
    }
};

class Minify : public Tool
{
public:
    Minify()
    {
        icon = u"format-indent-less"_s;
        action = _("Minify");
        category = categories::minifiers();
    }

    virtual QString minify(const QString &text) const = 0;

    Result run(const QString &text, const QVariantMap &) const override
    {
        const QString output = minify(text);
        const qsizetype before = text.toUtf8().size();
        const qsizetype after = output.toUtf8().size();
        const QString message = _("{before} → {after} bytes ({percent}% of the original)")
                                    .replace("{before}"_L1, QString::number(before))
                                    .replace("{after}"_L1, QString::number(after))
                                    .replace("{percent}"_L1, QString::number(qRound(100.0 * after / before)));
        return {output, {{Severity::Ok, message}}};
    }
};

class JsBeautify : public Beautify
{
public:
    JsBeautify()
    {
        id = u"js-beautify"_s;
        name = _("Beautify JavaScript");
        description = _("Indents JavaScript and checks that the code itself did not change.");
        inputLanguage = outputLanguage = u"javascript"_s;
        outputSuffix = u".js"_s;
    }

    Result run(const QString &text, const QVariantMap &options) const override
    {
        return {javascript::beautify(text, *indentUnit(options)), {}};
    }
};

class CssBeautify : public Beautify
{
public:
    CssBeautify()
    {
        id = u"css-beautify"_s;
        name = _("Beautify CSS");
        description = _("Indents CSS and checks that the styles themselves did not change.");
        inputLanguage = outputLanguage = u"css"_s;
        outputSuffix = u".css"_s;
    }

    Result run(const QString &text, const QVariantMap &options) const override
    {
        return {css::beautify(text, *indentUnit(options)), {}};
    }
};

class JsMinify : public Minify
{
public:
    JsMinify()
    {
        id = u"js-minify"_s;
        name = _("Minify JavaScript");
        description = _("Removes comments and whitespace. Names are not shortened; /*! comments are kept.");
        inputLanguage = outputLanguage = u"javascript"_s;
        outputSuffix = u".min.js"_s;
    }

    QString minify(const QString &text) const override
    {
        return javascript::minify(text);
    }
};

class CssMinify : public Minify
{
public:
    CssMinify()
    {
        id = u"css-minify"_s;
        name = _("Minify CSS");
        description = _("Removes comments and whitespace; /*! comments are kept.");
        inputLanguage = outputLanguage = u"css"_s;
        outputSuffix = u".min.css"_s;
    }

    QString minify(const QString &text) const override
    {
        return css::minify(text);
    }
};

} // namespace

void addWebTools(ToolList &tools)
{
    tools.push_back(std::make_unique<CssBeautify>());
    tools.push_back(std::make_unique<CssMinify>());
    tools.push_back(std::make_unique<JsBeautify>());
    tools.push_back(std::make_unique<JsMinify>());
}

} // namespace caki
