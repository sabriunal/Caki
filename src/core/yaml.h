// Conversion between the JSON document model and YAML
#pragma once

#include "json.h"

namespace caki::yaml {

/// YAML aliases can blow up a small document exponentially.
constexpr int MaxNodes = 1'000'000;

/// Reads with the YAML 1.2 core schema. Several documents become an array.
json::Value parse(const QString &text, QList<Diagnostic> &warnings, int maxNodes = MaxNodes);

/// Puts a blank line between the modules of a Flatpak manifest.
QString dump(const json::Value &value);

} // namespace caki::yaml
