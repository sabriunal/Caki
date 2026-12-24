#include "listcontroller.h"

#include <QClipboard>
#include <QDateTime>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>

namespace caki {
namespace {

constexpr int MaxThreads = 4;
constexpr int SaveDelayMs = 500;

QString sizeText(qint64 bytes)
{
    return QLocale().formattedDataSize(bytes);
}

} // namespace

// The list

QString FileModel::Entry::name() const
{
    if (!package.isEmpty()) {
        return package + u' ' + version;
    }
    const QString name = url.fileName();
    return !name.isEmpty() ? name : isRemote() ? url.host() : url.toLocalFile();
}

int FileModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_entries.size());
}

QVariant FileModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid)) {
        return {};
    }
    const Entry &entry = m_entries[index.row()];
    switch (role) {
    case Qt::DisplayRole:
    case Name:
        return entry.name();
    case Remote:
        return entry.isRemote();
    case Detail: {
        if (!entry.error.isEmpty()) {
            return entry.error;
        }
        QString size;
        if (!entry.running) {
            // The file may have changed since then.
            size = sizeText(entry.sums.size) + u" · "_s + QLocale().toString(QDateTime::fromMSecsSinceEpoch(entry.computed), QLocale::ShortFormat);
        } else if (entry.done > 0) {
            size = sizeText(entry.done) + (entry.total > 0 ? " / "_L1 + sizeText(entry.total) : QString());
        }
        if (!entry.isRemote() || !entry.package.isEmpty()) {
            return size; // The sandbox gives files another path, which would only confuse.
        }
        return size + (size.isEmpty() ? QString() : u" · "_s) + entry.url.toDisplayString();
    }
    case Progress:
        return entry.total > 0 ? double(entry.done) / double(entry.total) : -1.0;
    case State:
        return entry.running ? u"running"_s : entry.error.isEmpty() ? u"ok"_s : u"error"_s;
    case Hash:
        return entry.sums.hashes.value(m_algorithm);
    }
    return {};
}

QHash<int, QByteArray> FileModel::roleNames() const
{
    return {{Name, "name"}, {Remote, "remote"}, {Detail, "detail"}, {Progress, "progress"}, {State, "state"}, {Hash, "hash"}};
}

int FileModel::rowOf(int id) const
{
    const auto item = std::ranges::find(m_entries, id, &Entry::id);
    return item == m_entries.end() ? -1 : int(item - m_entries.begin());
}

int FileModel::rowOf(const QUrl &url) const
{
    const auto item = std::ranges::find(m_entries, url, &Entry::url);
    return item == m_entries.end() ? -1 : int(item - m_entries.begin());
}

void FileModel::append(const Entry &entry)
{
    const int row = int(m_entries.size());
    beginInsertRows({}, row, row);
    m_entries.append(entry);
    endInsertRows();
}

void FileModel::remove(int row)
{
    beginRemoveRows({}, row, row);
    m_entries.removeAt(row);
    endRemoveRows();
}

void FileModel::clear()
{
    beginResetModel();
    m_entries.clear();
    endResetModel();
}

void FileModel::update(int row)
{
    Q_EMIT dataChanged(index(row), index(row));
}

void FileModel::setAlgorithm(const QString &algorithm)
{
    m_algorithm = algorithm;
    if (!m_entries.isEmpty()) {
        Q_EMIT dataChanged(index(0), index(int(m_entries.size()) - 1));
    }
}

// The work

ListController::ListController(const Tool &tool, const QString &file, QObject *parent)
    : ToolController(tool, parent)
    , m_file(file)
{
    m_pool.setMaxThreadCount(MaxThreads);
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(SaveDelayMs);
    connect(&m_saveTimer, &QTimer::timeout, this, &ListController::save);
}

ListController::~ListController()
{
    stop();
    m_pool.waitForDone();
}

void ListController::stop()
{
    m_pool.clear();
    for (int row = 0; row < m_model.rowCount(); ++row) {
        m_model.entry(row).stop.request_stop();
    }
    if (m_saveTimer.isActive()) {
        m_saveTimer.stop();
        save();
    }
}

QSettings ListController::listFile() const
{
    return QSettings(QSettings::defaultFormat(), QSettings::UserScope, QCoreApplication::organizationName(), m_file);
}

void ListController::add(const FileModel::Entry &entry)
{
    int row = m_model.rowOf(entry.url);
    if (row < 0) {
        row = m_model.rowCount();
        m_model.append(entry);
    } else {
        m_model.entry(row).sums = {};
    }
    start(row);
}

void ListController::finishNow(int row)
{
    FileModel::Entry &entry = m_model.entry(row);
    entry.stop.request_stop();
    entry.id = ++m_lastId;
    entry.running = false;
    entry.error.clear();
    m_model.update(row);
}

void ListController::start(int row)
{
    FileModel::Entry &entry = m_model.entry(row);
    entry.stop.request_stop();
    entry.stop = {};
    entry.id = ++m_lastId;
    entry.running = true;
    entry.done = 0;
    entry.total = -1;
    entry.error.clear();
    m_model.update(row);
    listChanged();

    m_pool.start([this, id = entry.id, url = entry.url, isPackage = !entry.package.isEmpty(), algorithm = algorithm(), stop = entry.stop.get_token()] {
        if (stop.stop_requested()) {
            return;
        }
        const auto progress = [this, id](qint64 done, qint64 total) {
            QMetaObject::invokeMethod(this, [=, this] {
                showProgress(id, done, total);
            });
        };
        checksum::Sums sums;
        QString error;
        try {
            sums = url.isLocalFile() ? checksum::ofFile(url.toLocalFile(), algorithm, stop, progress) : checksum::ofDownload(url, stop, progress);
        } catch (const checksum::HttpError &failure) {
            error = isPackage && failure.status == 404 ? _("There is no such package or version") : failure.diagnostics.first().message;
        } catch (const ToolError &failure) {
            error = failure.diagnostics.first().message;
        }
        if (stop.stop_requested()) {
            return; // The hash is that of a part of the file.
        }
        QMetaObject::invokeMethod(this, [=, this] {
            finish(id, sums, error);
        });
    });
}

void ListController::showProgress(int id, qint64 done, qint64 total)
{
    if (const int row = m_model.rowOf(id); row >= 0) {
        m_model.entry(row).done = done;
        m_model.entry(row).total = total;
        m_model.update(row);
    }
}

void ListController::finish(int id, const checksum::Sums &sums, const QString &error)
{
    const int row = m_model.rowOf(id);
    if (row < 0) {
        return;
    }
    FileModel::Entry &entry = m_model.entry(row);
    entry.running = false;
    entry.error = error;
    if (error.isEmpty()) {
        // Keep the hashes of other algorithms, unless the file is another one now.
        const checksum::Sums old = std::exchange(entry.sums, sums);
        if (old.size == sums.size && old.modified == sums.modified) {
            entry.sums.hashes.insert(old.hashes);
        }
        entry.computed = QDateTime::currentMSecsSinceEpoch();
    }
    m_model.update(row);
    listChanged();
}

void ListController::remove(int row)
{
    m_model.entry(row).stop.request_stop();
    m_model.remove(row);
    listChanged();
}

void ListController::clear()
{
    stop();
    m_model.clear();
    Q_EMIT fileError(QString());
    listChanged();
}

void ListController::copy(int row) const
{
    QGuiApplication::clipboard()->setText(m_model.entries()[row].sums.hashes.value(algorithm()));
}

void ListController::listChanged()
{
    const bool ready = isListReady();
    if (ready != m_ready) {
        m_ready = ready;
        Q_EMIT readyChanged();
    }
    m_saveTimer.start();
}

void ListController::save()
{
    QJsonArray list;
    for (const FileModel::Entry &entry : m_model.entries()) {
        QJsonObject hashes;
        for (const auto &[algorithm, hash] : entry.sums.hashes.asKeyValueRange()) {
            hashes[algorithm] = hash;
        }
        list.append(QJsonObject{
            {u"url"_s, entry.url.toString(QUrl::FullyEncoded | QUrl::RemovePassword)},
            {u"package"_s, entry.package},
            {u"version"_s, entry.version},
            {u"ownVersion"_s, entry.hasOwnVersion},
            {u"hashes"_s, hashes},
            {u"size"_s, entry.sums.size},
            {u"modified"_s, entry.sums.modified},
            {u"computed"_s, entry.computed},
            {u"error"_s, entry.error},
            {u"running"_s, entry.running},
        });
    }
    listFile().setValue("files", QString::fromUtf8(QJsonDocument(list).toJson(QJsonDocument::Compact)));
}

void ListController::restore()
{
    m_model.setAlgorithm(algorithm());
    const QByteArray saved = listFile().value("files").toString().toUtf8();
    const QJsonArray list = QJsonDocument::fromJson(saved).array();
    for (const QJsonValue &item : list) {
        FileModel::Entry entry{.id = ++m_lastId, .url = QUrl(item[u"url"].toString())};
        if (!entry.url.isValid() || entry.url.isEmpty()) {
            continue;
        }
        entry.package = item[u"package"].toString();
        entry.version = item[u"version"].toString();
        entry.hasOwnVersion = item[u"ownVersion"].toBool();
        const QJsonObject hashes = item[u"hashes"].toObject();
        for (auto hash = hashes.begin(); hash != hashes.end(); ++hash) {
            entry.sums.hashes[hash.key()] = hash->toString();
        }
        entry.sums.size = item[u"size"].toInteger();
        entry.sums.modified = item[u"modified"].toInteger();
        entry.computed = item[u"computed"].toInteger();
        entry.running = false;
        entry.error = item[u"error"].toString();
        if (item[u"running"].toBool() || (entry.error.isEmpty() && !entry.sums.hashes.contains(algorithm()))) {
            entry.error = _("Not finished, because Caki was closed. Add it again to compute it.");
        }
        m_model.append(entry);
    }
    m_ready = isListReady();
}

} // namespace caki
