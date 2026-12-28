#pragma once

#include "listcontroller.h"

namespace caki {

/// Computes the checksums of files and of what is behind addresses.
class ChecksumController : public ListController
{
    Q_OBJECT

public:
    ChecksumController(const Tool &tool, QObject *parent);

    Q_INVOKABLE void addFiles(const QList<QUrl> &urls);
    /// Adds the addresses in the text; false if it has one that cannot be used.
    Q_INVOKABLE bool addAddresses(const QString &text);
    /// Copies the list in the format of sha256sum.
    Q_INVOKABLE void copyAll() const;

private:
    void optionChanged(const Option &option) override;
    void optionsReset(bool) override { optionChanged({}); }
    QString algorithm() const override { return m_values[u"algorithm"_s].toString(); }
    bool isListReady() const override;
};

} // namespace caki
