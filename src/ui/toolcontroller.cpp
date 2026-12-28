#include "toolcontroller.h"

#include <QFile>

#include <algorithm>

namespace caki {

ToolController::ToolController(const Tool &tool, QObject *parent)
    : QObject(parent)
    , m_tool(tool)
{
    for (const Option &option : m_tool.options) {
        m_values[option.key] = savedValue(option);
    }
}

QString ToolController::settingsKey(const Option &option) const
{
    return u"tools/%1/%2"_s.arg(m_tool.id, option.key);
}

QVariant ToolController::savedValue(const Option &option) const
{
    switch (option.type) {
    case Option::Bool:
        return m_settings.value(settingsKey(option), option.defaultValue).toBool();
    case Option::Choices:
    case Option::Format: {
        const QString value = m_settings.value(settingsKey(option), option.defaultValue).toString();
        return std::ranges::find(option.choices, value, &Choice::value) != option.choices.end() ? value : option.defaultValue;
    }
    case Option::File:
        break;
    }
    // Paths are not saved: those from the Flatpak portal may not persist.
    return option.defaultValue;
}

QString ToolController::view() const
{
    switch (m_tool.view) {
    case Tool::View::Text:
        break;
    case Tool::View::Checksum:
        return u"ChecksumView.qml"_s;
    case Tool::View::Nuget:
        return u"NugetView.qml"_s;
    }
    return u"TextView.qml"_s;
}

QVariantList ToolController::options() const
{
    static constexpr const char16_t *types[] = {u"bool", u"choice", u"format", u"file"};
    QVariantList described;
    for (const Option &option : m_tool.options) {
        QVariantList choices;
        for (const Choice &choice : option.choices) {
            choices.append(QVariantMap{{u"value"_s, choice.value}, {u"text"_s, choice.label}});
        }
        described.append(QVariantMap{
            {u"key"_s, option.key},
            {u"label"_s, option.label},
            {u"type"_s, QString::fromUtf16(types[option.type])},
            {u"choices"_s, choices},
            {u"filter"_s, option.fileFilter},
        });
    }
    return described;
}

void ToolController::setOption(const QString &key, const QVariant &value)
{
    const auto option = std::ranges::find(m_tool.options, key, &Option::key);
    Q_ASSERT(option != m_tool.options.end());
    const QVariant wanted = option->type == Option::Bool ? QVariant(value.toBool())
        : option->type == Option::File                   ? QVariant(value.toUrl().toLocalFile())
                                                         : QVariant(value.toString());
    if (wanted == m_values[key]) {
        return;
    }
    changeOptions({{key, wanted}});
    optionChanged(*option);
}

void ToolController::resetOptions()
{
    QVariantMap changes;
    bool format = false;
    for (const Option &option : m_tool.options) {
        if (option.type != Option::File && m_values[option.key] != option.defaultValue) {
            changes[option.key] = option.defaultValue;
            format = format || option.type == Option::Format;
        }
    }
    if (!changes.isEmpty()) {
        changeOptions(changes);
        optionsReset(format);
    }
    for (const Option &option : m_tool.options) {
        m_settings.remove(settingsKey(option));
    }
}

void ToolController::changeOptions(const QVariantMap &changes)
{
    m_values.insert(changes);
    for (const Option &option : m_tool.options) {
        if (changes.contains(option.key) && option.type != Option::File) {
            m_settings.setValue(settingsKey(option), changes[option.key]);
        }
    }
    Q_EMIT optionsChanged();
}

void ToolController::writeFile(const QUrl &url, const QByteArray &data)
{
    const QString path = url.toLocalFile();
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.flush()) {
        Q_EMIT fileError(_("Could not save the file: {error}").replace("{error}"_L1, file.errorString()) + u'\n' + (path.isEmpty() ? url.toString() : path));
        return;
    }
    Q_EMIT fileError(QString());
}

} // namespace caki
