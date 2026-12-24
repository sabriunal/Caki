// The contract tools follow: Tool, Option, Diagnostic, Result.
#pragma once

#include "i18n.h"

#include <QList>
#include <QSet>
#include <QVariantMap>

#include <exception>
#include <memory>
#include <optional>
#include <vector>

namespace caki {

using namespace Qt::StringLiterals;

enum class Severity { Ok, Warning, Error };

/// A single message shown to the user. Line and column are 1-based, 0 if unknown.
struct Diagnostic {
    Severity severity;
    QString message;
    int line = 0;
    int column = 0;

    bool operator==(const Diagnostic &) const = default;
};

struct Result {
    QString output;
    QList<Diagnostic> diagnostics;

    bool failed() const;
};

/// Thrown when a tool cannot finish; carries one or more diagnostics.
class ToolError : public std::exception
{
public:
    explicit ToolError(QList<Diagnostic> diagnostics);
    explicit ToolError(const QString &message, int line = 0, int column = 0);
    /// An error at an offset into the text.
    ToolError(const QString &message, QStringView text, qsizetype offset);

    const char *what() const noexcept override;

    QList<Diagnostic> diagnostics;
};

struct Position {
    int line;
    int column;
};
Position positionAt(QStringView text, qsizetype offset);

/// Throws a ToolError if the text has half of a surrogate pair.
void requireValidUnicode(const QString &text);

struct Choice {
    QString value;
    QString label;
};

/// A setting that automatically becomes a control in the interface.
struct Option {
    enum Type {
        Bool,
        Choices, // a drop-down list
        Format, // joined buttons, for the main setting of a tool
        File,
    };

    Type type;
    QString key;
    QString label;
    QVariant defaultValue;
    QList<Choice> choices = {};
    QString fileFilter = {};

    static Option boolean(const QString &key, const QString &label, bool defaultValue = false);
    static Option choice(const QString &key, const QString &label, const QString &defaultValue, const QList<Choice> &choices);
    static Option format(const QString &key, const QString &label, const QString &defaultValue, const QList<Choice> &choices);
    static Option file(const QString &key, const QString &label, const QString &fileFilter);
};

/// Indentation shared by the formatters
Option indentOption(bool canMinify);
/// The text to indent with; nothing for the value "none".
std::optional<QString> indentUnit(const QVariantMap &options);

/// Base class of the tools. The sidebar, options and editor are built from the
/// fields, which a tool fills in its constructor.
class Tool
{
public:
    virtual ~Tool() = default;

    /// What the page of the tool shows; only tools for text use run().
    enum class View { Text, Checksum, Nuget };
    View view = View::Text;

    QString id;
    QString name;
    QString category; // see categories.h
    QString description;
    // Icon name from the freedesktop/Breeze theme
    QString icon = u"tools"_s;
    // KSyntaxHighlighting definition names such as "json", "yaml" or "xml"
    QString inputLanguage;
    QString outputLanguage;
    // False: no text output, only diagnostics (validators).
    bool hasOutput = true;
    // Extension suggested when saving
    QString outputSuffix = u".txt"_s;
    QList<Option> options;
    // The button that replaces the text in the editor with the output
    QString action = _("Format");
    // True: the output is in another format than the input.
    bool converts = false;

    // The following only matter to tools whose formats depend on their options.

    struct Languages {
        QString input;
        QString output;
    };
    virtual Languages languages(const QVariantMap &options) const;
    virtual QString suffix(const QVariantMap &options) const;
    /// Keys of the options that have no effect with the current ones
    virtual QStringList hiddenOptions(const QVariantMap &options) const;
    /// Options to change when a file with this suffix is opened
    virtual QVariantMap optionsForFile(const QString &suffix) const;

    QVariantMap defaults() const;

    /// Called in a background thread. Throws ToolError if it cannot finish.
    virtual Result run(const QString &text, const QVariantMap &options) const;
};

using ToolList = std::vector<std::unique_ptr<Tool>>;

/// Runs the tool and turns errors into diagnostics of the result.
Result execute(const Tool &tool, const QString &text, const QVariantMap &options = {});

} // namespace caki
