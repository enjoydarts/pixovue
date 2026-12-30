#pragma once

#include "../ipc/protocol.h"

#include <QElapsedTimer>
#include <QHash>
#include <QPointer>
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
    void dispatchAlert(QJsonObject message);
    void cancelAlert(const QString &key);
    QJsonObject snapshotState() const { return state_; }
    QString databasePath() const { return databasePath_; }
    QString generation() const { return generation_; }
    quint64 revision() const { return revision_; }

signals:
    void settingsChanged(const QJsonObject &settings);
    void alertAvailable(bool available);
    void alertMuted(const QString &eventKey);
    void alertStatus(const QJsonObject &status);
    void spaceWeatherReceived(const QJsonObject &snapshot);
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
        QElapsedTimer window;
        int messages = 0;
    };
    bool initializeDatabase(QString *error);
    bool processMessage(QLocalSocket *socket, Client &client,
                        const QJsonObject &message);
    bool checkPeer(QLocalSocket *socket) const;
    void sendMessage(QLocalSocket *socket, const QJsonObject &message);
    void publishState();
    void persistState();
    QJsonObject stateFor(const QString &role) const;
    void updatePeers();
    bool storeSettings(const QJsonObject &settings);
    void updateDisplay();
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
    QPointer<QLocalSocket> alert_;
    QSqlDatabase database_;
    QTimer clockTimer_;
};

} // namespace pixovue::core
