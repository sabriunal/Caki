#include "checksum.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>

#include <openssl/evp.h>

namespace caki::checksum {
namespace {

constexpr qint64 ChunkSize = 1 << 20;
constexpr int ProgressMs = 100;
constexpr int TimeoutMs = 30'000;

struct Algorithm {
    const char16_t *id;
    const char16_t *name;
    const EVP_MD *(*type)();
};
// Those that the sources in a Flatpak manifest can have
constexpr Algorithm Algorithms[] = {
    {u"sha256", u"SHA-256", EVP_sha256},
    {u"sha512", u"SHA-512", EVP_sha512},
    {u"sha1", u"SHA-1", EVP_sha1},
    {u"md5", u"MD5", EVP_md5},
};

/// OpenSSL uses the instructions of the processor for hashes and is about ten
/// times as fast as QCryptographicHash.
class Hash
{
public:
    explicit Hash(const EVP_MD *type)
    {
        check(EVP_DigestInit_ex(m_context.get(), type, nullptr));
    }

    void add(QByteArrayView data)
    {
        check(EVP_DigestUpdate(m_context.get(), data.data(), size_t(data.size())));
    }

    QString result()
    {
        QByteArray digest(EVP_MAX_MD_SIZE, Qt::Uninitialized);
        unsigned int size = 0;
        check(EVP_DigestFinal_ex(m_context.get(), reinterpret_cast<unsigned char *>(digest.data()), &size));
        return QString::fromLatin1(digest.first(size).toHex());
    }

private:
    static void check(int result)
    {
        // The system may forbid old algorithms.
        if (result != 1) {
            throw ToolError(_("This algorithm is not available"));
        }
    }

    struct Free {
        void operator()(EVP_MD_CTX *context) const { EVP_MD_CTX_free(context); }
    };
    std::unique_ptr<EVP_MD_CTX, Free> m_context{EVP_MD_CTX_new()};
};

/// Adds data to the hash of one algorithm, or of all without a name.
class Hasher
{
public:
    Hasher(const QString &algorithm, const Progress &progress)
        : m_progress(progress)
    {
        for (const Algorithm &item : Algorithms) {
            const QString id = QString::fromUtf16(item.id);
            if (algorithm.isEmpty() || algorithm == id) {
                m_hashes.emplace_back(id, Hash(item.type()));
            }
        }
        m_clock.start();
    }

    void add(QByteArrayView data, qint64 total)
    {
        for (auto &[id, hash] : m_hashes) {
            hash.add(data);
        }
        m_size += data.size();
        if (m_progress && m_clock.elapsed() >= ProgressMs) {
            m_progress(m_size, total);
            m_clock.restart();
        }
    }

    qint64 size() const { return m_size; }

    /// Call only once, at the end.
    Sums sums()
    {
        Sums sums{.hashes = {}, .size = m_size};
        for (auto &[id, hash] : m_hashes) {
            sums.hashes[id] = hash.result();
        }
        return sums;
    }

private:
    std::vector<std::pair<QString, Hash>> m_hashes;
    const Progress &m_progress;
    QElapsedTimer m_clock;
    qint64 m_size = 0;
};

} // namespace

QList<Choice> algorithms()
{
    QList<Choice> choices;
    for (const Algorithm &item : Algorithms) {
        choices.append({QString::fromUtf16(item.id), QString::fromUtf16(item.name)});
    }
    return choices;
}

Sums ofFile(const QString &path, const QString &algorithm, std::stop_token stop, const Progress &progress)
{
    const QFileInfo info(path);
    if (info.exists() && !info.isFile()) {
        throw ToolError(info.isDir() ? _("This is a folder") : _("This is not a regular file"));
    }
    QFile file(path);
    const auto failed = [&] {
        return ToolError(_("Could not open the file: {error}").replace("{error}"_L1, file.errorString()));
    };
    if (!file.open(QIODevice::ReadOnly | QIODevice::Unbuffered)) {
        throw failed();
    }
    Hasher hasher(algorithm, progress);
    QByteArray chunk(ChunkSize, Qt::Uninitialized);
    while (!stop.stop_requested()) {
        const qint64 length = file.read(chunk.data(), chunk.size());
        if (length < 0) {
            throw failed();
        }
        if (length == 0) {
            break;
        }
        hasher.add(QByteArrayView(chunk).first(length), file.size());
    }
    Sums sums = hasher.sums();
    sums.modified = info.lastModified().toMSecsSinceEpoch();
    return sums;
}

Sums ofDownload(const QUrl &url, std::stop_token stop, const Progress &progress)
{
    QNetworkRequest request(url);
    request.setTransferTimeout(TimeoutMs);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Caki/" VERSION));
    // Otherwise Qt unpacks compressed answers, and the hash would not be that of the file.
    request.setRawHeader("Accept-Encoding", "identity");

    QNetworkAccessManager network;
    const std::unique_ptr<QNetworkReply> reply(network.get(request));
    reply->setReadBufferSize(8 * ChunkSize);

    Hasher hasher({}, progress);
    qint64 total = -1;
    const auto read = [&] {
        const QVariant length = reply->header(QNetworkRequest::ContentLengthHeader);
        total = length.isValid() ? length.toLongLong() : -1;
        while (reply->bytesAvailable() > 0) {
            hasher.add(reply->read(ChunkSize), total);
        }
    };
    QEventLoop loop;
    QObject::connect(reply.get(), &QNetworkReply::readyRead, &loop, read);
    QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
    {
        const std::stop_callback abort(stop, [&reply] {
            QMetaObject::invokeMethod(reply.get(), &QNetworkReply::abort, Qt::QueuedConnection);
        });
        loop.exec();
    }
    if (stop.stop_requested()) {
        return {};
    }
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status >= 400) {
        const QString reason = reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
        throw HttpError(status, _("The server answered: {status}").replace("{status}"_L1, u"%1 %2"_s.arg(status).arg(reason).trimmed()));
    }
    if (reply->error() != QNetworkReply::NoError) {
        throw ToolError(_("Could not download the file: {error}").replace("{error}"_L1, reply->errorString()));
    }
    read();
    if (total >= 0 && hasher.size() != total) {
        throw ToolError(_("The download is incomplete"));
    }
    return hasher.sums();
}

QString line(const QString &hash, const QString &name)
{
    if (!name.contains(u'\\') && !name.contains(u'\n')) {
        return hash + "  "_L1 + name + u'\n';
    }
    QString escaped = name;
    escaped.replace("\\"_L1, "\\\\"_L1).replace("\n"_L1, "\\n"_L1);
    return u'\\' + hash + "  "_L1 + escaped + u'\n';
}

} // namespace caki::checksum
