#ifndef QTSYNC_CORE_H
#define QTSYNC_CORE_H

#include <QtCore>
#include <stdexcept>

namespace Sync {

struct Error : std::runtime_error {
    explicit Error(const QString &s) : std::runtime_error(s.toUtf8().constData()) {}
};

struct Entry {
    bool dir = false;
    qint64 size = 0;
    QString hash;

    bool operator==(const Entry &o) const {
        return dir == o.dir && (dir || hash == o.hash);
    }

    bool operator!=(const Entry &o) const {
        return !(*this == o);
    }
};

using Manifest = QMap<QString, Entry>;

struct Share {
    QString alias;
    QString path;
    QString fileName;
    bool directory = true;
};

using Shares = QList<Share>;
enum class Kind { Download, Upload, MkLocal, MkRemote, DeleteLocal, DeleteRemote, Conflict };

struct Action {
    Kind kind;
    QString path;
    Entry local;
    Entry remote;
};

struct Plan {
    QList<Action> actions;
    QStringList deletions;
};

QString hashFile(const QString &path);
QString signature(const QString &path);
QString nonce();
QByteArray hmac(const QByteArray &key, const QByteArray &message);
bool secureEqual(const QByteArray &a, const QByteArray &b);
void validatePath(const QString &path);
Shares makeShares(const QStringList &paths);
QString resolve(const Shares &shares, const QString &path);
Shares clientShares(const Shares &remote, const QString &root);
Manifest scan(const Shares &shares);
QJsonArray entriesJson(const Manifest &manifest);
Manifest entriesFromJson(const QJsonArray &array);
QJsonArray sharesJson(const Shares &shares);
Shares sharesFromJson(const QJsonArray &array);
Plan plan(const Manifest &local, const Manifest &remote, const Manifest &base);
void checkExpected(const QString &path, const QString &expected);
QString trashDirectory(const Shares &shares, const QString &virtualPath);
void trash(const QString &path, const QString &expected, const QString &archiveDirectory = {});
QString conflictPath(const QString &path);
void copyAtomic(const QString &from, const QString &to, const QString &expected);
QString statePath(const QString &serverId, const QString &root);
Manifest loadState(const QString &path);
void saveState(const QString &path, const Manifest &manifest);

}

#endif // QTSYNC_CORE_H
