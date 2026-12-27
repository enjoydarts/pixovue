#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>

#include "../firmware/pixovue/CellularGnss.hpp"
#include "../firmware/pixovue/CellularGsv.hpp"
#include "../firmware/pixovue/CellularPolicy.hpp"

using namespace pixovue::cellular;
using namespace pixovue::cellular::gnss;
using pixovue::cellular_usb::GsvMonitor;

namespace {

constexpr std::string_view fixLine =
    "AT+QGPSLOC=2\r\n+CREG: 1\r\n+QGPSLOC: 120000.123,-33.123456,-151.234567,0.8,20.3,3,180.0,18.52,10.0,290224,08\r\nOK\r\n";
constexpr int64_t fixUtc = 1709208000;

void parser() {
  assert(timestamp("120000.123", "290224") == fixUtc);
  assert(timestamp("120000", "290223") == 0);
  assert(timestamp("120000", "290200") == 951825600);
  assert(timestamp("235959", "311226") + 1 == timestamp("000000", "010127"));
  assert(timestamp("240000", "311226") == 0);
  assert(timestamp("125960", "311226") == 0);
  assert(timestamp("120000.", "311226") == 0);
  assert(timestamp("120000", "311126") == 0);

  LocalFix fix{};
  assert(parse(fixLine, fixUtc + 120, 5, fix));
  assert(fix.utc == fixUtc && fix.dimension == 3 && fix.satellites == 8);
  assert(std::abs(fix.latitude + 33.123456) < 1e-7);
  assert(std::abs(fix.longitude + 151.234567) < 1e-7);
  assert(std::abs(fix.speedKmh - 18.52) < 1e-7);
  constexpr std::string_view zero = "+QGPSLOC: 120000,0,0,1,0,2,0,0,0,290224,01";
  assert(parse(zero, fixUtc - 5, 7, fix));
  assert(fix.latitude == 0 && fix.longitude == 0);
  assert(fix.current(7 + 20 * 60000));
  assert(!fix.current(8 + 20 * 60000));

  assert(!parse(fixLine, fixUtc + 121, 9, fix));
  assert(!parse(fixLine, fixUtc - 6, 9, fix));
  assert(!parse(fixLine, std::numeric_limits<int64_t>::min(), 9, fix));
  assert(!parse(fixLine, std::numeric_limits<int64_t>::max(), 9, fix));
  assert(!parse("+QGPSLOC: 120000,90.1,0,1,0,3,0,0,0,290224,01", 0, 9, fix));
  assert(!parse("+QGPSLOC: 120000,0,-180.1,1,0,3,0,0,0,290224,01", 0, 9, fix));
  assert(!parse("+QGPSLOC: 120000,NaN,0,1,0,3,0,0,0,290224,01", 0, 9, fix));
  assert(!parse("+QGPSLOC: 120000,0,,1,0,3,0,0,0,290224,01", 0, 9, fix));
  assert(!parse("+QGPSLOC: 120000,0,0,1,0,1,0,0,0,290224,01", 0, 9, fix));
  assert(!parse("+QGPSLOC: 120000,0,0,1,0,3,360,0,0,290224,01", 0, 9, fix));
  assert(!parse("+QGPSLOC: 120000,0,0,1,0,3,0,0,0,290224,00", 0, 9, fix));
  assert(!parse("+QGPSLOC: 120000,0,0,1,0,3,0,0,0,290224,01,0", 0, 9, fix));
  assert(!parse("+QGPSLOC: 120000,0,0,1,0,3,0,0,0,290224,01\n+QGPSLOC: junk", 0, 9, fix));
  assert(fix.receivedMs == 7 && fix.latitude == 0);
}

void complete(Session& session, uint32_t now, Command command, uint32_t id,
              bool ok = true, int cme = 0, std::string_view response = {}) {
  assert(session.poll(now) == command);
  session.sent(id);
  assert(session.poll(now) == Command::None);
  session.complete(now, id, ok, cme, response, fixUtc);
}

std::string nmea(std::string_view body) {
  uint8_t sum=0;
  for (unsigned char c:body) sum^=c;
  char suffix[4]{};
  std::snprintf(suffix,sizeof suffix,"*%02X",unsigned(sum));
  return "$"+std::string(body)+suffix+"\r\n";
}

void stream(GsvMonitor& monitor,std::string_view bytes) {
  for (unsigned char c:bytes) monitor.feed(c);
}

void gsvMonitor() {
  GsvMonitor monitor;
  const auto gps=nmea("GPGSV,2,1,08,01,40,083,41,02,17,308,35,03,10,150,,04,23,273,48");
  stream(monitor,std::string_view(gps).substr(0,7));
  assert(monitor.sentences==0 && monitor.gsv==0);  // Fragmented packet.
  stream(monitor,std::string_view(gps).substr(7));
  assert(monitor.sentences==1 && monitor.gsv==1 && monitor.peakView==8 && monitor.peakSnr==48);

  stream(monitor,nmea("GLGSV,1,1,05,65,30,200,,66,20,100,,67,10,150,,68,15,280,,1"));
  assert(monitor.sentences==2 && monitor.gsv==2 && monitor.peakView==8 && monitor.peakSnr==48);
  stream(monitor,nmea("GNGSV,1,1,12,01,10,100,14"));
  stream(monitor,nmea("GAGSV,1,1,03,01,10,100,00"));
  assert(monitor.sentences==4 && monitor.gsv==4 && monitor.peakView==12 && monitor.peakSnr==48);

  stream(monitor,nmea("GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,"));
  stream(monitor,nmea("ABXYZ,opaque,fields"));  // Unknown but checksum-valid NMEA type.
  assert(monitor.sentences==6 && monitor.gsv==4);

  auto badChecksum=nmea("GPGSV,1,1,01,01,10,100,22");
  badChecksum[badChecksum.find('*')+1]='0';
  stream(monitor,badChecksum);
  stream(monitor,nmea("GPGSV,not-a-number,1,01,01,10,100,22"));
  stream(monitor,nmea("GPGSV,999999999999999999,1,01,01,10,100,22"));
  stream(monitor,"$\r\n$GPGSV,1,1,01,01,10,100,22\r\n");
  assert(monitor.sentences==6 && monitor.gsv==4);

  std::string tooLong="$GPGSV,"+std::string(140,'1')+"*00\r\n";
  stream(monitor,tooLong);
  stream(monitor,nmea("GPGSV,1,1,01,01,10,100,22"));
  assert(monitor.sentences==7 && monitor.gsv==5 && monitor.peakSnr==48);

  GsvMonitor missingSnr;
  stream(missingSnr,nmea("GNGSV,1,1,01,01,10,100,"));
  assert(missingSnr.sentences==1 && missingSnr.gsv==1 && missingSnr.peakView==1 && missingSnr.peakSnr==0);
  GsvMonitor emptyView;
  stream(emptyView,"$GPGSV,1,1,00*79\r\n");
  assert(emptyView.sentences==1 && emptyView.gsv==1 && emptyView.peakView==0 && emptyView.peakSnr==0);
}

void staleFixAcrossWrap() {
  Session session;
  const uint32_t received = std::numeric_limits<uint32_t>::max() - 50;
  session.start(received);
  complete(session, received, Command::Capabilities, 1, true, 0, "+QGPS: (1-4)");
  complete(session, received, Command::State, 2, true, 0, "+QGPS: 1");
  complete(session, received, Command::Location, 3, true, 0, fixLine);
  assert(session.fix.current(received + LocalFix::maxAgeMs));
  session.poll(received + LocalFix::maxAgeMs + 1);
  assert(!session.fix.current(received + LocalFix::maxAgeMs + 1));
  assert(!session.fix.current(received));  // Same numeric time in a later millis cycle.
  assert(session.fix.utc == fixUtc);

  const auto retry = received + LocalFix::maxAgeMs + 100;
  session.start(retry);
  complete(session, retry, Command::Capabilities, 4, true, 0, "+QGPS: (1-4)");
  complete(session, retry, Command::State, 5, true, 0, "+QGPS: 1");
  complete(session, retry, Command::Location, 6, true, 0, fixLine);
  assert(session.state == State::Locating && !session.fix.current(retry));
  assert(session.fix.receivedMs == received);

  constexpr std::string_view newer = "+QGPSLOC: 120001,0,0,1,0,2,0,0,0,290224,01";
  complete(session, retry + Session::interval, Command::Location, 7, true, 0, newer);
  assert(session.state == State::Fixed && session.fix.current(retry + Session::interval));
  assert(session.fix.utc == fixUtc + 1);
}

void ownedAndBorrowedGnss() {
  Session owned;
  const uint32_t start = std::numeric_limits<uint32_t>::max() - 1000;
  owned.start(start);
  complete(owned, start, Command::Capabilities, 1, true, 0, "+QGPS: (1-4)");
  complete(owned, start, Command::State, 2, true, 0, "+QGPS: 0");
  complete(owned, start, Command::Start, 3);
  assert(owned.owned());
  assert(owned.poll(start + Session::interval - 1) == Command::None);
  complete(owned, start + Session::interval, Command::Location, 4, false, 516);
  assert(owned.active() && owned.owned() && owned.state == State::Locating);
  assert(owned.poll(start + 2 * Session::interval - 1) == Command::None);
  complete(owned, start + 2 * Session::interval, Command::Location, 5, true, 0, fixLine);
  assert(owned.state == State::Fixed && owned.fix.utc == fixUtc);
  complete(owned, start + 2 * Session::interval, Command::End, 6);
  assert(!owned.active() && !owned.owned());
  assert(owned.elapsed(start + 2 * Session::interval) == 2 * Session::interval);
  assert(!owned.due(start + 2 * Session::interval + kGnssIntervalSeconds * 1000u - 1));
  assert(owned.due(start + 2 * Session::interval + kGnssIntervalSeconds * 1000u));

  Session borrowed;
  borrowed.start(100);
  complete(borrowed, 100, Command::Capabilities, 7, true, 0, "+QGPS: (1-4)");
  complete(borrowed, 100, Command::State, 8, true, 0, "+QGPS: 1");
  complete(borrowed, 100, Command::Location, 9, true, 0, fixLine);
  assert(!borrowed.owned() && !borrowed.active() && borrowed.state == State::Fixed);
  assert(borrowed.poll(100) == Command::None);
}

void cancellationAndBackoff() {
  Session cancelled;
  cancelled.start(50);
  complete(cancelled, 50, Command::Capabilities, 1, true, 0, "+QGPS: (1-4)");
  complete(cancelled, 50, Command::State, 2, true, 0, "+QGPS: 0");
  assert(cancelled.poll(50) == Command::Start);
  cancelled.sent(3);
  cancelled.clear(51);
  cancelled.complete(51, 2, true, 0, "+QGPS: 1", fixUtc);
  assert(cancelled.poll(51) == Command::None);
  cancelled.complete(52, 3, true, 0, {}, fixUtc);
  assert(cancelled.owned() && cancelled.state == State::Idle);
  complete(cancelled, 52, Command::End, 4);
  assert(!cancelled.owned() && !cancelled.active() && !cancelled.fix.utc);
  cancelled.start(53);
  assert(cancelled.poll(53) == Command::Capabilities);
  cancelled.sent(5);
  cancelled.complete(54, 3, true, 0, fixLine, fixUtc);
  assert(cancelled.poll(54) == Command::None);
  cancelled.disconnected(55);
  cancelled.complete(56, 5, true, 0, "+QGPS: (1-4)", fixUtc);
  assert(cancelled.state == State::NoFix && !cancelled.active() && !cancelled.fix.utc);

  Session periodic;
  uint32_t now = 100;
  for (unsigned multiplier : {2u, 4u, 8u, 8u}) {
    assert(periodic.due(now));
    periodic.start(now);
    complete(periodic, now, Command::Capabilities, multiplier, false, 4);
    assert(periodic.state == State::Unsupported);
    now += multiplier * kGnssIntervalSeconds * 1000u;
    assert(!periodic.due(now - 1));
  }
  assert(periodic.due(now));
}

void timeoutDoesNotStopPpp() {
  LinkInputs input;
  input.mode = LinkMode::LteOnly;
  input.lteConfigured = true;
  LinkPolicy ppp;
  const auto dial = ppp.update(0, input);
  assert(dial.startLte);
  input.lteStage = LteStage::IpReady;
  input.lteSession = dial.lteSession;
  auto first = ppp.update(1, input);
  assert(ppp.reportProbe(1, first.probe, ProbeResult::Success, true));
  assert(!ppp.update(1, input).stopLte);
  const auto generation = ppp.snapshot().generation;

  Session gnss;
  gnss.start(5);
  complete(gnss, 5, Command::Capabilities, 1, true, 0, "+QGPS: (1-4)");
  complete(gnss, 5, Command::State, 2, true, 0, "+QGPS: 0");
  complete(gnss, 5, Command::Start, 3);
  complete(gnss, 5 + Session::interval, Command::Location, 4, false, 516);
  complete(gnss, 5 + Session::timeout, Command::End, 5);
  assert(gnss.state == State::NoFix && !gnss.owned());
  assert(!ppp.update(5 + Session::timeout, input).stopLte);
  assert(ppp.snapshot().route == Route::Lte && ppp.snapshot().generation == generation);
}

void capabilityErrors() {
  Session rejected;
  rejected.start(0);
  complete(rejected, 0, Command::Capabilities, 1, false, 4);
  assert(rejected.state == State::Unsupported && !rejected.active());

  for (const int error : {-1, 3, 14, 516}) {
    Session interrupted;
    interrupted.start(0);
    complete(interrupted, 0, Command::Capabilities, 1, false, error);
    assert(interrupted.state == State::NoFix && !interrupted.active());
    assert(!interrupted.due(1));
  }

  Session incomplete;
  incomplete.start(0);
  complete(incomplete, 0, Command::Capabilities, 1, true, 0, "OK");
  assert(incomplete.state == State::NoFix && !incomplete.active());

  Session laterFailure;
  laterFailure.start(0);
  complete(laterFailure, 0, Command::Capabilities, 1, true, 0, "+QGPS: (1-4)");
  complete(laterFailure, 0, Command::State, 2, false, 4);
  assert(laterFailure.state == State::NoFix && !laterFailure.active());
}

void attemptDiagnostics() {
  Session session;
  session.start(0);
  assert(session.locationPolls()==0 && session.cme516Count()==0 && session.parserRejects()==0);
  complete(session, 0, Command::Capabilities, 1, true, 0, "+QGPS: (1-4)");
  complete(session, 0, Command::State, 2, true, 0, "+QGPS: 1");
  constexpr std::string_view malformed = "+QGPSLOC: 120000,0,0,1,0,3,0,0,0,290224,00";
  complete(session, 0, Command::Location, 3, true, 0, malformed);
  assert(session.locationPolls()==1 && session.parserRejects()==1);
  complete(session, Session::interval, Command::Location, 4, false, 516);
  assert(session.locationPolls()==2 && session.cme516Count()==1 && session.parserRejects()==1);
  complete(session, 2 * Session::interval, Command::Location, 5, true, 0, fixLine);
  assert(session.state==State::Fixed);
  assert(session.locationPolls()==3 && session.cme516Count()==1 && session.parserRejects()==1);
  assert(session.attemptSatellites()==8 && session.attemptHdopHundredths()==80);

  session.start(3 * Session::interval);
  assert(session.locationPolls()==0 && session.cme516Count()==0 && session.parserRejects()==0);
  assert(session.attemptSatellites()==0 && session.attemptHdopHundredths()==0);
  complete(session, 3 * Session::interval, Command::Capabilities, 6, true, 0, "+QGPS: (1-4)");
  complete(session, 3 * Session::interval, Command::State, 7, true, 0, "+QGPS: 1");
  complete(session, 3 * Session::interval, Command::Location, 8, true, 0, fixLine);
  assert(session.state==State::Locating && session.parserRejects()==1);
  assert(session.attemptSatellites()==0 && session.attemptHdopHundredths()==0);
  session.clear(3 * Session::interval + 1);
  assert(session.locationPolls()==0 && session.cme516Count()==0 && session.parserRejects()==0);
  assert(session.attemptSatellites()==0 && session.attemptHdopHundredths()==0);
}

} // namespace

int main() {
  parser();
  staleFixAcrossWrap();
  ownedAndBorrowedGnss();
  cancellationAndBackoff();
  timeoutDoesNotStopPpp();
  capabilityErrors();
  attemptDiagnostics();
  gsvMonitor();
}
