#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QVariantMap>

class SmartRotation : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString reason READ reason NOTIFY reasonChanged)
public:
    SmartRotation() { timer_.start(); }
    Q_INVOKABLE QString next(const QVariantList &rotation, const QString &current, const QVariantMap &snapshot);
    QString reason() const { return reason_; }
    QString choose(const QVariantList &, const QString &, const QVariantMap &, qint64 nowMs);
signals:
    void reasonChanged();
private:
    QElapsedTimer timer_;
    QHash<QString, qint64> shown_, priority_;
    QHash<QString, QString> evidence_;
    QString reason_;
    int streak_ = 0;
};
