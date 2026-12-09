#ifndef QTSYNC_ENGINE_H
#define QTSYNC_ENGINE_H

#include <memory>

#include "core.h"
#include "wire.h"

struct Transfer {
    QString path;
    QString virtualPath;
    QString hash;
    QString expected;
    qint64 size = 0;
    qint64 count = 0;
    std::unique_ptr<QFile> input;
    std::unique_ptr<QSaveFile> output;
    QCryptographicHash digest{QCryptographicHash::Sha256};
};

struct Peer : QObject {
    explicit Peer(QObject *parent) : QObject(parent) {}

    Wire *wire = nullptr;
    QTimer *timeout = nullptr;
    QString challenge;
    bool authenticated = false;
    std::unique_ptr<Transfer> transfer;
};

// Created in a dedicated QThread: scans, hashing and disk I/O do not block the GUI.
/*
 * Engine
 *
 * */

class Engine : public QObject {
    Q_OBJECT

public:
    explicit Engine(QObject *parent = nullptr);
    ~Engine() override;

public slots:
    void startServer(const QString &address, const int port, const QString &password, const QStringList &paths, const QString &id);
    void stopServer();
    void connectClient(const QString &host, const int port, const QString &password, const QString &destination);
    void disconnectClient();
    void synchronize();
    void confirmDeletions(const bool proceed);

signals:
    void log(const QString &message);
    void error(const QString &message);
    void serverActive(bool active, int port);
    void clientActive(bool active);
    void clientConnecting();
    void inventory(const QVariantList &entries, bool dirty);
    void serverInventory(const QVariantList &entries);
    void status(const QString &message);
    void syncFinished(bool success);
    void progress(qint64 bytes, int completed, int total);
    void deletionsRequired(const QStringList &paths);
    void changed(const QString &message);
    void syncReadyChanged(bool ready);

private:
    void bind();
    void accept();
    void serverMessage(Peer *peer, const QJsonObject &message);
    void clientMessage(const QJsonObject &message);
    QJsonObject snapshot(const QString &type);
    void sendBlock(Wire *wire, std::unique_ptr<Transfer> &fileTransfer);
    void beginReceive(std::unique_ptr<Transfer> &fileTransfer, const QString &physical, const QJsonObject &message, const QString &expected);
    void receiveBlock(Transfer &fileTransfer, const QJsonObject &message);
    void commitReceive(Transfer &fileTransfer, const QJsonObject &message);
    void nextAction();
    void completeAction();
    void failClient(const QString &message);
    void refresh();
    void updateInventory();
    void watchPaths(const Sync::Shares &shares);
    void updateServerInventory();
    void invalidateComparison();
    void updateSyncReadiness();

private:
    QTcpServer *server_ = nullptr;
    QHash<QTcpSocket *, Peer *> peers_;
    Peer *owner_ = nullptr;
    Sync::Shares exports_;
    Sync::Manifest serverManifest_;
    Sync::Manifest serverDisplayBaseline_;
    QString serverPassword_;
    QString serverId_;

    QTimer *poll_;
    QFileSystemWatcher *watcher_;
    QTimer *debounce_;

    QTcpSocket *client_ = nullptr;
    Wire *channel_ = nullptr;
    QTimer *clientTimeout_;

    bool authorized_ = false;
    bool syncing_ = false;
    bool awaitingConfirmation_ = false;
    bool refreshPending_ = false;
    bool finishing_ = false;
    bool comparisonReady_ = false;
    bool hasChanges_ = false;
    bool syncReady_ = false;

    QString password_;
    QString destination_;
    QString historyFile_;

    Sync::Shares remoteShares_;
    Sync::Shares localShares_;
    Sync::Manifest localManifest_;
    Sync::Manifest remoteManifest_;
    Sync::Manifest baseline_;

    QList<Sync::Action> actions_;
    int actionIndex_ = 0;
    qint64 transferred_ = 0;
    std::unique_ptr<Transfer> transfer_;
};

#endif // QTSYNC_ENGINE_H
