#include "ledger.h"
#include <QtTest>
#include <QTemporaryDir>

using namespace pixovue::disaster;
class LedgerTest final : public QObject {
    Q_OBJECT
private slots:
    void revisionsAndRestart() {
        QTemporaryDir dir; QVERIFY(dir.isValid()); const auto path=dir.filePath("ledger.sqlite");
        const auto now=QDateTime::currentDateTimeUtc();
        { Ledger l(path); QVERIFY(l.open()); QVERIFY(l.ingest({"e1","eew",2,now,false,"h2"})); QVERIFY(!l.ingest({"e1","eew",1,now,false,"h1"}));
          Ledger::Notification n{"e1","eew",2,"e1:eew:forecast",now.addSecs(120)}; QVERIFY(l.reserve(n)); QVERIFY(!l.reserve(n)); QVERIFY(l.transition(n.key,Ledger::State::Sent)); QVERIFY(l.transition(n.key,Ledger::State::Started)); }
        { Ledger l(path); QVERIFY(l.open()); bool found=false; QCOMPARE(l.state("e1:eew:forecast",&found),Ledger::State::Uncertain); QVERIFY(found);
          Ledger::Notification n{"e1","eew",2,"e1:eew:forecast",now.addSecs(120)}; QVERIFY(!l.reserve(n));
          QVERIFY(l.ingest({"e1","eew",3,now.addSecs(1),true,"cancel"})); QCOMPARE(l.state(n.key),Ledger::State::Cancelled); QVERIFY(!l.reserve({"e1","eew",3,"e1:eew:cancel",now.addSecs(120)})); }
    }
    void expiryAndUncertain() {
        QTemporaryDir dir; Ledger l(dir.filePath("ledger.sqlite")); QVERIFY(l.open()); auto now=QDateTime::currentDateTimeUtc();
        QVERIFY(l.ingest({"e2","tsunami",1,now,false,"x"})); Ledger::Notification n{"e2","tsunami",1,"e2:warning",now.addSecs(3)};
        QVERIFY(l.reserve(n)); QVERIFY(l.expire(now.addSecs(4))); QCOMPARE(l.state(n.key),Ledger::State::Expired);
        QVERIFY(!l.transition(n.key,Ledger::State::Uncertain)); QCOMPARE(l.state(n.key),Ledger::State::Expired);
    }
};
QTEST_GUILESS_MAIN(LedgerTest)
#include "ledger_test.moc"
