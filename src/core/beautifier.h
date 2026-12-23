// Runs js-beautify, which is written in JavaScript, in the engine of Qt.
#pragma once

#include <QString>

#include <functional>

namespace caki {

struct BeautifyOptions {
    QString indent;
    QString braceStyle = QStringLiteral("collapse");
};
/// Returns the text in the new layout.
using Beautifier = std::function<QString(const QString &text, const BeautifyOptions &options)>;

QString beautifyJavaScript(const QString &text, const BeautifyOptions &options);
QString beautifyCss(const QString &text, const BeautifyOptions &options);

} // namespace caki
