#include <ArduinoJson.h>
#include <esp_websocket_client.h>
#include <cassert>
#include <cstring>
#include <ctime>
#include <iostream>
#include <string>
#include <vector>
#include "DmdataTransport.hpp"

struct Run { std::vector<std::string> states; int data = 0; };
static void onState(void* context, bool ok, const char* state) {
  auto& run = *static_cast<Run*>(context);
  run.states.emplace_back(std::string(ok ? "subscribed:" : "state:") + state);
}
static void onData(void* context, const char*, const char*, const uint8_t*, size_t) {
  ++static_cast<Run*>(context)->data;
}
static void send(Client* client, const std::string& payload) {
  esp_websocket_event_data_t event{1, static_cast<int>(payload.size()), 0,
      static_cast<int>(payload.size()), true, payload.data()};
  client->handler(client->arg, "ws", WEBSOCKET_EVENT_DATA, &event);
}
static std::string iso(int64_t epoch) {
  char value[32]{};
  const std::time_t time = static_cast<std::time_t>(epoch);
  std::tm utc{};
  gmtime_r(&time, &utc);
  std::strftime(value, sizeof(value), "%Y-%m-%dT%H:%M:%SZ", &utc);
  return value;
}
static void subscriptions(JsonDocument& document, bool complete = true) {
  const char* classes[] = {"eew.warning", "eew.forecast", "telegram.earthquake"};
  const char* types[] = {"VXSE43", "VXSE45", "VXSE51", "VXSE52", "VXSE53", "VXSE61", "VTSE41", "VTSE51", "VTSE52"};
  for (const char* value : classes) document["classifications"].add(value);
  for (size_t i = 0; i < (complete ? 9u : 8u); ++i) document["types"].add(types[i]);
}
static std::string ticket(int64_t expiry = 1798041100, bool complete = true) {
  JsonDocument document;
  document["url"] = "wss://ws003.api.dmdata.jp/v2/websocket?ticket=SyntheticTicket-12345678";
  document["protocol"] = "dmdata.v2";
  document["expiresAt"] = iso(expiry);
  subscriptions(document, complete);
  std::string result;
  serializeJson(document, result);
  return result;
}
static std::string start(const char* formats = "all", bool complete = true) {
  JsonDocument document;
  document["type"] = "start";
  document["test"] = "no";
  if (!strcmp(formats, "all")) {
    document["formats"].add("xml");
    document["formats"].add("a/n");
    document["formats"].add("binary");
  } else if (*formats) {
    document["formats"].add(formats);
  }
  subscriptions(document, complete);
  std::string result;
  serializeJson(document, result);
  return result;
}
static void connectAndStart(miruba::DmdataTransport& transport, Client*& client,
                            const char* formats = "all", bool complete = true) {
  assert(transport.start(ticket().c_str(), 1798041000));
  client = ws_last_client;
  assert(client);
  client->handler(client->arg, "ws", WEBSOCKET_EVENT_CONNECTED, nullptr);
  send(client, start(formats, complete));
}

int main() {
  int checks = 0;
  {
    Run run;
    miruba::DmdataTransport transport(&run, onData, onState);
    Client* client = nullptr;
    connectAndStart(transport, client);
    assert(transport.subscribed() && !transport.failed());
    transport.poll(30000);
    assert(ws_last_sent == R"({"type":"ping","pingId":"pixovue-1"})");
    send(client, R"({"type":"pong","pingId":"pixovue-999"})");
    assert(transport.lastAppPong() == 0 && !transport.failed());
    transport.poll(89999);
    assert(!transport.failed());
    transport.poll(90000);
    assert(transport.failed());
    assert(!strcmp(transport.firstFailure(), "app_pong_timeout"));
    assert(!strcmp(transport.latestFailure(), "app_pong_timeout"));
    ++checks;
  }
  {
    Run run;
    miruba::DmdataTransport transport(&run, onData, onState);
    const unsigned priorClients = ws_client_create_count;
    assert(!transport.start("{malformed", 1798041000));
    assert(!strcmp(transport.firstFailure(), "ticket_json"));
    assert(!strcmp(transport.latestFailure(), "ticket_json"));
    assert(run.states.empty());

    std::string invalidUrl = ticket();
    const size_t host = invalidUrl.find("ws003.api.dmdata.jp");
    assert(host != std::string::npos);
    invalidUrl.replace(host, strlen("ws003.api.dmdata.jp"), "invalid.example.jp");
    assert(!transport.start(invalidUrl.c_str(), 1798041000));
    assert(!strcmp(transport.firstFailure(), "ticket_url"));
    assert(run.states.empty());

    assert(!transport.start(ticket(1798041301).c_str(), 1798041000));
    assert(!strcmp(transport.firstFailure(), "ticket_expiry"));
    assert(!strcmp(transport.latestFailure(), "ticket_expiry"));
    assert(run.states.empty() && ws_client_create_count == priorClients);
    ++checks;
  }
  {
    Run run;
    miruba::DmdataTransport transport(&run, onData, onState);
    ws_init_fail = true;
    assert(!transport.start(ticket().c_str(), 1798041000));
    ws_init_fail = false;
    assert(!strcmp(transport.firstFailure(), "websocket_init"));
    assert(!strcmp(transport.latestFailure(), "websocket_init"));
    assert(run.states.empty());
    ++checks;
  }
  {
    Run run;
    miruba::DmdataTransport transport(&run, onData, onState);
    const unsigned priorClients = ws_client_create_count;
    ws_start_fail = true;
    assert(!transport.start(ticket().c_str(), 1798041000));
    ws_start_fail = false;
    assert(!strcmp(transport.firstFailure(), "websocket_start"));
    assert(!strcmp(transport.latestFailure(), "websocket_start"));
    assert(!transport.failed() && !transport.subscribed());
    assert(run.states.empty());
    assert(ws_client_create_count == priorClients + 1);

    assert(transport.start(ticket().c_str(), 1798041000));
    assert(!strcmp(transport.firstFailure(), "none"));
    assert(!strcmp(transport.latestFailure(), "none"));
    assert(ws_client_create_count == priorClients + 2);
    ++checks;
  }
  {
    Run run;
    miruba::DmdataTransport transport(&run, onData, onState);
    Client* client = nullptr;
    connectAndStart(transport, client);
    transport.poll(30000);
    transport.poll(59999);
    send(client, R"({"type":"pong","pingId":"pixovue-1"})");
    assert(transport.lastAppPong() == 59999 && !transport.failed());
    transport.poll(89999);
    assert(!transport.failed() && run.data == 0 && transport.lastData() == 0);
    assert(ws_last_sent == R"({"type":"ping","pingId":"pixovue-2"})");
    ++checks;
  }
  {
    Run run;
    miruba::DmdataTransport transport(&run, onData, onState);
    Client* client = nullptr;
    connectAndStart(transport, client);
    transport.poll(0xfffff100u);
    assert(!transport.failed());
    transport.poll(0x0000c000u);
    assert(!transport.failed());
    transport.poll(0x0000f000u);
    assert(transport.failed() && !strcmp(transport.firstFailure(), "app_pong_timeout"));
    ++checks;
  }
  {
    Run run;
    miruba::DmdataTransport transport(&run, onData, onState);
    Client* client = nullptr;
    connectAndStart(transport, client);
    client->handler(client->arg, "ws", WEBSOCKET_EVENT_CLOSED, nullptr);
    client->handler(client->arg, "ws", WEBSOCKET_EVENT_DISCONNECTED, nullptr);
    assert(transport.failed() && run.states.back() == "state:server_closed");
    assert(!strcmp(transport.firstFailure(), "server_closed"));
    assert(!strcmp(transport.latestFailure(), "disconnected"));
    const size_t priorStates = run.states.size();
    const unsigned priorClients = ws_client_create_count;
    assert(transport.start(ticket().c_str(), 1798041000));
    assert(!transport.failed() && !strcmp(transport.firstFailure(), "none"));
    Client* next = ws_last_client;
    assert(next && ws_client_create_count == priorClients + 1);
    next->handler(next->arg, "ws", WEBSOCKET_EVENT_CLOSED, nullptr);
    assert(run.states.size() == priorStates + 1);
    ++checks;
  }
  {
    Run run;
    miruba::DmdataTransport transport(&run, onData, onState);
    Client* client = nullptr;
    connectAndStart(transport, client, "a/n");
    assert(transport.failed() && !transport.subscribed());
    assert(!strcmp(transport.firstFailure(), "subscription_incomplete"));
    ++checks;
  }
  {
    Run run;
    miruba::DmdataTransport transport(&run, onData, onState);
    assert(transport.start(ticket().c_str(), 1798041000));
    Client* client = ws_last_client;
    send(client, start("all", false));
    assert(transport.failed() && !transport.subscribed());
    ++checks;
  }
  {
    for (int i = 0; i < 100; ++i) {
      Run run;
      miruba::DmdataTransport transport(&run, onData, onState);
      Client* client = nullptr;
      connectAndStart(transport, client);
      client->handler(client->arg, "ws", WEBSOCKET_EVENT_CLOSED, nullptr);
      client->handler(client->arg, "ws", WEBSOCKET_EVENT_DISCONNECTED, nullptr);
      assert(!strcmp(transport.firstFailure(), "server_closed"));
      assert(!strcmp(transport.latestFailure(), "disconnected"));
      assert(run.states.back() == "state:server_closed");
      assert(transport.start(ticket().c_str(), 1798041000));
    }
    ++checks;
  }
  std::cout << "dmdata_transport_host_checks=" << checks
            << " repeated_disconnect_start=100 product_equivalence=not_claimed\n";
}
