#include <QMessageAuthenticationCode>

#include "core.h"

namespace Sync {
QString hashFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) { throw Error(QStringLiteral("Не удалось прочитать %1: %2").arg(path, f.errorString())); }
    QCryptographicHash h(QCryptographicHash::Sha256);
    while (!f.atEnd()) {
        const QByteArray block = f.read(256 * 1024);
        if (block.isEmpty() && f.error() != QFile::NoError) { throw Error(f.errorString()); }
        h.addData(block);
    }
    return QString::fromLatin1(h.result().toHex());
}

QString signature(const QString &path) {
    QFileInfo f(path);
    if (f.isSymLink() || f.isJunction()) { throw Error(QStringLiteral("Символические ссылки запрещены: %1").arg(path)); }
    if (!f.exists()) { return {}; }
    if (f.isDir()) { return QStringLiteral("dir"); }
    if (!f.isFile()) { throw Error(QStringLiteral("Необычный тип файла: %1").arg(path)); }
    return hashFile(path);
}

QString nonce() {
    return QUuid::createUuid().toString(QUuid::Id128);
}

QByteArray hmac(const QByteArray &key, const QByteArray &message) {
    return QMessageAuthenticationCode::hash(message, key, QCryptographicHash::Sha256).toHex();
}

bool secureEqual(const QByteArray &a, const QByteArray &b) {
    if (a.size() != b.size()) { return false; }
    unsigned char diff = 0;
    for (int i = 0; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    }
    return diff == 0;
}

void validatePath(const QString &path) {
    if (path.isEmpty() || path.size() > 2048 || path.contains('\\')) { throw Error("Недопустимый путь"); }
    static const QRegularExpression invalid(QStringLiteral("[<>:\"|?*\\x00-\\x1f]"));
    static const QRegularExpression reserved(QStringLiteral("^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\\.|$)"), QRegularExpression::CaseInsensitiveOption);
    for (const auto &s : path.split('/')) {
        if (s.isEmpty() || s == "." || s == ".." || s.endsWith('.') || s.endsWith(' ') || s.startsWith(".qtsync-", Qt::CaseInsensitive) || s.size() > 240 ||
            invalid.match(s).hasMatch() || reserved.match(s).hasMatch()) {
            throw Error(QStringLiteral("Недопустимое имя: %1").arg(path));
        }
    }
}

static void noLinks(const QString &path) {
    QString p = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    for (;;) {
        QFileInfo f(p);
        if (f.isSymLink() || f.isJunction()) { throw Error(QStringLiteral("Ссылки и junction не поддерживаются: %1").arg(p)); }
        QString parent = f.absolutePath();
        if (parent == p) { break; }
        p = parent;
    }
}

Shares makeShares(const QStringList &paths) {
    Shares result;
    QSet<QString> aliases;
    for (const auto &p : paths) {
        noLinks(p);
        QFileInfo f(p);
        if (!f.exists() || (!f.isDir() && !f.isFile())) { throw Error(QStringLiteral("Путь не найден: %1").arg(p)); }
        Share s;
        s.path = f.canonicalFilePath();
        s.directory = f.isDir();
        s.fileName = f.fileName();
        s.alias = s.directory ? f.fileName() : f.completeBaseName();
        if (s.alias.isEmpty()) { s.alias = s.fileName; }
        validatePath(s.alias);
        if (aliases.contains(s.alias.toCaseFolded())) { throw Error("Имена выбранных ресурсов совпадают. Выберите ресурсы с разными именами."); }
        for (const auto &other : result) {
            const QString a = s.path.toCaseFolded(), b = other.path.toCaseFolded();
            if (a == b || (s.directory && b.startsWith(a + '/')) || (other.directory && a.startsWith(b + '/'))) {
                throw Error("Выбранные пути пересекаются: достаточно выбрать родительский каталог.");
            }
        }
        aliases.insert(s.alias.toCaseFolded());
        result.append(s);
    }
    if (result.isEmpty()) { throw Error("Не выбраны файлы или каталоги"); }
    return result;
}

static bool allowedFile(const Share &s, const QString &tail) {
    return tail == s.fileName || QRegularExpression("^" + QRegularExpression::escape(s.fileName) + "\\.conflict-client-[0-9a-f]{32}$").match(tail).hasMatch();
}

QString resolve(const Shares &shares, const QString &path) {
    validatePath(path);
    const QString alias = path.section('/', 0, 0), tail = path.section('/', 1);
    for (const auto &s : shares) {
        if (s.alias == alias) {
            QString target;
            if (s.directory) {
                target = s.path + (tail.isEmpty() ? QString() : '/' + tail);
            } else {
                if (tail.isEmpty()) {
                    target = QFileInfo(s.path).absolutePath(); // virtual root of a single-file resource
                } else if (allowedFile(s, tail)) {
                    target = QFileInfo(s.path).absolutePath() + '/' + tail;
                } else {
                    throw Error("Доступ за пределы выбранного файла запрещён");
                }
            }
            noLinks(target);
            return QDir::cleanPath(target);
        }
    }
    throw Error("Неизвестный ресурс");
}

Shares clientShares(const Shares &remote, const QString &root) {
    noLinks(root);
    Shares result;
    for (Share s : remote) {
        // Client's exported view mirrors server's namespace; file shares keep filtering.
        s.path = QDir(root).absoluteFilePath(s.alias + (s.directory ? QString() : '/' + s.fileName));
        result.append(s);
    }
    return result;
}

static void addEntry(Manifest &m, QSet<QString> &names, const QString &v, const QString &p) {
    validatePath(v);
    noLinks(p);
    if (names.contains(v.toCaseFolded())) { throw Error(QStringLiteral("Имена отличаются только регистром: %1").arg(v)); }
    names.insert(v.toCaseFolded());
    const QFileInfo before(p);
    if (!before.isReadable()) { throw Error(QStringLiteral("Нет доступа для чтения: %1").arg(p)); }
    Entry e;
    e.dir = before.isDir();
    e.size = e.dir ? 0 : before.size();
    if (!e.dir) {
        if (!before.isFile()) { throw Error("Поддерживаются только обычные файлы и каталоги"); }
        e.hash = hashFile(p);
        const QFileInfo after(p);
        if (before.size() != after.size() || before.lastModified() != after.lastModified()) {
            throw Error("Файл изменился во время сканирования. Повторите синхронизацию.");
        }
    }
    m.insert(v, e);
    if (m.size() > 50000) { throw Error("Лимит: 50 000 файлов и каталогов на набор ресурсов"); }
}

static void scanDirectory(Manifest &m, QSet<QString> &names, const QString &v, const QString &p) {
    addEntry(m, names, v, p);
    const QFileInfoList list = QDir(p).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
    for (const auto &f : list) {
        if (f.fileName().startsWith(".qtsync-", Qt::CaseInsensitive)) { continue; }
        const QString child = v + '/' + f.fileName();
        if (f.isDir() && !f.isSymLink()) {
            scanDirectory(m, names, child, f.absoluteFilePath());
        } else {
            addEntry(m, names, child, f.absoluteFilePath());
        }
    }
}

Manifest scan(const Shares &shares) {
    Manifest m;
    QSet<QString> names;
    for (const auto &s : shares) {
        noLinks(s.path);
        if (s.directory) {
            if (!QFileInfo::exists(s.path)) { continue; }
            if (!QFileInfo(s.path).isDir()) { throw Error("Тип ресурса изменился"); }
            scanDirectory(m, names, s.alias, s.path);
        } else {
            m.insert(s.alias, Entry{true, 0, {}});
            names.insert(s.alias.toCaseFolded());
            const QDir parent(QFileInfo(s.path).absolutePath());
            const QFileInfoList files = parent.entryInfoList(QDir::Files | QDir::Hidden | QDir::System);
            for (const auto &f : files) {
                if (allowedFile(s, f.fileName())) { addEntry(m, names, s.alias + '/' + f.fileName(), f.absoluteFilePath()); }
            }
        }
    }
    return m;
}

QJsonArray entriesJson(const Manifest &m) {
    QJsonArray a;
    for (auto i = m.begin(); i != m.end(); ++i) {
        a.append(QJsonObject{{"p", i.key()}, {"d", i->dir}, {"s", QString::number(i->size)}, {"h", i->hash}});
    }
    return a;
}

Manifest entriesFromJson(const QJsonArray &a) {
    if (a.size() > 50000) { throw Error("Слишком большой манифест"); }
    Manifest m;
    QSet<QString> names;
    const QRegularExpression sha("^[0-9a-f]{64}$");
    for (const auto &v : a) {
        const QJsonObject o = v.toObject();
        const QString p = o["p"].toString();
        validatePath(p);
        bool ok = false;
        Entry e{o["d"].toBool(), o["s"].toString().toLongLong(&ok), o["h"].toString()};
        if (!ok || e.size < 0 || (!e.dir && !sha.match(e.hash).hasMatch()) || names.contains(p.toCaseFolded())) { throw Error("Некорректный манифест"); }
        names.insert(p.toCaseFolded());
        m.insert(p, e);
    }
    for (auto i = m.begin(); i != m.end(); ++i) {
        QString p = i.key();
        while (p.contains('/')) {
            p = p.section('/', 0, -2);
            if (!m.contains(p) || !m[p].dir) { throw Error("Некорректная иерархия манифеста"); }
        }
    }
    return m;
}

QJsonArray sharesJson(const Shares &shares) {
    QJsonArray a;
    for (const auto &s : shares) {
        a.append(QJsonObject{{"alias", s.alias}, {"directory", s.directory}, {"file", s.fileName}});
    }
    return a;
}

Shares sharesFromJson(const QJsonArray &a) {
    Shares result;
    QSet<QString> names;
    if (a.size() > 1000) { throw Error("Слишком много ресурсов"); }
    for (const auto &v : a) {
        QJsonObject o = v.toObject();
        Share s{o["alias"].toString(), {}, o["file"].toString(), o["directory"].toBool()};
        validatePath(s.alias);
        validatePath(s.fileName);
        if (s.alias.contains('/') || s.fileName.contains('/') || names.contains(s.alias.toCaseFolded())) { throw Error("Некорректный ресурс"); }
        names.insert(s.alias.toCaseFolded());
        result.append(s);
    }
    return result;
}

Plan plan(const Manifest &l, const Manifest &r, const Manifest &base) {
    Plan p;
    QSet<QString> all;
    for (const auto &k : l.keys()) {
        all.insert(k);
    }
    for (const auto &k : r.keys()) {
        all.insert(k);
    }
    for (const auto &k : base.keys()) {
        all.insert(k);
    }
    QStringList sorted = all.values();
    sorted.sort();
    QSet<QString> casing;
    for (const auto &k : sorted) {
        if (casing.contains(k.toCaseFolded())) {
            throw Error(QStringLiteral("Различается регистр имён на клиенте и сервере: %1. Сначала переименуйте файл.").arg(k));
        }
        casing.insert(k.toCaseFolded());
    }
    QList<Action> deletes;
    for (const auto &k : sorted) {
        const bool hasL = l.contains(k), hasR = r.contains(k), had = base.contains(k);
        const Entry le = l.value(k), re = r.value(k);
        if (!hasL && !hasR) {
            if (had && !base.value(k).dir) { p.deletions.append(k + " — удалён на обеих сторонах"); }
            continue;
        }
        if (hasL && hasR && le.dir != re.dir) { throw Error(QStringLiteral("Конфликт файла и каталога: %1. Переименуйте один из них.").arg(k)); }
        if (hasL && hasR && le == re) { continue; }
        if (had && hasL != hasR) {
            // Virtual share roots are retained; only empty directories can be removed.
            if (!k.contains('/') && (le.dir || re.dir)) {
                p.actions.append({hasL ? Kind::MkRemote : Kind::MkLocal, k, le, re});
                continue;
            }
            deletes.append({hasL ? Kind::DeleteLocal : Kind::DeleteRemote, k, le, re});
            p.deletions.append(QStringLiteral("%1 — удалён %2; удалить %3%4")
                                       .arg(k + ((hasL ? le.dir : re.dir) ? "/" : ""), hasL ? "на сервере" : "на клиенте", hasL ? "на клиенте" : "на сервере",
                                            (hasL ? le : re) != base.value(k) ? " (оставшаяся копия изменена; будет помещена в корзину)" : ""));
            continue;
        }
        if (!hasL) {
            p.actions.append({re.dir ? Kind::MkLocal : Kind::Download, k, le, re});
        } else if (!hasR) {
            p.actions.append({le.dir ? Kind::MkRemote : Kind::Upload, k, le, re});
        } else if (le.dir) {
            continue;
        } else if (had && le == base.value(k)) {
            p.actions.append({Kind::Download, k, le, re});
        } else if (had && re == base.value(k)) {
            p.actions.append({Kind::Upload, k, le, re});
        } else {
            p.actions.append({Kind::Conflict, k, le, re});
        }
    }
    // Children before parents; directories only rmdir, never recursive deletion.
    std::sort(deletes.begin(), deletes.end(), [](const Action &a, const Action &b) {
        return a.path > b.path;
    });
    p.actions.append(deletes);
    return p;
}

void checkExpected(const QString &path, const QString &expected) {
    noLinks(path);
    if (signature(path) != expected) { throw Error(QStringLiteral("Файл изменился после сравнения: %1. Повторите синхронизацию.").arg(path)); }
}

QString trashDirectory(const Shares &shares, const QString &v) {
    validatePath(v);
    for (const auto &s : shares) {
        if (s.alias == v.section('/', 0, 0)) {
            const QString root = s.directory ? s.path : QFileInfo(s.path).absolutePath();
            const QString parent = v.section('/', 1, -2);
            return root + "/.qtsync-trash" + (parent.isEmpty() ? QString() : '/' + parent);
        }
    }
    throw Error("Неизвестный ресурс для корзины");
}

void trash(const QString &path, const QString &expected, const QString &archiveDirectory) {
    checkExpected(path, expected);
    if (expected.isEmpty()) { return; }
    QFileInfo f(path);
    if (f.isDir()) {
        QDir().rmdir(path);
        return;
    }
    const QString dir = (archiveDirectory.isEmpty() ? f.absolutePath() + "/.qtsync-trash" : archiveDirectory) + '/' +
                        QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss-") + nonce();
    noLinks(dir);
    if (!QDir().mkpath(dir) || !QFile::rename(path, dir + '/' + f.fileName())) { throw Error(QStringLiteral("Не удалось перенести в корзину: %1").arg(path)); }
}

QString conflictPath(const QString &path) {
    return path + ".conflict-client-" + nonce();
}

void copyAtomic(const QString &from, const QString &to, const QString &expected) {
    noLinks(from);
    noLinks(to);
    checkExpected(to, {});
    QFile in(from);
    QSaveFile out(to);
    out.setDirectWriteFallback(false);
    if (!in.open(QIODevice::ReadOnly) || !QDir().mkpath(QFileInfo(to).absolutePath()) || !out.open(QIODevice::WriteOnly)) {
        throw Error("Не удалось сохранить конфликтную копию");
    }
    QCryptographicHash h(QCryptographicHash::Sha256);
    while (!in.atEnd()) {
        QByteArray b = in.read(256 * 1024);
        if (b.isEmpty() && in.error() != QFile::NoError) { throw Error(in.errorString()); }
        h.addData(b);
        if (out.write(b) != b.size()) { throw Error(out.errorString()); }
    }
    if (QString::fromLatin1(h.result().toHex()) != expected || !out.commit()) { throw Error("Конфликтная копия изменилась во время сохранения"); }
}

QString statePath(const QString &serverId, const QString &root) {
    const QByteArray key = QCryptographicHash::hash((serverId + '\n' + QDir(root).absolutePath()).toUtf8(), QCryptographicHash::Sha256).toHex();
    const QString custom = qEnvironmentVariable("QTSYNC_DATA_DIR");
    const QString savedDirectory = QCoreApplication::instance()->property("syncStateDirectory").toString();
    const QString directory = savedDirectory.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) : savedDirectory;
    return (custom.isEmpty() ? directory : custom) + "/state/" + key + ".json";
}

Manifest loadState(const QString &path) {
    QFile f(path);
    if (!f.exists()) { return {}; }
    if (!f.open(QIODevice::ReadOnly)) { throw Error("Не удалось прочитать историю синхронизации"); }
    QJsonParseError e;
    QJsonDocument d = QJsonDocument::fromJson(f.readAll(), &e);
    if (e.error != QJsonParseError::NoError || !d.isArray()) {
        throw Error("История синхронизации повреждена. Восстановите файл состояния из резервной копии.");
    }
    return entriesFromJson(d.array());
}

void saveState(const QString &path, const Manifest &m) {
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) { throw Error("Не удалось создать каталог состояния"); }
    QSaveFile f(path);
    f.setDirectWriteFallback(false);
    const QByteArray bytes = QJsonDocument(entriesJson(m)).toJson(QJsonDocument::Compact);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) { throw Error("Не удалось записать историю синхронизации"); }
}
}
