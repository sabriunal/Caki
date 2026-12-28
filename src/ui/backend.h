#pragma once

#include "toolcontroller.h"

#include <KAboutData>

#include <QFont>
#include <QThreadPool>
#include <QWindow>

namespace caki {

/// Context object of the QML engine
class Backend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList tools READ tools CONSTANT)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)
    /// Choices with `value` and `text`; an empty value is the language of the system
    Q_PROPERTY(QVariantList languages READ languages CONSTANT)
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY languageChanged)
    /// Whether another language is only used after a restart
    Q_PROPERTY(bool languageNeedsRestart READ languageNeedsRestart NOTIFY languageChanged)
    /// Groups of choices, empty if Breeze is not installed: first those for colorMode, whose
    /// previews are in modePreviews, then the dark and the light ones for colorTheme.
    Q_PROPERTY(QVariantList colorThemes READ colorThemes CONSTANT)
    /// "system", "light" or "dark". The last two bring back the theme of this kind chosen last.
    Q_PROPERTY(QString colorMode READ colorMode WRITE setColorMode NOTIFY colorThemeChanged)
    /// What to draw for each mode: two previews for the one that follows the system
    Q_PROPERTY(QVariantMap modePreviews READ modePreviews NOTIFY colorThemeChanged)
    Q_PROPERTY(QString colorTheme READ colorTheme WRITE setColorTheme NOTIFY colorThemeChanged)
    Q_PROPERTY(QString syntaxTheme READ syntaxTheme NOTIFY colorThemeChanged)
    /// Whether the buttons above the editor have text beside their icons
    Q_PROPERTY(bool showActionText READ showActionText WRITE setShowActionText NOTIFY showActionTextChanged)
    /// Whether the text has the monospace font of the system, and not codeFont
    Q_PROPERTY(bool usesSystemFont READ usesSystemFont WRITE setUsesSystemFont NOTIFY codeFontChanged)
    Q_PROPERTY(QFont codeFont READ codeFont NOTIFY codeFontChanged)
    Q_PROPERTY(KAboutData aboutData READ aboutData CONSTANT)

public:
    explicit Backend(ToolList tools);
    ~Backend() override;

    QVariantList tools() const;
    const QList<ToolController *> &controllers() const { return m_controllers; }
    int currentIndex() const { return m_index; }
    void setCurrentIndex(int index);
    QVariantList languages() const;
    QString language() const { return m_language; }
    void setLanguage(const QString &code);
    bool languageNeedsRestart() const;
    QVariantList colorThemes() const;
    QString colorMode() const;
    void setColorMode(const QString &mode);
    QVariantMap modePreviews() const;
    QString colorTheme() const { return m_theme; }
    void setColorTheme(const QString &id);
    QString syntaxTheme() const;
    bool showActionText() const { return m_showActionText; }
    void setShowActionText(bool show);
    bool usesSystemFont() const { return m_usesSystemFont; }
    void setUsesSystemFont(bool uses);
    QFont codeFont() const;
    void setCodeFont(const QFont &font);
    KAboutData aboutData() const { return KAboutData::applicationData(); }

    Q_INVOKABLE QString i18n(const QString &text) const;
    Q_INVOKABLE void restart();
    /// All settings as they were at first. The options of the tools and their lists of files stay.
    Q_INVOKABLE void resetSettings();
    /// Opens the font dialog of KDE above `window`.
    Q_INVOKABLE void chooseCodeFont(QWindow *window);
    /// Such as "Hack Bold 11"
    Q_INVOKABLE static QString fontName(const QFont &font);
    /// The keys as the user reads them; takes a text or a StandardKey.
    Q_INVOKABLE QString shortcutText(const QVariant &keys) const;
    /// The keys for the shortcut of an action; takes a StandardKey, of which Kirigami would only
    /// show the number in the tooltip.
    Q_INVOKABLE QString standardKeys(int key) const;

    /// The files of a drop. In the sandbox the paths in `urls` do not exist; there
    /// the document portal has other paths for the key in `transfer`, if there is one.
    Q_INVOKABLE QList<QUrl> droppedFiles(const QList<QUrl> &urls, const QString &transfer) const;

    /// Drops the work of all tools.
    void shutdown();

Q_SIGNALS:
    void currentIndexChanged();
    void languageChanged();
    void colorThemeChanged();
    void showActionTextChanged();
    void codeFontChanged();

private:
    void rememberTheme();

    const ToolList m_tools;
    QSettings m_settings;
    QThreadPool m_pool;
    QList<ToolController *> m_controllers;
    int m_index = 0;
    QString m_language = m_settings.value("language").toString();
    QString m_theme;
    // Chosen last, for colorMode
    QString m_lightTheme;
    QString m_darkTheme;
    bool m_showActionText;
    bool m_usesSystemFont = m_settings.value("useSystemFont", true).toBool();
    QString m_codeFont = m_settings.value("codeFont").toString(); // see QFont::toString(); empty until one is chosen
};

} // namespace caki
