#include "protocol.h"

#include <QJsonDocument>
#include <QtEndian>

namespace pixovue::ipc {

QByteArray encodeFrame(const QJsonObject &message) {
    const QByteArray payload = QJsonDocument(message).toJson(QJsonDocument::Compact);
    if (payload.isEmpty() || static_cast<quint64>(payload.size()) > kMaxFrameBytes)
        return {};

    QByteArray frame(4, '\0');
    qToBigEndian<quint32>(static_cast<quint32>(payload.size()),
                          reinterpret_cast<uchar *>(frame.data()));
    frame.append(payload);
    return frame;
}

bool FrameDecoder::append(const QByteArray &bytes) {
    if (!error_.isEmpty())
        return false;
    if (static_cast<quint64>(buffered_.size()) + static_cast<quint64>(bytes.size()) >
        static_cast<quint64>(kMaxFrameBytes) + 4u) {
        error_ = QStringLiteral("buffer_limit_exceeded");
        return false;
    }
    buffered_.append(bytes);

    while (buffered_.size() >= 4) {
        const auto *data = reinterpret_cast<const uchar *>(buffered_.constData());
        const quint32 length = qFromBigEndian<quint32>(data);
        if (length == 0 || length > kMaxFrameBytes) {
            error_ = QStringLiteral("invalid_frame_length");
            return false;
        }
        if (static_cast<quint64>(buffered_.size()) < 4u + length)
            break;

        const QByteArray payload = buffered_.mid(4, static_cast<qsizetype>(length));
        QJsonParseError parseError{};
        const QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
            error_ = QStringLiteral("invalid_json_frame");
            return false;
        }
        frames_.append(document.object());
        buffered_.remove(0, static_cast<qsizetype>(4u + length));
    }
    return true;
}

QVector<QJsonObject> FrameDecoder::takeFrames() {
    QVector<QJsonObject> result;
    result.swap(frames_);
    return result;
}

void FrameDecoder::reset() {
    buffered_.clear();
    frames_.clear();
    error_.clear();
}

QJsonObject makeSnapshot(const QString &generation, quint64 revision,
                         const QJsonObject &state) {
    return {{QStringLiteral("type"), QStringLiteral("snapshot")},
            {QStringLiteral("v"), kVersion},
            {QStringLiteral("generation"), generation},
            {QStringLiteral("revision"), static_cast<double>(revision)},
            {QStringLiteral("state"), state}};
}

} // namespace pixovue::ipc
