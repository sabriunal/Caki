// Checksums of files and downloads
#pragma once

#include "tool.h"

#include <QMap>
#include <QUrl>

#include <functional>
#include <stop_token>

namespace caki::checksum {

/// Values are those of the option of the tool, such as "sha256".
QList<Choice> algorithms();

struct Sums {
    QMap<QString, QString> hashes; // by algorithm, in hexadecimal
    qint64 size = 0;
    qint64 modified = 0; // when the file was changed last, in ms since 1970; 0 for downloads
};

/// The server answered with an error.
class HttpError : public ToolError
{
public:
    HttpError(int status, const QString &message)
        : ToolError(message)
        , status(status)
    {
    }
    int status;
};

/// Called now and then with the bytes read so far and all of them, -1 if unknown
using Progress = std::function<void(qint64 done, qint64 total)>;

// These block, so call them in a background thread. They throw ToolError.
// After a stop the result has no meaning.

Sums ofFile(const QString &path, const QString &algorithm, std::stop_token stop = {}, const Progress &progress = {});

/// Reads what the server sends without storing it. Has the hashes of all
/// algorithms, so that another one needs no second download.
Sums ofDownload(const QUrl &url, std::stop_token stop = {}, const Progress &progress = {});

/// A line as sha256sum writes it and `sha256sum --check` reads it
QString line(const QString &hash, const QString &name);

} // namespace caki::checksum
