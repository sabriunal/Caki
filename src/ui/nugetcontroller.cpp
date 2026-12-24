#include "nugetcontroller.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QStandardPaths>

namespace caki {

NugetController::NugetController(const Tool &tool, QObject *parent)
    : ListController(tool, u"nuget"_s, parent)
    , m_version(listFile().value("version").toString())
{
    restore();
}

bool NugetController::isListReady() const
{
    // A manifest without some of the packages would only fail later.
    return !m_model.entries().isEmpty() && std::ranges::all_of(m_model.entries(), [](const FileModel::Entry &entry) {
        return !entry.running && entry.error.isEmpty();
    });
}

bool NugetController::setVersion(const QString &text)
{
    const QString version = text.trimmed();
    if (version == m_version) {
        return true;
    }
    if (!nuget::isVersion(version)) {
        Q_EMIT fileError(_("This is not a version: {version}").replace("{version}"_L1, version));
        return false;
    }
    Q_EMIT fileError(QString());
    m_version = version;
    listFile().setValue("version", version);
    Q_EMIT versionChanged();
    for (int row = 0; row < m_model.rowCount(); ++row) {
        FileModel::Entry &entry = m_model.entry(row);
        if (!entry.hasOwnVersion) {
            entry.version = version;
            entry.url = nuget::url(m_server, {entry.package, version});
            entry.sums = {};
            start(row);
        }
    }
    return true;
}

bool NugetController::addPackages(const QString &text)
{
    QList<nuget::Package> packages;
    try {
        packages = nuget::parse(text);
    } catch (const ToolError &error) {
        Q_EMIT fileError(error.diagnostics.first().message);
        return false;
    }
    if (m_version.isEmpty() && std::ranges::any_of(packages, &QString::isEmpty, &nuget::Package::version)) {
        Q_EMIT fileError(_("Enter the version of the packages first"));
        return false;
    }
    Q_EMIT fileError(QString());
    for (nuget::Package &package : packages) {
        const bool hasOwnVersion = !package.version.isEmpty();
        if (!hasOwnVersion) {
            package.version = m_version;
        }
        add({.id = 0, .url = nuget::url(m_server, package), .package = package.name, .version = package.version, .hasOwnVersion = hasOwnVersion});
    }
    return !packages.isEmpty();
}

QString NugetController::manifest() const
{
    QList<nuget::Source> sources;
    for (const FileModel::Entry &entry : m_model.entries()) {
        sources.append({{entry.package, entry.version}, entry.url, entry.sums.hashes.value(algorithm())});
    }
    return nuget::manifest(sources);
}

void NugetController::copyAll() const
{
    QGuiApplication::clipboard()->setText(manifest());
}

QUrl NugetController::suggestedFile() const
{
    return QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/nuget-sources.json"_L1);
}

void NugetController::save(const QUrl &url)
{
    if (isReady()) {
        writeFile(url, manifest().toUtf8());
    }
}

} // namespace caki
