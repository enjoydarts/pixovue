#pragma once

#include <QDateTime>
#include <QObject>
#include <QString>
#include <QTimeZone>
#include <QVariantMap>

class ThemeController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap colors READ colors NOTIFY changed)
    Q_PROPERTY(QString mode READ mode NOTIFY changed)
    Q_PROPERTY(QVariantMap interval READ interval NOTIFY changed)
    Q_PROPERTY(QString method READ method NOTIFY changed)
    Q_PROPERTY(QString lightStart READ lightStart NOTIFY changed)
    Q_PROPERTY(QString darkStart READ darkStart NOTIFY changed)
    Q_PROPERTY(QString effective READ effective NOTIFY changed)
    Q_PROPERTY(QString reason READ reason NOTIFY changed)
    Q_PROPERTY(QString nextChange READ nextChange NOTIFY changed)
    Q_PROPERTY(QString zone READ zone NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    explicit ThemeController(bool persist, QObject *parent = nullptr);
    QVariantMap colors() const;
    QVariantMap interval() const;
    QString mode() const;
    QString method() const;
    QString lightStart() const;
    QString darkStart() const;
    QString effective() const;
    QString reason() const;
    QString nextChange() const;
    QString zone() const;
    QString error() const;

    void updateContext(const QDateTime &time, bool trusted, const QTimeZone &zone,
                       const QDateTime &sunrise, const QDateTime &sunset,
                       bool quietNight, bool majorAlert);
    Q_INVOKABLE bool preview(const QString &mode, const QString &method,
                             const QString &lightStart, const QString &darkStart);
    Q_INVOKABLE bool save();
    Q_INVOKABLE void discard();

signals:
    void changed();

private:
    struct Preference {
        QString mode = QStringLiteral("dark");
        QString method = QStringLiteral("solar");
        QTime light{7, 0};
        QTime dark{19, 0};
    };
    void resolve();
    void load();

    bool persist_;
    bool trusted_ = false;
    bool quietNight_ = false;
    bool majorAlert_ = false;
    QDateTime time_, sunrise_, sunset_, next_;
    QTimeZone zone_ = QTimeZone::systemTimeZone();
    Preference saved_, draft_;
    bool baseLight_ = false;
    bool actualLight_ = false;
    QString reason_, error_;
};
