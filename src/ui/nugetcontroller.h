#pragma once

#include "core/nuget.h"
#include "listcontroller.h"

namespace caki {

/// Makes the sources of a Flatpak manifest from the names of NuGet packages.
class NugetController : public ListController
{
    Q_OBJECT
    /// That of the packages without a version of their own
    Q_PROPERTY(QString version READ version NOTIFY versionChanged)

public:
    NugetController(const Tool &tool, QObject *parent);

    QString version() const { return m_version; }
    /// Fetches the packages again that use this version; false if it is none.
    Q_INVOKABLE bool setVersion(const QString &text);
    /// Adds the packages in the text; false if something is wrong with it.
    Q_INVOKABLE bool addPackages(const QString &text);

    Q_INVOKABLE void copyAll() const;
    Q_INVOKABLE QUrl suggestedFile() const;
    Q_INVOKABLE void save(const QUrl &url);

    /// For the tests
    void setServer(const QUrl &server) { m_server = server; }

Q_SIGNALS:
    void versionChanged();

private:
    void optionChanged(const Option &) override {}
    void optionsReset(bool) override {}
    QString algorithm() const override { return u"sha512"_s; }
    bool isListReady() const override;
    QString manifest() const;

    QUrl m_server = nuget::server();
    QString m_version;
};

} // namespace caki
