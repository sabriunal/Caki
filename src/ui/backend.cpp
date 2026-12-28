#include "backend.h"

#include "checksumcontroller.h"
#include "language.h"
#include "nugetcontroller.h"
#include "textcontroller.h"
#include "theme.h"

#include <KFontChooserDialog>
#include <KUrlMimeData>

#include <QApplication>
#include <QFontDatabase>
#include <QFontInfo>
#include <QKeySequence>
#include <QMimeData>

#include <algorithm>

namespace caki {

Backend::Backend(ToolList tools)
    : m_tools(std::move(tools))
    , m_theme(m_settings.value("theme"_L1).toString())
    , m_showActionText(m_settings.value("showActionText"_L1, true).toBool())
{
    m_pool.setMaxThreadCount(1);
    const bool startsWithLast = std::ranges::none_of(m_tools, [this](const auto &tool) {
        return tool->id == m_startTool;
    });
    const QString first = startsWithLast ? m_settings.value("tool"_L1).toString() : m_startTool;
    for (const auto &tool : m_tools) {
        if (tool->id == first) {
            m_index = int(m_controllers.size());
        }
        switch (tool->view) {
        case Tool::View::Text:
            m_controllers.append(new TextController(*tool, m_pool, this));
            break;
        case Tool::View::Checksum:
            m_controllers.append(new ChecksumController(*tool, this));
            break;
        case Tool::View::Nuget:
            m_controllers.append(new NugetController(*tool, this));
            break;
        }
    }
    const auto lastTheme = [this](const QString &mode) {
        const QString id = m_settings.value(mode + "Theme"_L1).toString();
        return theme::exists(id) && theme::isDark(id) == (mode == "dark"_L1) ? id : mode;
    };
    m_lightTheme = lastTheme(u"light"_s);
    m_darkTheme = lastTheme(u"dark"_s);
    if (theme::exists(m_theme)) {
        rememberTheme(); // It may be from a version that did not do so.
        theme::apply(qApp, m_theme);
    } else {
        m_theme = u"system"_s;
    }
}

Backend::~Backend()
{
    // The tools have to outlive the work.
    shutdown();
    m_pool.waitForDone();
}

QVariantList Backend::tools() const
{
    QVariantList list;
    for (ToolController *controller : m_controllers) {
        list.append(QVariant::fromValue(controller));
    }
    return list;
}

void Backend::setCurrentIndex(int index)
{
    if (index != m_index) {
        m_index = index;
        m_settings.setValue("tool"_L1, m_controllers[index]->toolId());
        Q_EMIT currentIndexChanged();
    }
}

QVariantList Backend::languages() const
{
    return language::choices();
}

void Backend::setLanguage(const QString &code)
{
    if (code != m_language) {
        m_language = code;
        m_settings.setValue("language"_L1, code);
        Q_EMIT languageChanged();
    }
}

bool Backend::languageNeedsRestart() const
{
    return m_language != language::current();
}

void Backend::restart()
{
    m_settings.sync();
    language::restart();
}

QVariantList Backend::colorThemes() const
{
    if (!theme::isAvailable()) {
        return {};
    }
    const auto choice = [](const QString &id, const QString &name) {
        return QVariantMap{{u"value"_s, id}, {u"text"_s, name}, {u"previews"_s, QVariantList{theme::preview(id)}}};
    };
    const auto mode = [](const QString &value, const QString &text) {
        return QVariantMap{{u"value"_s, value}, {u"text"_s, text}};
    };
    const auto group = [](const QString &title, const QVariantList &themes) {
        return QVariantMap{{u"title"_s, title}, {u"themes"_s, themes}};
    };

    QVariantList dark{choice(u"dark"_s, u"Breeze Dark"_s)};
    QVariantList light{choice(u"light"_s, u"Breeze Light"_s)};
    for (const theme::Theme &theme : theme::themes()) {
        const QString name = theme.name.first(1).toUpper() + theme.name.sliced(1);
        (theme::isDark(theme.id) ? dark : light).append(choice(theme.id, name));
    }
    return {
        group({}, // only in the menu
              {
                  mode(u"system"_s, _("Follow System")),
                  mode(u"light"_s, _("Light")),
                  mode(u"dark"_s, _("Dark")),
              }),
        group(_("Dark Themes"), dark),
        group(_("Light Themes"), light),
    };
}

QString Backend::colorMode() const
{
    return !theme::exists(m_theme) ? u"system"_s : theme::isDark(m_theme) ? u"dark"_s : u"light"_s;
}

void Backend::setColorMode(const QString &mode)
{
    setColorTheme(mode == "light"_L1 ? m_lightTheme : mode == "dark"_L1 ? m_darkTheme : u"system"_s);
}

QVariantMap Backend::modePreviews() const
{
    // The colors of the desktop are not known here.
    return {
        {u"system"_s, QVariantList{theme::preview(u"light"_s), theme::preview(u"dark"_s)}},
        {u"light"_s, QVariantList{theme::preview(m_lightTheme)}},
        {u"dark"_s, QVariantList{theme::preview(m_darkTheme)}},
    };
}

void Backend::rememberTheme()
{
    if (theme::exists(m_theme)) {
        const bool dark = theme::isDark(m_theme);
        (dark ? m_darkTheme : m_lightTheme) = m_theme;
        m_settings.setValue(dark ? "darkTheme"_L1 : "lightTheme"_L1, m_theme);
    }
}

void Backend::setColorTheme(const QString &id)
{
    if (id != m_theme) {
        m_theme = id;
        m_settings.setValue("theme"_L1, id);
        rememberTheme();
        theme::apply(qApp, id);
        Q_EMIT colorThemeChanged();
    }
}

QString Backend::syntaxTheme() const
{
    return theme::syntaxTheme(m_theme);
}

void Backend::setShowActionText(bool show)
{
    if (show != m_showActionText) {
        m_showActionText = show;
        m_settings.setValue("showActionText"_L1, show);
        Q_EMIT showActionTextChanged();
    }
}

void Backend::setUsesSystemFont(bool uses)
{
    if (uses != m_usesSystemFont) {
        m_usesSystemFont = uses;
        m_settings.setValue("useSystemFont"_L1, uses);
        Q_EMIT codeFontChanged();
    }
}

QFont Backend::codeFont() const
{
    QFont font;
    if (m_codeFont.isEmpty() || !font.fromString(m_codeFont)) {
        return QFontDatabase::systemFont(QFontDatabase::FixedFont);
    }
    return font;
}

void Backend::setCodeFont(const QFont &font)
{
    QFont readable = font;
    readable.setPointSizeF(std::clamp(font.pointSizeF(), 6.0, 48.0));
    if (readable.toString() != m_codeFont) {
        m_codeFont = readable.toString();
        m_settings.setValue("codeFont"_L1, m_codeFont);
        Q_EMIT codeFontChanged();
    }
}

void Backend::chooseCodeFont(QWindow *window)
{
    auto *dialog = new KFontChooserDialog(KFontChooser::FixedFontsOnly);
    dialog->setObjectName("fontDialog"_L1);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(_("Choose a Font"));
    dialog->setFont(codeFont(), true);
    connect(dialog, &QDialog::accepted, this, [this, dialog] {
        setCodeFont(dialog->font());
    });
    connect(this, &QObject::destroyed, dialog, &QObject::deleteLater);
    dialog->winId(); // makes windowHandle()
    dialog->windowHandle()->setTransientParent(window);
    dialog->open();
}

QString Backend::fontName(const QFont &font)
{
    const QString style = QFontInfo(font).styleName();
    const bool isUsual = style.isEmpty() || (font.weight() == QFont::Normal && !font.italic());
    return font.family() + (isUsual ? QString() : u' ' + style) + u' ' + QString::number(font.pointSizeF());
}

QVariantList Backend::codeSchemes(bool dark) const
{
    QVariantList list{QVariantMap{{u"value"_s, QString()}, {u"text"_s, _("As the color theme")}}};
    const QString breeze = dark ? u"Breeze Dark"_s : u"Breeze Light"_s;
    list.append(QVariantMap{{u"value"_s, breeze}, {u"text"_s, breeze}});
    for (const theme::Theme &theme : theme::themes()) {
        if (theme::isDark(theme.id) == dark) {
            list.append(QVariantMap{{u"value"_s, theme.name}, {u"text"_s, theme.name.first(1).toUpper() + theme.name.sliced(1)}});
        }
    }
    return list;
}

void Backend::resetSettings(bool withTools)
{
    setLanguage({});
    setColorTheme(u"system"_s);
    m_lightTheme = u"light"_s;
    m_darkTheme = u"dark"_s;
    Q_EMIT colorThemeChanged(); // The last light and dark ones may have changed alone.
    setShowActionText(true);
    setUsesSystemFont(true);
    m_codeFont.clear();
    Q_EMIT codeFontChanged();
    setWrapsLines(false);
    setTabWidth(4);
    setShowsLineNumbers(true);
    setHighlightsCode(true);
    setLightCodeScheme({});
    setDarkCodeScheme({});
    setStartTool({});
    if (withTools) {
        for (ToolController *controller : std::as_const(m_controllers)) {
            controller->resetOptions();
        }
    }
    // What was not chosen may be different in a later version.
    for (const char *key : {"language", "theme", "lightTheme", "darkTheme", "showActionText", "useSystemFont", "codeFont",
                            "wrapLines", "tabWidth", "showLineNumbers", "highlightCode", "lightCodeScheme", "darkCodeScheme", "startTool"}) {
        m_settings.remove(QLatin1StringView(key));
    }
}

QString Backend::i18n(const QString &text) const
{
    return _(text.toUtf8().constData());
}

QString Backend::standardKeys(int key) const
{
    return QKeySequence(QKeySequence::StandardKey(key)).toString(QKeySequence::PortableText);
}

QString Backend::shortcutText(const QVariant &keys) const
{
    const bool isStandard = keys.typeId() != QMetaType::QString;
    return (isStandard ? QKeySequence(QKeySequence::StandardKey(keys.toInt())) : QKeySequence(keys.toString())).toString(QKeySequence::NativeText);
}

QList<QUrl> Backend::droppedFiles(const QList<QUrl> &urls, const QString &transfer) const
{
    QString key = transfer;
    key.remove(QChar::Null); // GTK sends the end of the string, too.
    if (key.isEmpty()) {
        return urls;
    }
    QMimeData data;
    data.setUrls(urls);
    data.setData(u"application/vnd.portal.filetransfer"_s, key.toUtf8());
    const QList<QUrl> files = KUrlMimeData::urlsFromMimeData(&data, KUrlMimeData::PreferLocalUrls);
    return files.isEmpty() ? urls : files;
}

void Backend::shutdown()
{
    for (ToolController *controller : std::as_const(m_controllers)) {
        controller->stop();
    }
    m_pool.clear();
}

} // namespace caki
