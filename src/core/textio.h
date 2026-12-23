// Reading and writing files in the right character encoding
#pragma once

#include <QByteArray>
#include <QString>

#include <optional>

namespace caki::textio {

/// Checks the BOM, then the XML declaration, and falls back to UTF-8.
/// Returns nothing if the data is not text in that encoding.
std::optional<QString> decode(const QByteArray &data);

/// Uses the encoding declared by the XML text, or UTF-8.
/// Returns nothing if the encoding lacks a character of the text.
std::optional<QByteArray> encode(const QString &text);

} // namespace caki::textio
