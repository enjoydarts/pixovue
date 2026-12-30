#pragma once
#include <QObject>
#include <QProcess>
#include <QVariantMap>

class Operations final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString result READ result NOTIFY changed)
    Q_PROPERTY(QVariantMap facts READ facts NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
public:
    explicit Operations(bool enabled);
    Q_INVOKABLE void run(const QString &action);
    QString result() const { return result_; }
    bool busy() const { return process_.state() != QProcess::NotRunning; }
    QVariantMap facts() const { return facts_; }
signals:
    void changed();
private:
    QProcess process_;
    bool enabled_;
    QString action_, result_, file_;
    QVariantMap facts_;
};
