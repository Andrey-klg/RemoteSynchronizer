#include <QtEndian>

#include "wire.h"

/*
 * Wire
 *
 * */

Wire::Wire(QTcpSocket *connection, QObject *parent) : QObject(parent), socket(connection) {
    socket->setReadBufferSize(20 * 1024 * 1024);
    connect(connection, &QTcpSocket::readyRead, this, &Wire::read);
}

void Wire::send(const QJsonObject &o) {
    const QByteArray data = QJsonDocument(o).toJson(QJsonDocument::Compact);
    if (data.size() > 16 * 1024 * 1024 || socket->bytesToWrite() > 20 * 1024 * 1024) {
        socket->abort();
        Q_EMIT failed("Превышен размер сетевого сообщения");
        return;
    }
    char length[4];
    qToBigEndian<quint32>(quint32(data.size()), reinterpret_cast<uchar *>(length));
    socket->write(length, 4);
    socket->write(data);
}

void Wire::read() {
    buffer_.append(socket->readAll());
    while (buffer_.size() >= 4) {
        const quint32 n = qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(buffer_.constData()));
        if (n == 0 || n > 16 * 1024 * 1024) {
            socket->abort();
            Q_EMIT failed("Некорректная длина сообщения");
            return;
        }
        if (buffer_.size() < qint64(n) + 4) { return; }
        QJsonParseError e;
        const QJsonDocument doc = QJsonDocument::fromJson(buffer_.mid(4, int(n)), &e);
        buffer_.remove(0, int(n) + 4);
        if (e.error != QJsonParseError::NoError || !doc.isObject()) {
            socket->abort();
            Q_EMIT failed("Некорректный JSON");
            return;
        }
        QPointer<Wire> alive(this);
        Q_EMIT message(doc.object());
        // A message handler may close the connection and destroy this Wire.
        if (!alive) { return; }
        if (socket->state() == QAbstractSocket::UnconnectedState) {
            buffer_.clear();
            return;
        }
    }
}
