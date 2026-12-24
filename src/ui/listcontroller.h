#pragma once

#include "core/checksum.h"
#include "toolcontroller.h"

#include <QAbstractListModel>
#include <QThreadPool>
#include <QTimer>

namespace caki {

/// The files, downloads and packages in the list
class FileModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Role { Name = Qt::UserRole, Remote, Detail, Progress, State, Hash };

    struct Entry {
        int id; // of the work; results of older work are dropped
        QUrl url;
        QString package = {}; // only of a package
        QString version = {};
        bool hasOwnVersion = false; // given with its name
        bool running = true;
        qint64 done = 0;
        qint64 total = -1;
        QString error = {};
        checksum::Sums sums = {};
        qint64 computed = 0; // when, in ms since 1970
        std::stop_source stop = {};

        bool isRemote() const { return !url.isLocalFile(); }
        QString name() const;
    };

    using QAbstractListModel::QAbstractListModel;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    const QList<Entry> &entries() const { return m_entries; }
    Entry &entry(int row) { return m_entries[row]; }
    int rowOf(int id) const;
    int rowOf(const QUrl &url) const;
    void append(const Entry &entry);
    void remove(int row);
    void clear();
    void update(int row);
    void setAlgorithm(const QString &algorithm);

private:
    QList<Entry> m_entries;
    QString m_algorithm;
};

/// A tool that computes the hashes of what is in its list, which it keeps for the next start.
class ListController : public ToolController
{
    Q_OBJECT
    Q_PROPERTY(QAbstractItemModel *files READ files CONSTANT)
    /// Whether there is something to copy
    Q_PROPERTY(bool ready READ isReady NOTIFY readyChanged)

public:
    /// `file` is the name of the file with the list, beside the settings.
    ListController(const Tool &tool, const QString &file, QObject *parent);
    ~ListController() override;

    QAbstractItemModel *files() { return &m_model; }
    bool isReady() const { return m_ready; }
    void stop() override;

    Q_INVOKABLE void remove(int row);
    Q_INVOKABLE void clear();
    /// Copies one hash.
    Q_INVOKABLE void copy(int row) const;

Q_SIGNALS:
    void readyChanged();

protected:
    virtual QString algorithm() const = 0;
    virtual bool isListReady() const = 0;

    QSettings listFile() const;
    /// Adds it, or reads it again if it is there, such as after an error.
    void add(const FileModel::Entry &entry);
    void start(int row);
    /// Drops the work on an entry whose hash is known.
    void finishNow(int row);
    void listChanged();
    /// To be called in the constructor of the derived class
    void restore();

    FileModel m_model;

private:
    void showProgress(int id, qint64 done, qint64 total);
    void finish(int id, const checksum::Sums &sums, const QString &error);
    void save();

    const QString m_file;
    // Not the thread of the other tools, which a large file would block
    QThreadPool m_pool;
    QTimer m_saveTimer; // runs while there is something to save
    int m_lastId = 0;
    bool m_ready = false;
};

} // namespace caki
