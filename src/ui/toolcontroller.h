#pragma once

#include "core/tool.h"

#include <QSettings>
#include <QUrl>

namespace caki {

/// A tool in the sidebar and its options. What its page does is in the derived classes.
class ToolController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString toolId READ toolId CONSTANT)
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString category READ category CONSTANT)
    Q_PROPERTY(QString description READ description CONSTANT)
    Q_PROPERTY(QString icon READ icon CONSTANT)
    /// The QML file of the page
    Q_PROPERTY(QString view READ view CONSTANT)
    Q_PROPERTY(QVariantList options READ options CONSTANT)
    Q_PROPERTY(QVariantMap optionValues READ optionValues NOTIFY optionsChanged)
    Q_PROPERTY(QStringList hiddenOptions READ hiddenOptions NOTIFY optionsChanged)

public:
    ToolController(const Tool &tool, QObject *parent);

    QString toolId() const { return m_tool.id; }
    QString name() const { return m_tool.name; }
    QString category() const { return m_tool.category; }
    QString description() const { return m_tool.description; }
    QString icon() const { return m_tool.icon; }
    QString view() const;
    QVariantList options() const;
    QVariantMap optionValues() const { return m_values; }
    QStringList hiddenOptions() const { return m_tool.hiddenOptions(m_values); }

    /// Drops pending and running work.
    virtual void stop() = 0;

    Q_INVOKABLE void setOption(const QString &key, const QVariant &value);
    /// All options as they were at first, but not the files.
    void resetOptions();

Q_SIGNALS:
    void optionsChanged();
    void fileError(const QString &message);

protected:
    void changeOptions(const QVariantMap &changes);
    /// Tells about a failure with fileError().
    void writeFile(const QUrl &url, const QByteArray &data);
    /// Called after the user has changed an option.
    virtual void optionChanged(const Option &option) = 0;
    /// Called after resetOptions() has changed something; `format` tells whether that was one too.
    virtual void optionsReset(bool format) = 0;

    const Tool &m_tool;
    QVariantMap m_values;

private:
    QString settingsKey(const Option &option) const;
    QVariant savedValue(const Option &option) const;

    QSettings m_settings;
};

} // namespace caki
