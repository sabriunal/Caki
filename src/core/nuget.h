// Packages of nuget.org as sources of a Flatpak manifest
#pragma once

#include "tool.h"

#include <QUrl>

namespace caki::nuget {

struct Package {
    QString name;
    QString version = {}; // empty if none was given
};

/// Reads names separated by spaces, line breaks or commas, also from a list in
/// quotes. Each can have a version of its own, as in "Name/1.2.3" or "Name@1.2.3".
/// Throws ToolError if one is not a name.
QList<Package> parse(const QString &text);

bool isVersion(const QString &text);

/// Where nuget.org has its packages
QUrl server();
QUrl url(const QUrl &server, const Package &package);

struct Source {
    Package package;
    QUrl url;
    QString sha512;
};
/// The JSON for "sources" in a manifest, which puts the packages into "nuget-sources"
QString manifest(const QList<Source> &sources);

} // namespace caki::nuget
