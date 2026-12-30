#include "EewState.hpp"
#include "EewNotification.hpp"
#include "EewLedger.hpp"
#include <cassert>
using namespace pixovue::eew;
Update sample(Kind kind,unsigned serial=1){Update u;u.kind=kind;u.serial=serial;u.eventId="event1";u.telegramId="telegram";u.receivedMs=2000;u.reportEpoch=100;u.trusted=true;u.target=Target::In;u.forecastIntensity="4";return u;}
int main(){
 State state;auto forecast=sample(Kind::Forecast);assert(state.apply(forecast,2000,101).sound==Sound::Forecast);
 assert(state.apply(forecast,2000,101).duplicate);auto warning=sample(Kind::Warning);assert(state.apply(warning,2000,101).sound==Sound::Warning);
 state.mute("event1");warning.serial=2;assert(state.apply(warning,2000,101).sound==Sound::None);
 forecast.serial=2;forecast.cancel=true;assert(state.apply(forecast,2000,101).canceled);assert(state.events[0].warning.active);
 warning.serial=3;warning.cancel=true;assert(state.apply(warning,2000,101).canceled);assert(!state.events[0].warning.active);
 State unknown;warning=sample(Kind::Warning);warning.target=Target::Unknown;Preferences night;night.night=true;assert(unknown.apply(warning,2000,101,night).volume==25);
 State stale;assert(stale.apply(warning,2000,116).sound==Sound::None);State test;warning.test=true;assert(!test.apply(warning,2000,101).accepted);
 assert(intensityRank("5強")>intensityRank("5弱")&&intensityRank("不明")==-1);
 State low;forecast=sample(Kind::Forecast);forecast.forecastIntensity="3";assert(low.apply(forecast,2000,101).sound==Sound::None);forecast.serial=2;forecast.forecastIntensity="5弱";assert(low.apply(forecast,2000,101).sound==Sound::Forecast);
 State conflict;auto same=sample(Kind::Warning);assert(conflict.apply(same,2000,101).accepted);same.hypocenter="different same-version content";assert(conflict.apply(same,2000,101).code==ApplyCode::Conflict);same.correction=true;assert(conflict.apply(same,2000,101).accepted&&conflict.events[0].warning.correction);
 State targetEscalation;auto targetUpdate=sample(Kind::Warning);targetUpdate.eventId="target-escalation";targetUpdate.target=Target::Unknown;auto firstTarget=targetEscalation.apply(targetUpdate,2000,101);assert(firstTarget.sound==Sound::Warning);assert(targetEscalation.markRequested(targetUpdate.eventId,targetUpdate.kind,targetUpdate.serial,firstTarget.notificationId));targetUpdate.correction=true;targetUpdate.target=Target::In;auto expanded=targetEscalation.apply(targetUpdate,2000,101);assert(expanded.sound==Sound::Warning&&expanded.notificationId!=firstTarget.notificationId);assert(targetEscalation.markRequested(targetUpdate.eventId,targetUpdate.kind,targetUpdate.serial,expanded.notificationId));assert(!targetEscalation.markStarted(targetUpdate.eventId,targetUpdate.kind,targetUpdate.serial,firstTarget.notificationId));assert(!targetEscalation.clearPending(targetUpdate.eventId,targetUpdate.kind,targetUpdate.serial,firstTarget.notificationId));assert(targetEscalation.markStarted(targetUpdate.eventId,targetUpdate.kind,targetUpdate.serial,expanded.notificationId));assert(targetEscalation.events[0].warning.notifiedNotificationId==expanded.notificationId);

 // 32+ concurrent events remain representable, and a full event table cannot block a cancel.
 State many;for(unsigned i=0;i<State::MaxEvents;++i){auto u=sample(Kind::Warning);u.eventId="ev"+std::to_string(i);u.serial=1;u.receivedMs=100;assert(many.apply(u,100,101).accepted);}
 assert(many.select(101,100).activeCount==State::MaxEvents);
 auto cancel=sample(Kind::Warning);cancel.eventId="never-seen";cancel.cancel=true;assert(many.apply(cancel,100,101).canceled);
 cancel.cancel=false;cancel.reportEpoch=99;cancel.serial=2;assert(many.apply(cancel,100,101).code==ApplyCode::Stale);
 State fullTombstones;auto known=sample(Kind::Warning);known.eventId="known";assert(fullTombstones.apply(known,2000,101).accepted);
 for(unsigned i=0;i<State::MaxTombstones;++i){auto t=sample(Kind::Warning);t.eventId="tomb"+std::to_string(i);t.cancel=true;assert(fullTombstones.apply(t,2000,101).canceled);}
 known.cancel=true;known.serial=2;known.reportEpoch=101;auto knownCancel=fullTombstones.apply(known,2000,102);assert(knownCancel.accepted&&knownCancel.canceled&&knownCancel.code==ApplyCode::Capacity);
 known.cancel=false;known.serial=3;known.reportEpoch=100;assert(fullTombstones.apply(known,2000,102).code==ApplyCode::Stale);

 // Wrap-safe receive age and event-slot expiry across uint32 millis rollover.
 State wrap;auto wrapped=sample(Kind::Warning);wrapped.receivedMs=0xFFFFFFF0u;
 assert(wrap.apply(wrapped,0x00000010u,101).sound==Sound::Warning);
 for(unsigned i=0;i<State::MaxEvents-1;++i){auto u=sample(Kind::Warning);u.eventId="full"+std::to_string(i);u.receivedMs=0x100u;assert(wrap.apply(u,0x100u,101).accepted);}
 auto reuse=sample(Kind::Warning);reuse.eventId="reuse";reuse.receivedMs=0x001B7F30u;assert(wrap.apply(reuse,0x001B7F30u,101).accepted);

 // Deterministic selector prioritizes warnings over newer forecasts and exposes drilldown text.
 State selection;auto f=sample(Kind::Forecast);f.eventId="forecast";f.serial=1;f.reportEpoch=102;f.hypocenter="forecast hypo";assert(selection.apply(f,2000,103).accepted);
 auto w=sample(Kind::Warning);w.eventId="warning";w.reportEpoch=100;w.hypocenter="warning hypo";assert(selection.apply(w,2000,103).accepted);
 auto chosen=selection.select(103,2000);assert(chosen.valid&&chosen.eventId=="warning"&&chosen.hypocenter=="warning hypo");
 auto selectedForecast=selection.select(103,2000,"forecast",Kind::Forecast);assert(selectedForecast.eventId=="warning");
 auto manuallySelected=selection.select(103,2000,"forecast",Kind::Forecast,true);assert(manuallySelected.eventId=="forecast");
 auto next=selection.selectNext(103,2000,"warning",Kind::Warning);assert(next.valid&&next.eventId=="forecast");
 auto onlyNext=selection.selectNext(103,2000,"forecast",Kind::Forecast);assert(onlyNext.valid&&onlyNext.eventId=="warning");
 State targetPriority;auto unknownWarning=sample(Kind::Warning);unknownWarning.eventId="unknown";unknownWarning.target=Target::Unknown;unknownWarning.reportEpoch=103;assert(targetPriority.apply(unknownWarning,2000,104).accepted);auto insideWarning=sample(Kind::Warning);insideWarning.eventId="inside";insideWarning.target=Target::In;insideWarning.reportEpoch=102;assert(targetPriority.apply(insideWarning,2000,104).accepted);assert(targetPriority.select(104,2000).eventId=="inside");
 State clockTrust;auto untrusted=sample(Kind::Warning);untrusted.eventId="clock";untrusted.trusted=false;assert(clockTrust.apply(untrusted,2000,101).code==ApplyCode::Stale);assert(!clockTrust.select(101,2000).valid);untrusted.trusted=true;assert(clockTrust.apply(untrusted,2000,101).accepted);assert(clockTrust.select(101,2000).valid);auto untrustedCancel=untrusted;untrustedCancel.trusted=false;untrustedCancel.cancel=true;untrustedCancel.serial=2;untrustedCancel.reportEpoch=102;assert(clockTrust.apply(untrustedCancel,2100,102).canceled);assert(!clockTrust.select(102,2100).valid);
 State staleAtReceipt;auto oldAtReceipt=sample(Kind::Warning);oldAtReceipt.eventId="old-clock";assert(staleAtReceipt.apply(oldAtReceipt,2000,131).accepted);assert(!staleAtReceipt.select(131,2000).valid);assert(!staleAtReceipt.select(101,2001).valid);

 // Queue failure can retry only before the original start deadline; started means actual start.
 NotificationState delivery;assert(delivery.request(11,1,0xFFFFFF00u,1));assert(delivery.queued(11,0xFFFFFF10u));assert(!delivery.started(11,0x00000300u));
 assert(delivery.get(11)->state==Delivery::Expired);assert(delivery.request(12,2,100,1));assert(delivery.failed(12));
 assert(delivery.retry(12,200));assert(delivery.queued(12,300));assert(delivery.started(12,400));assert(delivery.completed(12));
 assert(!delivery.interrupted(12));
 assert(delivery.request(13,3,1000,2));assert(delivery.queued(13,1010));assert(delivery.starting(13,1020));assert(delivery.counts.starting==1);assert(delivery.get(13)->deadlineMs==2000);assert(delivery.started(13,1030));assert(delivery.completed(13));
 auto pending=sample(Kind::Warning);pending.eventId="pending";pending.serial=1;State pendingState;auto requested=pendingState.apply(pending,2000,101);assert(requested.sound==Sound::Warning);assert(pendingState.markRequested(pending.eventId,pending.kind,pending.serial));pending.serial=2;pending.reportEpoch=101;assert(pendingState.apply(pending,2000,102).sound==Sound::None);assert(pendingState.markStarted("pending",Kind::Warning,1));assert(pendingState.events[0].warning.notifiedSerial==1);assert(!pendingState.markStarted("pending",Kind::Warning,2));

 // Pure bounded ledger has TTL suppression and rejects corruption/full state.
 LedgerImage ledger;LedgerRecord record{};std::strncpy(record.eventId,"12345678901234",sizeof(record.eventId));record.serial=7;record.reportEpoch=100;record.expiresEpoch=1900;record.kind=static_cast<uint8_t>(Kind::Warning);record.delivery=static_cast<uint8_t>(Delivery::Started);
 assert(upsertLedger(ledger,record,100));assert(validLedger(ledger));assert(suppressesReplay(ledger,"12345678901234",Kind::Warning,7,101));assert(suppressesReplay(ledger,"12345678901234",Kind::Warning,8,101));assert(!suppressesReplay(ledger,"12345678901234",Kind::Warning,7,1901));
 ledger.records[0].serial++;assert(!validLedger(ledger));
 LedgerImage tombstone;assert(cancelLedgerEvent(tombstone,"cancel-me",Kind::Warning,3,300,300));assert(suppressesReplay(tombstone,"cancel-me",Kind::Warning,99,301,Target::In,9,299));assert(!suppressesReplay(tombstone,"cancel-me",Kind::Warning,1,301,Target::In,9,301));
 LedgerRecord lateCompletion{};std::strncpy(lateCompletion.eventId,"cancel-me",sizeof(lateCompletion.eventId)-1);lateCompletion.kind=static_cast<uint8_t>(Kind::Warning);lateCompletion.serial=3;lateCompletion.reportEpoch=300;lateCompletion.expiresEpoch=2100;lateCompletion.delivery=static_cast<uint8_t>(Delivery::Completed);assert(!upsertLedger(tombstone,lateCompletion,301));assert(tombstone.records[0].canceled);
 LedgerImage retryLedger;LedgerRecord failed{};std::strncpy(failed.eventId,"retry",sizeof(failed.eventId)-1);failed.kind=static_cast<uint8_t>(Kind::Warning);failed.serial=4;failed.reportEpoch=400;failed.expiresEpoch=2200;failed.delivery=static_cast<uint8_t>(Delivery::Failed);assert(upsertLedger(retryLedger,failed,400));assert(!suppressesReplay(retryLedger,"retry",Kind::Warning,4,416));assert(suppressesReplay(retryLedger,"retry",Kind::Warning,4,417));
 LedgerImage escalationLedger;LedgerRecord prior{};std::strncpy(prior.eventId,"expand",sizeof(prior.eventId)-1);prior.kind=static_cast<uint8_t>(Kind::Warning);prior.serial=5;prior.reportEpoch=500;prior.expiresEpoch=2300;prior.delivery=static_cast<uint8_t>(Delivery::Started);prior.target=static_cast<uint8_t>(Target::Unknown);assert(upsertLedger(escalationLedger,prior,500));assert(!suppressesReplay(escalationLedger,"expand",Kind::Warning,5,501,Target::In,0,500));assert(suppressesReplay(escalationLedger,"expand",Kind::Warning,5,501,Target::Unknown,0,500));
 LedgerRecord expandedRecord=prior;expandedRecord.target=static_cast<uint8_t>(Target::In);expandedRecord.delivery=static_cast<uint8_t>(Delivery::Requested);assert(upsertLedger(escalationLedger,expandedRecord,501));LedgerRecord staleCompletion=prior;staleCompletion.delivery=static_cast<uint8_t>(Delivery::Completed);assert(!upsertLedger(escalationLedger,staleCompletion,502));assert(escalationLedger.records[0].target==static_cast<uint8_t>(Target::In));
 LedgerRecord lowerTimestampCancel{};std::strncpy(lowerTimestampCancel.eventId,"expand",sizeof(lowerTimestampCancel.eventId)-1);lowerTimestampCancel.kind=static_cast<uint8_t>(Kind::Warning);lowerTimestampCancel.serial=4;lowerTimestampCancel.reportEpoch=490;lowerTimestampCancel.expiresEpoch=2290;lowerTimestampCancel.delivery=static_cast<uint8_t>(Delivery::Canceled);lowerTimestampCancel.canceled=1;assert(upsertLedger(escalationLedger,lowerTimestampCancel,502));assert(escalationLedger.records[0].canceled&&escalationLedger.records[0].reportEpoch==500&&escalationLedger.records[0].serial==5);
  assert(escalationLedger.records[0].expiresEpoch==2300&&validLedger(escalationLedger));
  LedgerImage laterCancel=escalationLedger;
  assert(cancelLedgerEvent(laterCancel,"expand",Kind::Warning,6,520,520));
  assert(laterCancel.records[0].reportEpoch==520&&laterCancel.records[0].serial==6);
  assert(laterCancel.records[0].expiresEpoch==2320&&validLedger(laterCancel));
  LedgerImage rebootVersion;assert(reserveNotification(rebootVersion,"reboot-version",Kind::Warning,9,1000,1001));
  assert(olderPersistedVersion(rebootVersion,"reboot-version",Kind::Warning,9,990,991));
  assert(olderPersistedVersion(rebootVersion,"reboot-version",Kind::Warning,8,1002,1002));
  assert(!olderPersistedVersion(rebootVersion,"reboot-version",Kind::Warning,9,1000,1001));
  assert(!olderPersistedVersion(rebootVersion,"reboot-version",Kind::Warning,10,1002,1002));
  assert(!olderPersistedVersion(rebootVersion,"another-event",Kind::Warning,1,990,991));
  assert(!olderPersistedVersion(rebootVersion,"reboot-version",Kind::Forecast,1,990,991));
  assert(olderPersistedVersion(escalationLedger,"expand",Kind::Warning,99,500,501));
  assert(!olderPersistedVersion(escalationLedger,"expand",Kind::Warning,99,501,501));
}
