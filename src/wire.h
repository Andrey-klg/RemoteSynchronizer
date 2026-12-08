#ifndef QTSYNC_WIRE_H
#define QTSYNC_WIRE_H

#include <QtCore>
#include <QtNetwork>

// Four-byte network-order length + compact UTF-8 JSON. Files travel in 64 KiB chunks.
/*
 * Wire
 *
 * */

class Wire : public QObject {
    Q_OBJECT

public:
    explicit Wire(QTcpSocket *socket, QObject *parent = nullptr);
    void send(const QJsonObject &message);
    QTcpSocket *socket;
signals:
    void message(const QJsonObject &message);
    void failed(const QString &reason);

private:
    void read();

private:
    QByteArray buffer_;
};

#endif // QTSYNC_WIRE_H
