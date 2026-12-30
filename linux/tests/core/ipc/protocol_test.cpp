#include "ipc/protocol.h"

#include <QtTest>

class ProtocolTest final : public QObject {
    Q_OBJECT
private slots:
    void roundTripsSplitAndCoalescedFrames() {
        const QJsonObject first{{QStringLiteral("type"), QStringLiteral("hello")},
                                {QStringLiteral("v"), pixovue::ipc::kVersion}};
        const QJsonObject second{{QStringLiteral("type"), QStringLiteral("snapshot")},
                                 {QStringLiteral("revision"), 7}};
        const QByteArray one = pixovue::ipc::encodeFrame(first);
        const QByteArray two = pixovue::ipc::encodeFrame(second);
        QVERIFY(!one.isEmpty());
        QVERIFY(!two.isEmpty());
        pixovue::ipc::FrameDecoder decoder;
        QVERIFY(decoder.append(one.left(3)));
        QVERIFY(decoder.takeFrames().isEmpty());
        QVERIFY(decoder.append(one.mid(3) + two));
        const auto messages = decoder.takeFrames();
        QCOMPARE(messages.size(), 2);
        QCOMPARE(messages.at(0), first);
        QCOMPARE(messages.at(1), second);
    }

    void rejectsInvalidLengthAndJson() {
        QByteArray oversized(4, '\0');
        oversized[0] = static_cast<char>(0x00);
        oversized[1] = static_cast<char>(0x10);
        oversized[2] = static_cast<char>(0x00);
        oversized[3] = static_cast<char>(0x01);
        pixovue::ipc::FrameDecoder decoder;
        QVERIFY(!decoder.append(oversized));
        QCOMPARE(decoder.errorString(), QStringLiteral("invalid_frame_length"));

        decoder.reset();
        QByteArray invalid(4, '\0');
        invalid[3] = 1;
        invalid.append('{');
        QVERIFY(!decoder.append(invalid));
        QCOMPARE(decoder.errorString(), QStringLiteral("invalid_json_frame"));
    }

    void snapshotCarriesGenerationAndRevision() {
        const auto snapshot = pixovue::ipc::makeSnapshot(QStringLiteral("boot-1"), 9,
                                                         {{QStringLiteral("clock"), QJsonObject{}}});
        QCOMPARE(snapshot.value(QStringLiteral("type")).toString(), QStringLiteral("snapshot"));
        QCOMPARE(snapshot.value(QStringLiteral("generation")).toString(), QStringLiteral("boot-1"));
        QCOMPARE(snapshot.value(QStringLiteral("revision")).toInt(), 9);
        QVERIFY(snapshot.value(QStringLiteral("state")).toObject().contains(QStringLiteral("clock")));
    }
};

QTEST_GUILESS_MAIN(ProtocolTest)
#include "protocol_test.moc"
