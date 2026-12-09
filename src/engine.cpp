#include <QNetworkInterface>
#include <QTcpServer>
#include <QTimer>

#include "engine.h"

using namespace Sync;

static QString hashExpected(const Entry &e) {
    return e.dir ? QStringLiteral("dir") : e.hash;
}

static QJsonObject command(const QString &type, const QString &p = {}) {
    return {{"type", type}, {"path", p}};
}

/*
 * Engine
 *
 * */

Engine::Engine(QObject *parent) : QObject(parent) {
    poll_ = new QTimer(this);
    poll_->setInterval(10000);
    watcher_ = new QFileSystemWatcher(this);
    debounce_ = new QTimer(this);
    debounce_->setSingleShot(true);
    debounce_->setInterval(700);
    clientTimeout_ = new QTimer(this);
    clientTimeout_->setSingleShot(true);
    clientTimeout_->setInterval(600000);
    bind();
    poll_->start();
}

void Engine::bind() {
    connect(clientTimeout_, &QTimer::timeout, this, [this] {
        failClient("Сервер не отвечает; подключение закрыто");
    });
    connect(poll_, &QTimer::timeout, this, &Engine::refresh);
    connect(debounce_, &QTimer::timeout, this, &Engine::refresh);
    connect(watcher_, &QFileSystemWatcher::fileChanged, this, [this] {
        invalidateComparison();
        debounce_->start();
    });
    connect(watcher_, &QFileSystemWatcher::directoryChanged, this, [this] {
        invalidateComparison();
        debounce_->start();
    });
}

Engine::~Engine() {
    disconnectClient();
    stopServer();
}

void Engine::startServer(const QString &address, const int port, const QString &pwd, const QStringList &paths, const QString &id) {
    try {
        stopServer();
        if (pwd.isEmpty()) { throw Error("Пароль сервера не должен быть пустым"); }
        exports_ = makeShares(paths);
        serverManifest_ = scan(exports_);
        serverDisplayBaseline_ = serverManifest_;
        QStringList pathsForId;
        for (const auto &s : exports_) {
            pathsForId.append(s.path);
        }
        pathsForId.sort();
        const QByteArray config = pathsForId.join('\n').toUtf8();
        serverId_ = id + '-' + QString::fromLatin1(QCryptographicHash::hash(config, QCryptographicHash::Sha256).toHex());
        serverPassword_ = pwd;
        QHostAddress host;
        if (address == "*" || address.isEmpty()) {
            host = QHostAddress::AnyIPv4;
        } else if (!host.setAddress(address)) {
            throw Error("Для сервера укажите локальный IP-адрес или 0.0.0.0");
        }
        server_ = new QTcpServer(this);
        connect(server_, &QTcpServer::newConnection, this, &Engine::accept);
        if (!server_->listen(host, quint16(port))) { throw Error(server_->errorString()); }
        Q_EMIT serverActive(true, server_->serverPort());
        watchPaths(exports_);
        updateServerInventory();
        Q_EMIT log(QStringLiteral("Сервер запущен: %1:%2").arg(host.toString()).arg(server_->serverPort()));
        QStringList addresses;
        for (const auto &ip : QNetworkInterface::allAddresses()) {
            if (ip.protocol() == QAbstractSocket::IPv4Protocol && !ip.isLoopback()) { addresses.append(ip.toString()); }
        }
        Q_EMIT log("IP для клиентов: " + addresses.join(", "));
    } catch (const std::exception &e) {
        stopServer();
        Q_EMIT error(QString::fromUtf8(e.what()));
    }
}

void Engine::stopServer() {
    owner_ = nullptr;
    const QList<QTcpSocket *> sockets = peers_.keys();
    for (QTcpSocket *s : sockets) {
        s->disconnect(this);
        s->abort();
        delete peers_.take(s);
        delete s;
    }
    if (server_) {
        server_->close();
        delete server_;
        server_ = nullptr;
        Q_EMIT serverActive(false, 0);
    }
    serverPassword_.clear();
}

void Engine::accept() {
    while (server_ && server_->hasPendingConnections()) {
        QTcpSocket *s = server_->nextPendingConnection();
        if (peers_.size() >= 16) {
            s->disconnectFromHost();
            s->deleteLater();
            continue;
        }
        Peer *p = new Peer(this);
        p->wire = new Wire(s, p);
        p->challenge = nonce();
        p->timeout = new QTimer(p);
        p->timeout->setSingleShot(true);
        p->timeout->start(30000);
        peers_.insert(s, p);
        connect(p->timeout, &QTimer::timeout, s, &QTcpSocket::abort);
        connect(p->wire, &Wire::message, this, [this, p](const QJsonObject &m) {
            serverMessage(p, m);
        });
        connect(p->wire, &Wire::failed, this, &Engine::log);
        connect(s, &QTcpSocket::disconnected, this, [this, s, p] {
            if (owner_ == p) { owner_ = nullptr; }
            peers_.remove(s);
            p->deleteLater();
            s->deleteLater();
        });
        p->wire->send({{"type", "challenge"}, {"version", 1}, {"nonce", p->challenge}});
    }
}

QJsonObject Engine::snapshot(const QString &type) {
    const Manifest current = scan(exports_);
    if (current != serverManifest_) {
        serverManifest_ = current;
        Q_EMIT changed("Изменились файлы на сервере");
        for (Peer *peer : peers_) {
            if (peer->authenticated) { peer->wire->send({{"type", "changed"}}); }
        }
    }
    updateServerInventory();
    return {{"type", type}, {"entries", entriesJson(serverManifest_)}, {"shares", sharesJson(exports_)}, {"id", serverId_}};
}

void Engine::serverMessage(Peer *peer, const QJsonObject &message) {
    try {
        const QString type = message["type"].toString();
        if (!peer->authenticated) {
            if (type != "auth" ||
                !secureEqual(message["proof"].toString().toLatin1(), hmac(serverPassword_.toUtf8(), ("QtSync/1:" + peer->challenge).toUtf8()))) {
                peer->wire->send({{"type", "error"}, {"message", "Неверный пароль"}});
                peer->wire->socket->disconnectFromHost();
                return;
            }
            peer->authenticated = true;
            peer->timeout->start(600000);
            peer->wire->send(
                    {{"type", "authenticated"}, {"proof", QString::fromLatin1(hmac(serverPassword_.toUtf8(), ("server:" + peer->challenge).toUtf8()))}});
            Q_EMIT log("Авторизован клиент " + peer->wire->socket->peerAddress().toString());
            return;
        }
        peer->timeout->start(600000);
        if (type == "manifest") {
            peer->wire->send(snapshot("manifest"));
            return;
        }
        if (type == "begin") {
            if (owner_) { throw Error("Сервер занят синхронизацией. Повторите позже."); }
            owner_ = peer;
            peer->wire->send(snapshot("snapshot"));
            return;
        }
        if (type == "cancel") {
            if (owner_ == peer) {
                peer->transfer.reset();
                owner_ = nullptr;
            }
            peer->wire->send({{"type", "cancelled"}});
            return;
        }
        if (owner_ != peer) { throw Error("Сначала начните сеанс синхронизации"); }
        if (type == "end") {
            if (peer->transfer) { throw Error("Передача файла ещё не завершена"); }
            QJsonObject done = snapshot("done");
            serverDisplayBaseline_ = serverManifest_;
            updateServerInventory();
            owner_ = nullptr;
            peer->wire->send(done);
            for (Peer *other : peers_) {
                if (other != peer && other->authenticated) { other->wire->send({{"type", "changed"}}); }
            }
            Q_EMIT log("Синхронизация клиента завершена");
            Q_EMIT changed("Файлы на сервере синхронизированы");
            return;
        }
        if (type == "ack") {
            if (!peer->transfer || !peer->transfer->input) { throw Error("Неожиданное подтверждение"); }
            sendBlock(peer->wire, peer->transfer);
            return;
        }
        if (type == "data" || type == "eof") {
            if (!peer->transfer || !peer->transfer->output) { throw Error("Неожиданные данные"); }
            if (type == "data") {
                receiveBlock(*peer->transfer, message);
                peer->wire->send({{"type", "ack"}});
            } else {
                commitReceive(*peer->transfer, message);
                Q_EMIT log("Получен " + peer->transfer->virtualPath);
                peer->transfer.reset();
                peer->wire->send({{"type", "ok"}});
            }
            return;
        }
        if (peer->transfer) { throw Error("Предыдущая передача ещё не завершена"); }
        const QString virtualPath = message["path"].toString(), physicalPath = resolve(exports_, virtualPath), expectedHash = message["expected"].toString();
        if (type == "mkdir") {
            checkExpected(physicalPath, expectedHash);
            if (!QDir().mkpath(physicalPath)) { throw Error("Не удалось создать каталог"); }
            peer->wire->send({{"type", "ok"}});
        } else if (type == "delete") {
            if (!virtualPath.contains('/')) { throw Error("Удаление корня ресурса запрещено"); }
            trash(physicalPath, expectedHash, trashDirectory(exports_, virtualPath));
            Q_EMIT log("Перемещён в корзину: " + virtualPath);
            peer->wire->send({{"type", "ok"}});
        } else if (type == "get") {
            checkExpected(physicalPath, expectedHash);
            if (expectedHash.isEmpty() || expectedHash == "dir") { throw Error("Файл отсутствует"); }
            peer->transfer.reset(new Transfer);
            Transfer &fileTransfer = *peer->transfer;
            fileTransfer.path = physicalPath;
            fileTransfer.virtualPath = virtualPath;
            fileTransfer.hash = expectedHash;
            fileTransfer.input.reset(new QFile(physicalPath));
            if (!fileTransfer.input->open(QIODevice::ReadOnly)) { throw Error(fileTransfer.input->errorString()); }
            fileTransfer.size = fileTransfer.input->size();
            peer->wire->send({{"type", "file"}, {"path", virtualPath}, {"size", QString::number(fileTransfer.size)}, {"hash", fileTransfer.hash}});
        } else if (type == "put") {
            beginReceive(peer->transfer, physicalPath, message, expectedHash);
            peer->transfer->virtualPath = virtualPath;
            peer->wire->send({{"type", "ack"}});
        } else {
            throw Error("Неизвестная команда");
        }
    } catch (const std::exception &exception) {
        peer->transfer.reset();
        if (owner_ == peer) { owner_ = nullptr; }
        const QString errorText = QString::fromUtf8(exception.what());
        peer->wire->send({{"type", "error"}, {"message", errorText}});
        Q_EMIT log(errorText);
    }
}

void Engine::sendBlock(Wire *wire, std::unique_ptr<Transfer> &fileTransfer) {
    Transfer &currentTransfer = *fileTransfer;
    const QByteArray block = currentTransfer.input->read(64 * 1024);
    if (block.isEmpty()) {
        if (currentTransfer.input->error() != QFile::NoError || currentTransfer.count != currentTransfer.size ||
            QString::fromLatin1(currentTransfer.digest.result().toHex()) != currentTransfer.hash) {
            throw Error("Исходный файл изменился во время передачи");
        }
        wire->send({{"type", "eof"}, {"hash", currentTransfer.hash}});
        fileTransfer.reset();
    } else {
        currentTransfer.count += block.size();
        currentTransfer.digest.addData(block);
        wire->send({{"type", "data"}, {"data", QString::fromLatin1(block.toBase64())}});
        if (wire == channel_) {
            transferred_ += block.size();
            Q_EMIT progress(transferred_, actionIndex_, actions_.size());
        }
    }
}

void Engine::beginReceive(std::unique_ptr<Transfer> &fileTransfer, const QString &physical, const QJsonObject &message, const QString &expectedHash) {
    checkExpected(physical, expectedHash);
    fileTransfer.reset(new Transfer);
    Transfer &currentTransfer = *fileTransfer;
    bool ok = false;
    currentTransfer.size = message["size"].toString().toLongLong(&ok);
    currentTransfer.hash = message["hash"].toString();
    currentTransfer.path = physical;
    currentTransfer.expected = expectedHash;
    if (!ok || currentTransfer.size < 0 || !QRegularExpression("^[0-9a-f]{64}$").match(currentTransfer.hash).hasMatch()) {
        throw Error("Некорректные параметры файла");
    }
    if (!QDir().mkpath(QFileInfo(physical).absolutePath())) { throw Error("Не удалось создать каталог назначения"); }
    currentTransfer.output.reset(new QSaveFile(physical));
    currentTransfer.output->setDirectWriteFallback(false);
    if (!currentTransfer.output->open(QIODevice::WriteOnly)) { throw Error(currentTransfer.output->errorString()); }
}

void Engine::receiveBlock(Transfer &fileTransfer, const QJsonObject &message) {
    const QByteArray encoded = message["data"].toString().toLatin1();
    if (encoded.size() > 90000) { throw Error("Слишком большой блок файла"); }
    const QByteArray block = QByteArray::fromBase64(encoded, QByteArray::AbortOnBase64DecodingErrors);
    if (block.isEmpty() || block.size() > 64 * 1024 || block.size() > fileTransfer.size - fileTransfer.count) { throw Error("Некорректный блок файла"); }
    if (fileTransfer.output->write(block) != block.size()) { throw Error(fileTransfer.output->errorString()); }
    fileTransfer.digest.addData(block);
    fileTransfer.count += block.size();
}

void Engine::commitReceive(Transfer &fileTransfer, const QJsonObject &message) {
    if (fileTransfer.count != fileTransfer.size || message["hash"].toString() != fileTransfer.hash ||
        QString::fromLatin1(fileTransfer.digest.result().toHex()) != fileTransfer.hash) {
        throw Error("Контрольная сумма полученного файла не совпала");
    }
    checkExpected(fileTransfer.path, fileTransfer.expected);
    if (!fileTransfer.output->commit()) { throw Error(fileTransfer.output->errorString()); }
}

void Engine::connectClient(const QString &host, const int port, const QString &pwd, const QString &root) {
    try {
        disconnectClient();
        if (root.trimmed().isEmpty()) { throw Error("Укажите каталог клиента"); }
        destination_ = QDir(root).absolutePath();
        if (!QDir().mkpath(destination_)) { throw Error("Не удалось открыть каталог клиента"); }
        password_ = pwd;
        client_ = new QTcpSocket(this);
        channel_ = new Wire(client_, this);
        connect(channel_, &Wire::message, this, &Engine::clientMessage);
        connect(channel_, &Wire::failed, this, &Engine::failClient);
        connect(client_, &QTcpSocket::disconnected, this, [this] {
            const bool interrupted = syncing_;
            authorized_ = false;
            invalidateComparison();
            syncing_ = false;
            awaitingConfirmation_ = false;
            refreshPending_ = false;
            transfer_.reset();
            clientTimeout_->stop();
            Q_EMIT clientActive(false);
            Q_EMIT status("Нет подключения");
            if (interrupted) {
                Q_EMIT error("Соединение прервано. Завершённые файлы сохранены; повторите синхронизацию.");
                Q_EMIT syncFinished(false);
            }
        });
        connect(client_, QOverload<QAbstractSocket::SocketError>::of(&QTcpSocket::errorOccurred), this, [this](QAbstractSocket::SocketError) {
            if (client_) { failClient(client_->errorString()); }
        });
        clientTimeout_->start(30000);
        Q_EMIT clientConnecting();
        Q_EMIT status("Подключение…");
        client_->connectToHost(host, quint16(port));
    } catch (const std::exception &e) { failClient(QString::fromUtf8(e.what())); }
}

void Engine::disconnectClient() {
    authorized_ = false;
    hasChanges_ = false;
    invalidateComparison();
    syncing_ = false;
    awaitingConfirmation_ = false;
    refreshPending_ = false;
    finishing_ = false;
    transfer_.reset();
    clientTimeout_->stop();
    if (client_) {
        client_->disconnect(this);
        client_->abort();
        delete channel_;
        channel_ = nullptr;
        delete client_;
        client_ = nullptr;
    }
    Q_EMIT clientActive(false);
}

void Engine::failClient(const QString &s) {
    const bool active = syncing_;
    disconnectClient();
    Q_EMIT error(s);
    Q_EMIT status("Ошибка подключения/синхронизации");
    if (active) { Q_EMIT syncFinished(false); }
}

void Engine::clientMessage(const QJsonObject &message) {
    try {
        const QString type = message["type"].toString();
        clientTimeout_->start(600000);
        if (type == "error") { throw Error(message["message"].toString()); }
        if (type == "challenge") {
            if (message["version"].toInt() != 1 || authorized_) { throw Error("Несовместимая версия протокола"); }
            const QString challenge = message["nonce"].toString();
            client_->setProperty("challenge", challenge);
            channel_->send({{"type", "auth"}, {"proof", QString::fromLatin1(hmac(password_.toUtf8(), ("QtSync/1:" + challenge).toUtf8()))}});
            return;
        }
        if (type == "authenticated") {
            if (!secureEqual(message["proof"].toString().toLatin1(),
                             hmac(password_.toUtf8(), ("server:" + client_->property("challenge").toString()).toUtf8()))) {
                throw Error("Сервер не подтвердил пароль");
            }
            authorized_ = true;
            Q_EMIT clientActive(true);
            Q_EMIT status("Авторизация успешна");
            refreshPending_ = true;
            channel_->send(command("manifest"));
            return;
        }
        if (!authorized_) { throw Error("Авторизация не выполнена"); }
        if (type == "changed") {
            invalidateComparison();
            if (!syncing_ && !refreshPending_) {
                refreshPending_ = true;
                channel_->send(command("manifest"));
            }
            return;
        }
        if (type == "manifest" || type == "snapshot" || type == "done") {
            invalidateComparison();
            remoteShares_ = sharesFromJson(message["shares"].toArray());
            localShares_ = clientShares(remoteShares_, destination_);
            const Manifest currentRemote = entriesFromJson(message["entries"].toArray());
            if (!remoteManifest_.isEmpty() && remoteManifest_ != currentRemote && !syncing_) {
                Q_EMIT changed("Изменились файлы на сервере");
            }
            remoteManifest_ = currentRemote;
            for (const auto &k : remoteManifest_.keys()) {
                resolve(localShares_, k);
            }
            localManifest_ = scan(localShares_);
            historyFile_ = statePath(message["id"].toString(), destination_);
            baseline_ = loadState(historyFile_);
            refreshPending_ = false;
            if (type == "done") {
                // Save only after exact agreement; never record a failed or partial sync.
                if (localManifest_ != remoteManifest_) { throw Error("Во время синхронизации появились новые изменения. Повторите операцию."); }
                saveState(historyFile_, localManifest_);
                baseline_ = localManifest_;
                syncing_ = false;
                finishing_ = false;
                actions_.clear();
                updateInventory();
                comparisonReady_ = true;
                updateSyncReadiness();
                Q_EMIT status("Синхронизировано");
                Q_EMIT log(QStringLiteral("Синхронизация завершена. Передано байт: %1").arg(transferred_));
                Q_EMIT syncFinished(true);
                return;
            }
            updateInventory();
            if (type == "manifest") {
                plan(localManifest_, remoteManifest_, baseline_);
                comparisonReady_ = true;
                updateSyncReadiness();
            }
            if (type == "snapshot") {
                if (!syncing_) { throw Error("Неожиданный ответ сервера"); }
                const Plan syncPlan = plan(localManifest_, remoteManifest_, baseline_);
                actions_ = syncPlan.actions;
                actionIndex_ = 0;
                transferred_ = 0;
                Q_EMIT progress(0, 0, actions_.size());
                if (!syncPlan.deletions.isEmpty()) {
                    awaitingConfirmation_ = true;
                    Q_EMIT status("Ожидается подтверждение удалений");
                    Q_EMIT deletionsRequired(syncPlan.deletions);
                } else {
                    nextAction();
                }
            }
            return;
        }
        if (type == "cancelled") {
            syncing_ = false;
            awaitingConfirmation_ = false;
            actions_.clear();
            Q_EMIT status("Синхронизация отменена; файлы не изменены");
            Q_EMIT syncFinished(false);
            invalidateComparison();
            refresh();
            return;
        }
        if (!syncing_ || awaitingConfirmation_ || finishing_ || actionIndex_ >= actions_.size()) { throw Error("Неожиданное сообщение протокола"); }
        const Action action = actions_[actionIndex_];
        if (type == "file") {
            if (action.kind != Kind::Download || transfer_ || message["path"].toString() != action.path || message["hash"].toString() != action.remote.hash) {
                throw Error("Неожиданный файл");
            }
            beginReceive(transfer_, resolve(localShares_, action.path), message, action.local.hash);
            channel_->send({{"type", "ack"}});
        } else if (type == "data") {
            if (!transfer_ || !transfer_->output) { throw Error("Неожиданный блок"); }
            receiveBlock(*transfer_, message);
            transferred_ += QByteArray::fromBase64(message["data"].toString().toLatin1()).size();
            Q_EMIT progress(transferred_, actionIndex_, actions_.size());
            channel_->send({{"type", "ack"}});
        } else if (type == "eof") {
            if (!transfer_ || !transfer_->output) { throw Error("Неожиданный конец файла"); }
            commitReceive(*transfer_, message);
            transfer_.reset();
            completeAction();
        } else if (type == "ack") {
            if (!transfer_ || !transfer_->input) { throw Error("Неожиданное подтверждение блока"); }
            sendBlock(channel_, transfer_);
        } else if (type == "ok") {
            if (transfer_) { throw Error("Незавершённая передача"); }
            completeAction();
        } else {
            throw Error("Неизвестный ответ сервера");
        }
    } catch (const std::exception &exception) { failClient(QString::fromUtf8(exception.what())); }
}

void Engine::synchronize() {
    if (!syncReady_) {
        Q_EMIT status("Дождитесь готовности к синхронизации");
        Q_EMIT syncFinished(false);
        updateSyncReadiness();
        return;
    }
    syncing_ = true;
    invalidateComparison();
    finishing_ = false;
    Q_EMIT status("Сравнение файлов…");
    channel_->send(command("begin"));
}

void Engine::confirmDeletions(const bool proceed) {
    if (!syncing_ || !awaitingConfirmation_) { return; }
    awaitingConfirmation_ = false;
    if (!proceed) {
        actions_.clear();
        channel_->send(command("cancel"));
    } else {
        try {
            nextAction();
        } catch (const std::exception &e) { failClient(QString::fromUtf8(e.what())); }
    }
}

void Engine::nextAction() {
    if (!syncing_) { return; }
    if (actionIndex_ >= actions_.size()) {
        finishing_ = true;
        channel_->send(command("end"));
        return;
    }
    Action a = actions_[actionIndex_];
    const QString local = resolve(localShares_, a.path);
    Q_EMIT status(QStringLiteral("%1 / %2: %3").arg(actionIndex_ + 1).arg(actions_.size()).arg(a.path));
    if (a.kind == Kind::Conflict) {
        checkExpected(local, a.local.hash);
        const QString backup = conflictPath(a.path);
        copyAtomic(local, resolve(localShares_, backup), a.local.hash);
        // Preserve and upload client's version first, then download canonical server version.
        actions_[actionIndex_] = {Kind::Upload, backup, a.local, {}};
        actions_.insert(actionIndex_ + 1, {Kind::Download, a.path, a.local, a.remote});
        Q_EMIT log("Конфликт: обе версии сохраняются; копия клиента: " + backup);
        QTimer::singleShot(0, this, [this] {
            try {
                nextAction();
            } catch (const std::exception &e) { failClient(QString::fromUtf8(e.what())); }
        });
        return;
    }
    if (a.kind == Kind::MkLocal) {
        checkExpected(local, {});
        if (!QDir().mkpath(local)) { throw Error("Не удалось создать локальный каталог"); }
        completeAction();
    } else if (a.kind == Kind::DeleteLocal) {
        trash(local, hashExpected(a.local), trashDirectory(localShares_, a.path));
        Q_EMIT log("Перемещён в корзину клиента: " + a.path);
        completeAction();
    } else if (a.kind == Kind::Download) {
        checkExpected(local, a.local.hash);
        QJsonObject m = command("get", a.path);
        m["expected"] = a.remote.hash;
        channel_->send(m);
    } else if (a.kind == Kind::Upload) {
        checkExpected(local, a.local.hash);
        transfer_.reset(new Transfer);
        Transfer &t = *transfer_;
        t.path = local;
        t.hash = a.local.hash;
        t.input.reset(new QFile(local));
        if (!t.input->open(QIODevice::ReadOnly)) { throw Error(t.input->errorString()); }
        t.size = t.input->size();
        QJsonObject m = command("put", a.path);
        m["size"] = QString::number(t.size);
        m["hash"] = t.hash;
        m["expected"] = a.remote.hash;
        channel_->send(m);
    } else {
        QJsonObject m = command(a.kind == Kind::MkRemote ? "mkdir" : "delete", a.path);
        m["expected"] = a.kind == Kind::MkRemote ? QString() : hashExpected(a.remote);
        channel_->send(m);
    }
}

void Engine::completeAction() {
    ++actionIndex_;
    Q_EMIT progress(transferred_, actionIndex_, actions_.size());
    QTimer::singleShot(0, this, [this] {
        try {
            nextAction();
        } catch (const std::exception &e) { failClient(QString::fromUtf8(e.what())); }
    });
}

void Engine::watchPaths(const Shares &shares) {
    QStringList paths;
    for (const auto &s : shares) {
        paths.append(QFileInfo(s.path).absolutePath());
        if (QFileInfo::exists(s.path)) { paths.append(s.path); }
        if (s.directory && QFileInfo(s.path).isDir()) {
            QDirIterator it(s.path, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
            while (it.hasNext() && paths.size() < 2048) {
                QString p = it.next();
                if (!p.contains("/.qtsync-") && !QFileInfo(p).isSymLink()) { paths.append(p); }
            }
        }
    }
    paths.removeDuplicates();
    QStringList old = watcher_->files() + watcher_->directories();
    QStringList remove, add;
    for (const auto &p : old) {
        if (!paths.contains(p)) { remove.append(p); }
    }
    for (const auto &p : paths) {
        if (!old.contains(p) && QFileInfo::exists(p)) { add.append(p); }
    }
    if (!remove.isEmpty()) { watcher_->removePaths(remove); }
    if (!add.isEmpty()) {
        watcher_->addPaths(add); // Periodic full checks cover watcher limits and atomic replacements.
    }
}

void Engine::refresh() {
    try {
        if (server_ && !owner_) {
            const Manifest m = scan(exports_);
            if (m != serverManifest_) {
                serverManifest_ = m;
                updateServerInventory();
                Q_EMIT changed("Изменились файлы на сервере");
                Q_EMIT log("Обнаружены изменения на сервере");
                for (Peer *p : peers_) {
                    if (p->authenticated) { p->wire->send({{"type", "changed"}}); }
                }
            }
            watchPaths(exports_);
        }
        if (authorized_ && !syncing_ && !refreshPending_) {
            invalidateComparison();
            Manifest m = scan(localShares_);
            if (m != localManifest_) {
                localManifest_ = m;
                Q_EMIT changed("Изменились файлы клиента");
                updateInventory();
            }
            watchPaths(localShares_);
            refreshPending_ = true;
            channel_->send(command("manifest"));
        }
    } catch (const std::exception &e) {
        invalidateComparison();
        Q_EMIT error(QString::fromUtf8(e.what()));
    }
}

void Engine::updateInventory() {
    QVariantList list;
    QSet<QString> keys;
    for (const auto &k : localManifest_.keys()) {
        keys.insert(k);
    }
    for (const auto &k : remoteManifest_.keys()) {
        keys.insert(k);
    }
    for (const QString &path : baseline_.keys()) {
        keys.insert(path);
    }
    QStringList sorted = keys.values();
    sorted.sort();
    bool dirty = false;
    for (const auto &k : sorted) {
        Entry l = localManifest_.value(k), r = remoteManifest_.value(k);
        const Entry displayEntry = localManifest_.contains(k) ? l : (remoteManifest_.contains(k) ? r : baseline_.value(k));
        const bool same = localManifest_.contains(k) && remoteManifest_.contains(k) && l == r;
        dirty |= !same;
        QString state = same ? QStringLiteral("Совпадает") : QStringLiteral("Изменён / новый");
        if (!same && baseline_.contains(k) && (!localManifest_.contains(k) || !remoteManifest_.contains(k))) { state = "Удалён — требуется подтверждение"; }
        list.append(QVariantMap{{"path", k},
                                {"dir", displayEntry.dir},
                                {"size", displayEntry.size},
                                {"state", state},
                                {"same", same}});
    }
    hasChanges_ = dirty;
    Q_EMIT inventory(list, dirty);
}

void Engine::updateServerInventory() {
    QVariantList list;
    QSet<QString> paths;
    for (const QString &path : serverManifest_.keys()) { paths.insert(path); }
    for (const QString &path : serverDisplayBaseline_.keys()) { paths.insert(path); }
    QStringList sorted = paths.values();
    sorted.sort();

    for (const QString &path : sorted) {
        const bool exists = serverManifest_.contains(path);
        const bool existed = serverDisplayBaseline_.contains(path);
        const Entry entry = exists ? serverManifest_.value(path) : serverDisplayBaseline_.value(path);
        const bool same = exists && existed && entry == serverDisplayBaseline_.value(path);
        const QString state = !exists ? QStringLiteral("Удалён на сервере")
                                     : (same ? QStringLiteral("Доступен клиентам") : QStringLiteral("Изменён / новый на сервере"));
        list.append(QVariantMap{{"path", path}, {"dir", entry.dir}, {"size", entry.size}, {"state", state}, {"same", same}});
    }

    Q_EMIT serverInventory(list);
}

void Engine::invalidateComparison() {
    comparisonReady_ = false;
    updateSyncReadiness();
}

void Engine::updateSyncReadiness() {
    const bool ready = authorized_ && client_ && client_->state() == QAbstractSocket::ConnectedState && comparisonReady_ && hasChanges_ &&
                       !syncing_ && !refreshPending_ && !awaitingConfirmation_ && !finishing_;
    syncReady_ = ready;
    Q_EMIT syncReadyChanged(ready);
}
