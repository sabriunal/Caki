#pragma once

#include "toolcontroller.h"

#include <KAboutData>

#include <QFont>
#include <QThreadPool>
#include <QWindow>

#include <algorithm>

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
    // The editor
    Q_PROPERTY(bool wrapsLines READ wrapsLines WRITE setWrapsLines NOTIFY editorOptionsChanged)
    Q_PROPERTY(int tabWidth READ tabWidth WRITE setTabWidth NOTIFY editorOptionsChanged)
    Q_PROPERTY(bool showsLineNumbers READ showsLineNumbers WRITE setShowsLineNumbers NOTIFY editorOptionsChanged)
    Q_PROPERTY(bool highlightsCode READ highlightsCode WRITE setHighlightsCode NOTIFY editorOptionsChanged)
    /// Themes of KSyntaxHighlighting for light and dark interfaces; empty for that of the interface
    Q_PROPERTY(QString lightCodeScheme READ lightCodeScheme WRITE setLightCodeScheme NOTIFY editorOptionsChanged)
    Q_PROPERTY(QString darkCodeScheme READ darkCodeScheme WRITE setDarkCodeScheme NOTIFY editorOptionsChanged)
    /// The id of the tool that is shown first; empty for the one used last
    Q_PROPERTY(QString startTool READ startTool WRITE setStartTool NOTIFY startToolChanged)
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
    bool wrapsLines() const { return m_wrapsLines; }
    void setWrapsLines(bool value) { set(m_wrapsLines, value, "wrapLines", &Backend::editorOptionsChanged); }
    int tabWidth() const { return m_tabWidth; }
    void setTabWidth(int value) { set(m_tabWidth, value, "tabWidth", &Backend::editorOptionsChanged); }
    bool showsLineNumbers() const { return m_showsLineNumbers; }
    void setShowsLineNumbers(bool value) { set(m_showsLineNumbers, value, "showLineNumbers", &Backend::editorOptionsChanged); }
    bool highlightsCode() const { return m_highlightsCode; }
    void setHighlightsCode(bool value) { set(m_highlightsCode, value, "highlightCode", &Backend::editorOptionsChanged); }
    QString lightCodeScheme() const { return m_lightCodeScheme; }
    void setLightCodeScheme(const QString &value) { set(m_lightCodeScheme, value, "lightCodeScheme", &Backend::editorOptionsChanged); }
    QString darkCodeScheme() const { return m_darkCodeScheme; }
    void setDarkCodeScheme(const QString &value) { set(m_darkCodeScheme, value, "darkCodeScheme", &Backend::editorOptionsChanged); }
    QString startTool() const { return m_startTool; }
    void setStartTool(const QString &id) { set(m_startTool, id, "startTool", &Backend::startToolChanged); }
    KAboutData aboutData() const { return KAboutData::applicationData(); }

    Q_INVOKABLE QString i18n(const QString &text) const;
    Q_INVOKABLE void restart();
    /// What can be chosen for lightCodeScheme or darkCodeScheme, with `value` and `text`
    Q_INVOKABLE QVariantList codeSchemes(bool dark) const;
    /// All settings as they were at first, and the options of the tools if wanted. Their lists of
    /// files stay.
    Q_INVOKABLE void resetSettings(bool withTools);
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
    void editorOptionsChanged();
    void startToolChanged();

private:
    template<typename T>
    void set(T &member, const T &value, const char *key, void (Backend::*changed)())
    {
        if (value != member) {
            member = value;
            m_settings.setValue(key, value);
            Q_EMIT(this->*changed)();
        }
    }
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
    bool m_wrapsLines = m_settings.value("wrapLines", false).toBool();
    int m_tabWidth = std::clamp(m_settings.value("tabWidth", 4).toInt(), 1, 16);
    bool m_showsLineNumbers = m_settings.value("showLineNumbers", true).toBool();
    bool m_highlightsCode = m_settings.value("highlightCode", true).toBool();
    QString m_lightCodeScheme = m_settings.value("lightCodeScheme").toString();
    QString m_darkCodeScheme = m_settings.value("darkCodeScheme").toString();
    QString m_startTool = m_settings.value("startTool").toString();
    bool m_usesSystemFont = m_settings.value("useSystemFont", true).toBool();
    QString m_codeFont = m_settings.value("codeFont").toString(); // see QFont::toString(); empty until one is chosen
};

} // namespace caki
