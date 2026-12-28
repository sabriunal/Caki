#pragma once

#include "toolcontroller.h"

#include <QQuickTextDocument>
#include <QTextDocument>
#include <QThreadPool>
#include <QTimer>

#include <atomic>

namespace caki {

/// Runs one tool on the text in the editor and publishes the result.
class TextController : public ToolController
{
    Q_OBJECT
    Q_PROPERTY(QString action READ action CONSTANT)
    /// Whether the tool changes the text, as opposed to only checking it
    Q_PROPERTY(bool hasOutput READ hasOutput CONSTANT)
    /// Language of the text in the editor
    Q_PROPERTY(QString editorLanguage READ editorLanguage NOTIFY editorLanguageChanged)
    Q_PROPERTY(QVariantList diagnostics READ diagnostics NOTIFY resultChanged)
    /// Whether the text in the editor can be exported
    Q_PROPERTY(bool ready READ isReady NOTIFY readyChanged)
    Q_PROPERTY(bool canApply READ canApply NOTIFY canApplyChanged)

public:
    TextController(const Tool &tool, QThreadPool &pool, QObject *parent);

    QString action() const { return m_tool.action; }
    bool hasOutput() const { return m_tool.hasOutput; }
    QString editorLanguage() const;
    QVariantList diagnostics() const { return m_diagnostics; }
    bool isReady() const { return m_ready; }
    bool canApply() const { return m_canApply; }

    QTextDocument *document() const { return m_document; }
    QString text() const;
    /// Replaces the text in a way that can be undone.
    void replaceText(const QString &text);
    void stop() override;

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
    void resultChanged();
    void readyChanged();
    void canApplyChanged();
    void textAboutToChange(bool isHeavy);
    void textReplaced();
    // Emitted while the document reports a change, see CodeEditor.qml.
    void changeStarted();
    void changeFinished(bool isHeavy);

private:
    void optionChanged(const Option &option) override;
    void optionsReset(bool format) override;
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

    QThreadPool &m_pool;
    QPointer<QTextDocument> m_document;
    QString m_source; // path of the file that was opened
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
