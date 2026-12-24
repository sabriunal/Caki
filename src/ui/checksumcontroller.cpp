#include "checksumcontroller.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QRegularExpression>

namespace caki {
namespace {

/// The address as the user means it; invalid if it is none
QUrl addressFrom(const QString &text)
{
    const QUrl url(text.contains("://"_L1) ? text : "https://"_L1 + text, QUrl::StrictMode);
    const bool isWeb = (url.scheme() == "https"_L1 || url.scheme() == "http"_L1) && !url.host().isEmpty();
    return isWeb ? url : QUrl();
}

} // namespace

ChecksumController::ChecksumController(const Tool &tool, QObject *parent)
    : ListController(tool, u"checksums"_s, parent)
{
    restore();
}

bool ChecksumController::isListReady() const
{
    return std::ranges::any_of(m_model.entries(), [](const FileModel::Entry &entry) {
        return !entry.running && entry.error.isEmpty();
    });
}

void ChecksumController::addFiles(const QList<QUrl> &urls)
{
    for (const QUrl &url : urls) {
        add({.id = 0, .url = url});
    }
}

bool ChecksumController::addAddresses(const QString &text)
{
    static const QRegularExpression space(u"\\s+"_s);
    QList<QUrl> urls;
    for (const QString &item : text.split(space, Qt::SkipEmptyParts)) {
        const QUrl url = addressFrom(item);
        if (!url.isValid()) {
            Q_EMIT fileError(_("This is not a web address: {address}").replace("{address}"_L1, item));
            return false;
        }
        urls.append(url);
    }
    Q_EMIT fileError(QString());
    addFiles(urls);
    return !urls.isEmpty();
}

void ChecksumController::optionChanged(const Option &)
{
    m_model.setAlgorithm(algorithm());
    for (int row = 0; row < m_model.rowCount(); ++row) {
        const FileModel::Entry &entry = m_model.entries()[row];
        if (entry.sums.hashes.contains(algorithm())) {
            finishNow(row);
        } else if (!entry.isRemote() && (entry.error.isEmpty() || !entry.sums.hashes.isEmpty())) {
            start(row);
        }
    }
    listChanged();
}

void ChecksumController::copyAll() const
{
    QString lines;
    for (const FileModel::Entry &entry : m_model.entries()) {
        if (const QString hash = entry.sums.hashes.value(algorithm()); !entry.running && !hash.isEmpty()) {
            lines += checksum::line(hash, entry.name());
        }
    }
    QGuiApplication::clipboard()->setText(lines);
}

} // namespace caki
