#pragma once

#include "../ipc/protocol.h"

#include <QHash>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <memory>
#include <QJsonObject>
#include <QObject>
#include <QSqlDatabase>
#include <QStringList>
#include <QTimer>
#include <QVector>

namespace pixovue::disaster { class Ledger; }

namespace pixovue::core {

class Service final : public QObject {
    Q_OBJECT
public:
    explicit Service(QString socketPath, QString databasePath,
                     bool fixtureOnly = true, QVector<quint32> allowedUids = {},
                     QObject *parent = nullptr);
    ~Service() override;
    bool start(QString *error = nullptr);
    bool loadWeatherFixture(const QJsonObject &fixture, QString *error = nullptr);
    bool ingestWeather(const QJsonObject &envelope, QString *error = nullptr);
    void setSceneModel(const QString &sceneId, QJsonObject model);
    void setNetworkStatus(const QString &status);
    QJsonObject snapshotState() const { return state_; }
    QString generation() const { return generation_; }
    quint64 revision() const { return revision_; }

signals:
    void sceneSelected(const QString &sceneId);

private slots:
    void acceptConnections();
    void readClient();
    void closeClient();
    void tickClock();

private:
    struct Client {
        ipc::FrameDecoder decoder;
        QString role;
        bool welcomed = false;
    };
    bool initializeDatabase(QString *error);
    bool processMessage(QLocalSocket *socket, Client &client,
                        const QJsonObject &message);
    bool checkPeer(QLocalSocket *socket) const;
    void sendMessage(QLocalSocket *socket, const QJsonObject &message);
    void publishState();
    void persistState();
    bool replayDisaster(const QJsonObject& fixture, QString* error);
    QJsonObject normalizedWeather(const QJsonObject &fixture,
                                  QString *error) const;

    QString socketPath_;
    QString databasePath_;
    bool fixtureOnly_;
    QVector<quint32> allowedUids_;
    QString generation_;
    quint64 revision_ = 0;
    QJsonObject state_;
    QLocalServer server_;
    std::unique_ptr<QLockFile> socketLock_;
    std::unique_ptr<disaster::Ledger> fixtureLedger_;
    QHash<QLocalSocket *, Client> clients_;
    QSqlDatabase database_;
    QTimer clockTimer_;
};

} // namespace pixovue::core
