#pragma once

#include "toolcontroller.h"

#include <KAboutData>

#include <QThreadPool>

namespace caki {

/// Context object of the QML engine
class Backend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList tools READ tools CONSTANT)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    /// Groups of choices for colorTheme; empty if Breeze is not installed.
    /// Each choice has the previews to draw: two for the one that follows the system.
    Q_PROPERTY(QVariantList colorThemes READ colorThemes CONSTANT)
    Q_PROPERTY(QString colorTheme READ colorTheme WRITE setColorTheme NOTIFY colorThemeChanged)
    Q_PROPERTY(QString syntaxTheme READ syntaxTheme NOTIFY colorThemeChanged)
    /// Whether the buttons above the editor have text beside their icons
    Q_PROPERTY(bool showActionText READ showActionText WRITE setShowActionText NOTIFY showActionTextChanged)
    Q_PROPERTY(KAboutData aboutData READ aboutData CONSTANT)

public:
    explicit Backend(ToolList tools);
    ~Backend() override;

    QVariantList tools() const;
    const QList<ToolController *> &controllers() const { return m_controllers; }
    int currentIndex() const { return m_index; }
    void setCurrentIndex(int index);
    QVariantList colorThemes() const;
    QString colorTheme() const { return m_theme; }
    void setColorTheme(const QString &id);
    QString syntaxTheme() const;
    bool showActionText() const { return m_showActionText; }
    void setShowActionText(bool show);
    KAboutData aboutData() const { return KAboutData::applicationData(); }

    Q_INVOKABLE QString i18n(const QString &text) const;

    /// The files of a drop. In the sandbox the paths in `urls` do not exist; there
    /// the document portal has other paths for the key in `transfer`, if there is one.
    Q_INVOKABLE QList<QUrl> droppedFiles(const QList<QUrl> &urls, const QString &transfer) const;

    /// Drops the work of all tools.
    void shutdown();

Q_SIGNALS:
    void currentIndexChanged();
    void colorThemeChanged();
    void showActionTextChanged();

private:
    const ToolList m_tools;
    QSettings m_settings;
    QThreadPool m_pool;
    QList<ToolController *> m_controllers;
    int m_index = 0;
    QString m_theme;
    bool m_showActionText;
};

} // namespace caki
