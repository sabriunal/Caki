#include "backend.h"

#include "checksumcontroller.h"
#include "language.h"
#include "nugetcontroller.h"
#include "textcontroller.h"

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
    connect(&m_colorThemes, &civit::Themes::changed, this, [this] {
        m_colorThemes.save(m_settings);
    });
    m_colorThemes.load(m_settings);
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
    for (const QString &id : civit::Themes::ids()) {
        if (civit::Themes::isDark(id) == dark) {
            const QString name = civit::Themes::name(id);
            list.append(QVariantMap{{u"value"_s, name}, {u"text"_s, name.first(1).toUpper() + name.sliced(1)}});
        }
    }
    return list;
}

void Backend::resetSettings(bool withTools)
{
    setLanguage({});
    m_colorThemes.setChoice({});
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
    for (const char *key : {"language", "showActionText", "useSystemFont", "codeFont",
                            "wrapLines", "tabWidth", "showLineNumbers", "highlightCode", "lightCodeScheme", "darkCodeScheme", "startTool"}) {
        m_settings.remove(QLatin1StringView(key));
    }
    for (const QString &key : civit::Themes::settingsKeys()) {
        m_settings.remove(key);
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
