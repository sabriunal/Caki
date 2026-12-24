#include "backend.h"

#include "checksumcontroller.h"
#include "nugetcontroller.h"
#include "textcontroller.h"
#include "theme.h"

#include <KUrlMimeData>

#include <QApplication>
#include <QMimeData>

namespace caki {

Backend::Backend(ToolList tools)
    : m_tools(std::move(tools))
    , m_theme(m_settings.value("theme"_L1).toString())
    , m_showActionText(m_settings.value("showActionText"_L1, true).toBool())
{
    m_pool.setMaxThreadCount(1);
    const QString last = m_settings.value("tool"_L1).toString();
    for (const auto &tool : m_tools) {
        if (tool->id == last) {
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
    if (theme::exists(m_theme)) {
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

QVariantList Backend::colorThemes() const
{
    if (!theme::isAvailable()) {
        return {};
    }
    const auto choice = [](const QString &value, const QString &text, const QStringList &previews) {
        QVariantList colors;
        for (const QString &id : previews) {
            colors.append(theme::preview(id));
        }
        return QVariantMap{{u"value"_s, value}, {u"text"_s, text}, {u"previews"_s, colors}};
    };
    const auto group = [](const QString &title, const QVariantList &themes) {
        return QVariantMap{{u"title"_s, title}, {u"themes"_s, themes}};
    };

    QVariantList dark;
    QVariantList light;
    for (const theme::Theme &theme : theme::themes()) {
        const QString name = theme.name.first(1).toUpper() + theme.name.sliced(1);
        const bool isDark = theme::preview(theme.id)[u"dark"_s].toBool();
        (isDark ? dark : light).append(choice(theme.id, name, {theme.id}));
    }
    return {
        group(_("Color Theme"),
              {
                  choice(u"system"_s, _("Follow System"), {u"light"_s, u"dark"_s}),
                  choice(u"light"_s, _("Light"), {u"light"_s}),
                  choice(u"dark"_s, _("Dark"), {u"dark"_s}),
              }),
        group(_("Dark Themes"), dark),
        group(_("Light Themes"), light),
    };
}

void Backend::setColorTheme(const QString &id)
{
    if (id != m_theme) {
        m_theme = id;
        m_settings.setValue("theme"_L1, id);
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

QString Backend::i18n(const QString &text) const
{
    return _(text.toUtf8().constData());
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
