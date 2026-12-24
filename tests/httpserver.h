// Answers each path with a fixed response, for the tests of downloads
#pragma once

#include <QMap>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>

class HttpServer : public QTcpServer
{
public:
    HttpServer()
    {
        listen(QHostAddress::LocalHost);
        connect(this, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *socket = nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                const QByteArray request = socket->readAll();
                requests.append(request);
                const QByteArray path = request.split(' ').value(1);
                if (!answers.contains(path)) {
                    return; // never answers
                }
                socket->write(answers[path]);
                socket->disconnectFromHost();
            });
        });
    }

    QUrl url(const QString &path) const { return QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(serverPort()).arg(path)); }

    void answer(const QByteArray &path, const QByteArray &body, const QByteArray &status = "200 OK", const QByteArray &headers = {})
    {
        answers[path] = "HTTP/1.1 " + status + "\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n" + headers + "\r\n" + body;
    }

    QMap<QByteArray, QByteArray> answers;
    QList<QByteArray> requests;
};
