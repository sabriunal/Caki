#include "toolcontroller.h"

#include "core/textio.h"

#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QTextBlock>
#include <QTextCursor>

#include <algorithm>

namespace caki {
namespace {

constexpr int DelayMs = 250;
constexpr int MaxShown = 500;

/// Whether highlighting the text would freeze the interface
bool isHeavy(const QString &text)
{
    if (text.size() > 500'000) {
        return true;
    }
    int lines = 0;
    qsizetype start = 0;
    while (true) {
        const qsizetype end = text.indexOf(u'\n', start);
        if ((end < 0 ? text.size() : end) - start > 10'000) {
            return true;
        }
        if (end < 0) {
            return lines > 20'000;
        }
        ++lines;
        start = end + 1;
    }
}

QVariantMap describe(const Diagnostic &item)
{
    QString text = item.message;
    if (item.line > 0) {
        QString place = item.column > 0 ? _("Line {line}, column {column}") : _("Line {line}");
        place.replace("{line}"_L1, QString::number(item.line)).replace("{column}"_L1, QString::number(item.column));
        text = place + ": "_L1 + text;
    }
    return {
        {u"severity"_s, item.severity == Severity::Ok ? u"ok"_s : item.severity == Severity::Warning ? u"warning"_s : u"error"_s},
        {u"text"_s, text},
        {u"line"_s, item.line},
        {u"column"_s, qMax(item.column, 1)},
    };
}

/// The last suffix of a file name with its dot
QString lastSuffix(const QString &name)
{
    const qsizetype dot = name.lastIndexOf(u'.');
    return dot > 0 && dot < name.size() - 1 ? name.sliced(dot) : QString();
}

} // namespace

ToolController::ToolController(const Tool &tool, QThreadPool &pool, QObject *parent)
    : QObject(parent)
    , m_tool(tool)
    , m_pool(pool)
{
    for (const Option &option : m_tool.options) {
        m_values[option.key] = savedValue(option);
    }
    connect(this, &ToolController::optionsChanged, this, &ToolController::editorLanguageChanged);
    m_timer.setSingleShot(true);
    m_timer.setInterval(DelayMs);
    connect(&m_timer, &QTimer::timeout, this, &ToolController::start);
}

QString ToolController::editorLanguage() const
{
    const Tool::Languages languages = m_tool.languages(m_values);
    return m_converted ? languages.output : languages.input;
}

// Options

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
    schedule();
    // Show the effect of the option, but never touch text being typed.
    // Picking a format is a request to convert.
    const bool show = option->type == Option::Format || !m_result.output.isEmpty() || m_converted;
    if (hasOutput() && show && !QStringView(text()).trimmed().isEmpty()) {
        runNow();
    } else if (!m_tool.converts) {
        m_applied.reset(); // It was made with other options.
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

// State

void ToolController::setReady(bool ready)
{
    if (ready != m_ready) {
        m_ready = ready;
        Q_EMIT readyChanged();
    }
}

void ToolController::setCanApply(bool canApply)
{
    if (canApply != m_canApply) {
        m_canApply = canApply;
        Q_EMIT canApplyChanged();
    }
}

void ToolController::setConverted(bool converted)
{
    if (converted != m_converted) {
        m_converted = converted;
        Q_EMIT editorLanguageChanged();
    }
}

// Running: tools run in a background thread and stale results are dropped.

void ToolController::attach(QQuickTextDocument *document)
{
    m_document = document->textDocument();
    connect(m_document, &QTextDocument::contentsChange, this, &ToolController::contentsChanging);
}

void ToolController::contentsChanging()
{
    const QString current = text();
    Q_EMIT changeStarted();
    // Undo and redo switch between the formats.
    if (m_tool.converts && (current == m_original || current == m_applied)) {
        setConverted(current == m_applied);
    }
    Q_EMIT changeFinished(isHeavy(current));
}

QString ToolController::text() const
{
    // toPlainText() turns no-break spaces (U+00A0) into plain spaces.
    return m_document ? m_document->toRawText().replace(QChar::ParagraphSeparator, u'\n') : QString();
}

void ToolController::inputEdited()
{
    // Highlighting also reports late changes that leave the text as it is.
    if (!(m_ready && text() == m_applied)) {
        schedule();
    }
}

void ToolController::schedule()
{
    ++m_revision;
    // Text that was not checked yet must not be exported.
    setReady(false);
    setCanApply(m_document && !m_document->isEmpty());
    m_timer.start();
}

void ToolController::apply()
{
    if (text() == m_applied) {
        return; // Already done.
    }
    schedule();
    runNow();
}

void ToolController::runNow()
{
    m_timer.stop();
    m_apply = true;
    start();
}

void ToolController::stop()
{
    ++m_revision;
    m_timer.stop();
}

void ToolController::start()
{
    const QString current = text();
    if (!m_apply && isOutput(current)) {
        return;
    }
    m_pool.start([this, revision = m_revision.load(), current, options = m_values] {
        if (revision != m_revision) {
            return;
        }
        Result result = execute(m_tool, current, options);
        QMetaObject::invokeMethod(this, [this, revision, result = std::move(result)] {
            show(revision, result);
        });
    });
}

/// Handles text that apply() produced, as opposed to input for the tool.
bool ToolController::isOutput(const QString &text)
{
    if (text == m_applied) {
        setConverted(m_tool.converts);
        setCanApply(false);
        publish(m_appliedResult);
    } else if (m_converted && !QStringView(text).trimmed().isEmpty() && text != m_original) {
        // The user is editing the converted text; it is no input to check.
        publish({});
    } else {
        setConverted(false);
        return false;
    }
    setReady(true);
    return true;
}

void ToolController::show(int revision, Result result)
{
    if (revision != m_revision) {
        return;
    }
    if (hasOutput()) {
        const bool apply = std::exchange(m_apply, false);
        if (apply && !result.output.isEmpty()) {
            // The positions were those of the old text.
            for (Diagnostic &item : result.diagnostics) {
                item.line = item.column = 0;
            }
            m_original = text();
            m_applied = result.output;
            m_appliedResult = result;
            if (m_applied != m_original) {
                replaceText(result.output);
            }
            m_timer.stop();
            isOutput(result.output);
            return;
        }
        // Warnings tell what formatting did, and it was not done yet.
        result.diagnostics.removeIf([](const Diagnostic &item) {
            return item.severity != Severity::Error;
        });
    }
    publish(result);
    // Text that still has to be converted is not what the user wants to export.
    setReady(m_converted || (!result.output.isEmpty() && !m_tool.converts));
}

void ToolController::publish(const Result &result)
{
    m_result = result;
    m_diagnostics.clear();
    for (const Diagnostic &item : result.diagnostics.first(qMin(result.diagnostics.size(), qsizetype(MaxShown)))) {
        m_diagnostics.append(describe(item));
    }
    if (const int hidden = int(result.diagnostics.size() - m_diagnostics.size())) {
        QVariantMap more = describe({Severity::Ok, ngettext("… {count} more message", "… {count} more messages", hidden).replace("{count}"_L1, QString::number(hidden))});
        more[u"severity"_s] = QString();
        m_diagnostics.append(more);
    }
    Q_EMIT resultChanged();
}

int ToolController::positionOf(int line, int column) const
{
    if (!m_document) {
        return 0;
    }
    QTextBlock block = m_document->findBlockByNumber(line - 1);
    if (!block.isValid()) {
        block = m_document->lastBlock();
    }
    return block.position() + qMin(column - 1, block.length() - 1);
}

// Files and clipboard

void ToolController::insertText(const QString &text)
{
    QTextCursor cursor(m_document);
    cursor.select(QTextCursor::Document);
    cursor.insertText(text);
}

void ToolController::replaceText(const QString &text)
{
    const bool heavy = isHeavy(text);
    m_historyIsHeavy = m_historyIsHeavy || heavy || isHeavy(this->text());
    Q_EMIT textAboutToChange(heavy);
    insertText(text);
    Q_EMIT textReplaced();
}

void ToolController::rewrite()
{
    insertText(text());
}

void ToolController::loadText(const QString &text)
{
    replaceText(text);
    if (hasOutput()) {
        m_applied.reset();
        setConverted(false);
        apply();
    }
}

void ToolController::load(const QUrl &url)
{
    const QString path = url.toLocalFile();
    const QString shown = path.isEmpty() ? url.toString() : path;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        Q_EMIT fileError(_("Could not open the file: {error}").replace("{error}"_L1, file.errorString()) + u'\n' + shown);
        return;
    }
    const QByteArray data = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        Q_EMIT fileError(_("Could not open the file: {error}").replace("{error}"_L1, file.errorString()) + u'\n' + shown);
        return;
    }
    const std::optional<QString> text = textio::decode(data);
    if (!text) {
        Q_EMIT fileError(_("Not a text file, or its encoding is unknown:") + u'\n' + shown);
        return;
    }
    Q_EMIT fileError(QString());
    m_source = path;
    const QVariantMap changes = m_tool.optionsForFile(lastSuffix(QFileInfo(path).fileName()));
    if (!changes.isEmpty()) {
        changeOptions(changes);
    }
    loadText(*text);
}

void ToolController::paste()
{
    const QString text = QGuiApplication::clipboard()->text();
    if (!text.isEmpty()) {
        m_source.clear();
        loadText(text);
    }
}

bool ToolController::clipboardIsHeavy() const
{
    return isHeavy(QGuiApplication::clipboard()->text());
}

void ToolController::clear()
{
    m_source.clear();
    replaceText(QString());
}

void ToolController::copy() const
{
    if (m_ready) {
        QGuiApplication::clipboard()->setText(text());
    }
}

QUrl ToolController::suggestedFile() const
{
    const QFileInfo source(m_source.isEmpty() ? QDir::home().filePath(_("output")) : m_source);
    QString suffix = m_tool.suffix(m_values);
    if (!m_tool.converts && text() != m_applied) {
        suffix = lastSuffix(u'x' + suffix); // Not minified yet: no ".min.js"
    }
    const QString name = source.fileName();
    return QUrl::fromLocalFile(source.dir().filePath(name.first(name.size() - lastSuffix(name).size()) + suffix));
}

void ToolController::save(const QUrl &url)
{
    if (!m_ready) {
        return;
    }
    // Encode first, so that a failure leaves an existing file untouched.
    const std::optional<QByteArray> data = textio::encode(text());
    if (!data) {
        Q_EMIT fileError(
            _("The text cannot be written in the encoding given in the XML declaration. "
              "Change the declaration to UTF-8."));
        return;
    }
    const QString path = url.toLocalFile();
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(*data) != data->size() || !file.flush()) {
        Q_EMIT fileError(_("Could not save the file: {error}").replace("{error}"_L1, file.errorString()) + u'\n' + (path.isEmpty() ? url.toString() : path));
        return;
    }
    Q_EMIT fileError(QString());
}

} // namespace caki
