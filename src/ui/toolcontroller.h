#pragma once

#include "core/tool.h"

#include <QQuickTextDocument>
#include <QSettings>
#include <QTextDocument>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>

#include <atomic>

namespace caki {

/// Runs one tool on the text in the editor and publishes the result.
class ToolController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString toolId READ toolId CONSTANT)
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString category READ category CONSTANT)
    Q_PROPERTY(QString description READ description CONSTANT)
    Q_PROPERTY(QString icon READ icon CONSTANT)
    Q_PROPERTY(QString action READ action CONSTANT)
    /// Whether the tool changes the text, as opposed to only checking it
    Q_PROPERTY(bool hasOutput READ hasOutput CONSTANT)
    /// Language of the text in the editor
    Q_PROPERTY(QString editorLanguage READ editorLanguage NOTIFY editorLanguageChanged)
    Q_PROPERTY(QVariantList options READ options CONSTANT)
    Q_PROPERTY(QVariantMap optionValues READ optionValues NOTIFY optionsChanged)
    Q_PROPERTY(QStringList hiddenOptions READ hiddenOptions NOTIFY optionsChanged)
    Q_PROPERTY(QVariantList diagnostics READ diagnostics NOTIFY resultChanged)
    /// Whether the text in the editor can be exported
    Q_PROPERTY(bool ready READ isReady NOTIFY readyChanged)
    Q_PROPERTY(bool canApply READ canApply NOTIFY canApplyChanged)

public:
    ToolController(const Tool &tool, QThreadPool &pool, QObject *parent);

    QString toolId() const { return m_tool.id; }
    QString name() const { return m_tool.name; }
    QString category() const { return m_tool.category; }
    QString description() const { return m_tool.description; }
    QString icon() const { return m_tool.icon; }
    QString action() const { return m_tool.action; }
    bool hasOutput() const { return m_tool.hasOutput; }
    QString editorLanguage() const;
    QVariantList options() const;
    QVariantMap optionValues() const { return m_values; }
    QStringList hiddenOptions() const { return m_tool.hiddenOptions(m_values); }
    QVariantList diagnostics() const { return m_diagnostics; }
    bool isReady() const { return m_ready; }
    bool canApply() const { return m_canApply; }

    QTextDocument *document() const { return m_document; }
    QString text() const;
    /// Replaces the text in a way that can be undone.
    void replaceText(const QString &text);
    /// Drops pending and running work.
    void stop();

    Q_INVOKABLE void setOption(const QString &key, const QVariant &value);
    Q_INVOKABLE void attach(QQuickTextDocument *document);
    Q_INVOKABLE void inputEdited();
    /// Replaces the text with the output of the tool.
    Q_INVOKABLE void apply();
    /// Replaces the text with itself, for its colors to change.
    Q_INVOKABLE void rewrite();
    Q_INVOKABLE int positionOf(int line, int column) const;
    Q_INVOKABLE void load(const QUrl &url);
    Q_INVOKABLE void paste();
    Q_INVOKABLE bool clipboardIsHeavy() const;
    /// Whether undo or redo may bring back text that is too heavy to highlight
    Q_INVOKABLE bool historyIsHeavy() const { return m_historyIsHeavy; }
    Q_INVOKABLE void clear();
    Q_INVOKABLE void copy() const;
    Q_INVOKABLE QUrl suggestedFile() const;
    Q_INVOKABLE void save(const QUrl &url);

Q_SIGNALS:
    void editorLanguageChanged();
    void optionsChanged();
    void resultChanged();
    void readyChanged();
    void canApplyChanged();
    void fileError(const QString &message);
    void textAboutToChange(bool isHeavy);
    void textReplaced();
    // Emitted while the document reports a change, see CodeEditor.qml.
    void changeStarted();
    void changeFinished(bool isHeavy);

private:
    QString settingsKey(const Option &option) const;
    QVariant savedValue(const Option &option) const;
    void changeOptions(const QVariantMap &changes);
    void setReady(bool ready);
    void setCanApply(bool canApply);
    void setConverted(bool converted);
    void contentsChanging();
    void insertText(const QString &text);
    void loadText(const QString &text);
    void schedule();
    void runNow();
    void start();
    bool isOutput(const QString &text);
    void show(int revision, Result result);
    void publish(const Result &result);

    const Tool &m_tool;
    QThreadPool &m_pool;
    QSettings m_settings;
    QPointer<QTextDocument> m_document;
    QString m_source; // path of the file that was opened
    QVariantMap m_values;
    QTimer m_timer;
    // Raised by each change. Results of older revisions are dropped.
    std::atomic<int> m_revision = 0;
    bool m_ready = false;
    bool m_canApply = false;
    bool m_apply = false; // put the next result into the editor
    bool m_historyIsHeavy = false;
    // The last apply(): the text before and after it, and what was said about it
    std::optional<QString> m_original;
    std::optional<QString> m_applied;
    Result m_appliedResult;
    // The editor holds the output format of a converting tool.
    bool m_converted = false;
    Result m_result;
    QVariantList m_diagnostics;
};

} // namespace caki
