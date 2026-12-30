#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace pixovue::ipc {

inline constexpr int kVersion = 1;
inline constexpr quint32 kMaxFrameBytes = 1024u * 1024u;

QByteArray encodeFrame(const QJsonObject &message);

class FrameDecoder {
public:
    bool append(const QByteArray &bytes);
    QVector<QJsonObject> takeFrames();
    QString errorString() const { return error_; }
    void reset();

private:
    QByteArray buffered_;
    QVector<QJsonObject> frames_;
    QString error_;
};

QJsonObject makeSnapshot(const QString &generation, quint64 revision,
                         const QJsonObject &state);

} // namespace pixovue::ipc
