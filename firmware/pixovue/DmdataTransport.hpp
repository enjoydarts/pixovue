#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include <esp_crt_bundle.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_websocket_client.h>
#include <mbedtls/base64.h>
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include <lgfx/utility/lgfx_miniz.h>
#undef MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include <atomic>
#include <cstring>
#include "AmbientData.hpp"
#if PIXOVUE_CELLULAR
#include "CellularRoute.hpp"
#endif

namespace miruba {
class DmdataTransport {
 public:
  static constexpr size_t maxFrame = 512 * 1024, maxXml = 2 * 1024 * 1024;
  using DataCallback = void (*)(void*, const char*, const char*, const uint8_t*, size_t);
  using StateCallback = void (*)(void*, bool, const char*);
  DmdataTransport(void* context, DataCallback data, StateCallback state)
      : context_(context), data_(data), state_(state) {}
  ~DmdataTransport() { stop(); }
  DmdataTransport(const DmdataTransport&) = delete;
  DmdataTransport& operator=(const DmdataTransport&) = delete;
  static bool validTicket(const char* url) {
    constexpr char prefix[] = "wss://ws", suffix[] = ".api.dmdata.jp/v2/websocket?ticket=";
    if (!url || strncmp(url, prefix, sizeof(prefix)-1) || strlen(url) > 640) return false;
    const char* p = url + sizeof(prefix)-1;
    if (!strncmp(p,"-tokyo",6) || !strncmp(p,"-osaka",6)) p+=6;
    else if (*p!='.') {
      if(strlen(p)<3)return false;
      for (int i=0; i<3; ++i) if (p[i] < '0' || p[i] > '9') return false;
      p += 3;
    }
    if (strncmp(p, suffix, sizeof(suffix)-1)) return false;
    p += sizeof(suffix)-1;
    if (strlen(p)<8 || strlen(p)>512) return false;
    for (;*p;++p) if (!isalnum(static_cast<unsigned char>(*p)) && !strchr("._~-",*p)) return false;
    return true;
  }
  bool start(const char* ticketJson, int64_t now) {
    stop();
    firstFailure_="none";latestFailure_="none";
    lastAppPong_=lastData_=0;
    pingSequence_=pingSent_=0;
    JsonDocument doc;
    if (!ticketJson || deserializeJson(doc,ticketJson)) return rejectStart("ticket_json");
    const char* url = doc["url"]|"", *protocol=doc["protocol"]|"", *expiry=doc["expiresAt"]|"";
    int64_t until=0;
    if (!validTicket(url)) return rejectStart("ticket_url");
    if (strcmp(protocol,"dmdata.v2")) return rejectStart("ticket_protocol");
    if (!pixovue::ambient::isoEpoch(expiry,until) || until<=now || until>now+300)
      return rejectStart("ticket_expiry");
    if (!expectedSubscription(doc.as<JsonObjectConst>())) return rejectStart("ticket_scope");
    url_=strdup(url);
    buffer_=static_cast<char*>(heap_caps_malloc(maxFrame+1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if (!url_ || !buffer_) { cleanup(); return rejectStart("ticket_memory"); }
    esp_log_level_set("esp_websocket_client", ESP_LOG_NONE);
    esp_websocket_client_config_t cfg{};
#if PIXOVUE_CELLULAR
    route_=pixovue::cellular::binding();
    if (!route_.allows(pixovue::cellular::RequestClass::Disaster) || !pixovue::cellular::valid(route_.epoch)) {
      cleanup(); return rejectStart("route_changed");
    }
    cfg.if_name=&route_.iface;
#endif
    cfg.uri=url_; cfg.subprotocol="dmdata.v2"; cfg.crt_bundle_attach=esp_crt_bundle_attach;
    cfg.disable_auto_reconnect=true; cfg.enable_close_reconnect=false;
    cfg.ping_interval_sec=10; cfg.pingpong_timeout_sec=60;
    cfg.buffer_size=4096;
#if PIXOVUE_CELLULAR
    cfg.task_stack=24*1024;
#else
    cfg.task_stack=32768;
#endif
    cfg.network_timeout_ms=8000;
    client_=esp_websocket_client_init(&cfg);
    if (!client_) { cleanup(); return rejectStart("websocket_init"); }
    esp_websocket_register_events(client_,WEBSOCKET_EVENT_ANY,event,this);
    if (esp_websocket_client_start(client_)!=ESP_OK) {
      stop();
      return rejectStart("websocket_start");
    }
    return true;
  }
  bool subscribed() const { return subscribed_; }
  bool failed() const { return failed_; }
  const char* firstFailure() const { return firstFailure_.load(); }
  const char* latestFailure() const { return latestFailure_.load(); }
  uint32_t lastAppPong() const { return lastAppPong_.load(); }
  uint32_t lastData() const { return lastData_.load(); }
  void poll(uint32_t now) {
#if PIXOVUE_CELLULAR
    if (!pixovue::cellular::valid(route_.epoch)) return;
#endif
    clock_=now;
    if (!subscribed_ || failed_) return;
    const uint32_t outstanding=pingOutstanding_.load();
    if (outstanding) {
      if (now-pingSent_>=60000) fail("app_pong_timeout");
      return;
    }
    if (now-lastPing_ < 30000) return;
    uint32_t sequence=++pingSequence_;
    if (!sequence) sequence=++pingSequence_;
    char payload[96];
    const int n=snprintf(payload,sizeof(payload),"{\"type\":\"ping\",\"pingId\":\"pixovue-%lu\"}",static_cast<unsigned long>(sequence));
    pingSent_=lastPing_=now;
    pingOutstanding_=sequence;
    if (esp_websocket_client_send_text(client_,payload,n,pdMS_TO_TICKS(500))!=n) fail("app_ping_failed");
  }
  void stop() {
    if (client_) {
      if (esp_websocket_client_is_connected(client_)) esp_websocket_client_close(client_,pdMS_TO_TICKS(500));
      esp_websocket_client_stop(client_); esp_websocket_client_destroy(client_); client_=nullptr;
    }
    cleanup();
  }
 private:
  bool rejectStart(const char* reason) {
    firstFailure_=reason;
    latestFailure_=reason;
    return false;
  }
  static bool expectedSubscription(JsonObjectConst doc) {
    constexpr const char* classes[]={"eew.warning","eew.forecast","telegram.earthquake"};
    constexpr const char* types[]={"VXSE43","VXSE45","VXSE51","VXSE52","VXSE53","VXSE61","VTSE41","VTSE51","VTSE52"};
    auto matches=[](JsonArrayConst values,const char* const* expected,size_t count) {
      if(values.size()!=count)return false;
      for(size_t i=0;i<count;++i){bool found=false;for(auto v:values)if(v.is<const char*>()&&!strcmp(v.as<const char*>(),expected[i]))found=true;if(!found)return false;}
      return true;
    };
    return matches(doc["classifications"].as<JsonArrayConst>(),classes,3)&&matches(doc["types"].as<JsonArrayConst>(),types,9);
  }
  void fail(const char* why) {
    latestFailure_=why;
    if (failureClaimed_.exchange(true)) return;
    firstFailure_=why; subscribed_=false;failed_=true;
    if(state_)state_(context_,false,why);
  }
  static void event(void* arg,esp_event_base_t,int32_t id,void* data) {
    auto& self=*static_cast<DmdataTransport*>(arg);
#if PIXOVUE_CELLULAR
    if(!pixovue::cellular::valid(self.route_.epoch))return;
#endif
    if(id==WEBSOCKET_EVENT_CONNECTED){if(self.state_)self.state_(self.context_,false,"subscribing");return;}
    if(id==WEBSOCKET_EVENT_CLOSED){self.fail("server_closed");return;}
    if(id==WEBSOCKET_EVENT_DISCONNECTED||id==WEBSOCKET_EVENT_ERROR){self.fail("disconnected");return;}
    if(id!=WEBSOCKET_EVENT_DATA||self.failed_)return;
    auto* e=static_cast<esp_websocket_event_data_t*>(data);
    if(!e||e->op_code>=8)return;
    if(e->payload_len<0||e->payload_offset<0||e->data_len<0||e->payload_offset>e->payload_len||e->data_len>e->payload_len-e->payload_offset){self.fail("invalid_frame");return;}
    if(e->payload_offset==0){
      if(e->op_code==1&&!self.fragmented_)self.used_=0;
      else if(e->op_code!=0||!self.fragmented_){self.fail("invalid_frame");return;}
      self.fragmentOffset_=0;self.fragmentLength_=e->payload_len;
    }
    if(size_t(e->payload_offset)!=self.fragmentOffset_||size_t(e->payload_len)!=self.fragmentLength_||size_t(e->data_len)>maxFrame-self.used_){self.fail("frame_limit");return;}
    memcpy(self.buffer_+self.used_,e->data_ptr,e->data_len);self.used_+=e->data_len;self.fragmentOffset_+=e->data_len;
    if(self.fragmentOffset_==self.fragmentLength_){self.fragmented_=!e->fin;if(e->fin){self.buffer_[self.used_]=0;self.message();self.used_=0;}}
  }
  static uint32_t le32(const uint8_t* p){return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;}
  static bool gzip(const uint8_t* in,size_t size,uint8_t* out,size_t& outSize) {
    if(size<18 || in[0]!=0x1f || in[1]!=0x8b || in[2]!=8 || (in[3]&0xe0))return false;
    size_t pos=10, end=size-8;const unsigned flags=in[3];
    if(flags&4){if(pos+2>end)return false;size_t len=in[pos]|size_t(in[pos+1])<<8;pos+=2;if(len>end-pos)return false;pos+=len;}
    for(unsigned flag:{8u,16u})if(flags&flag){while(pos<end&&in[pos])++pos;if(pos>=end)return false;++pos;}
    if(flags&2){if(pos+2>end|| (lgfx_mz_crc32(0,in,pos)&0xffff)!=(in[pos]|uint32_t(in[pos+1])<<8))return false;pos+=2;}
    const size_t expected=le32(in+size-4);if(!expected||expected>maxXml||pos>=end)return false;
#if PIXOVUE_CELLULAR
    // The convenience inflater places its entire Huffman workspace on the
    // WebSocket task stack. Keep that workspace in PSRAM on cellular builds.
    auto* inflater=static_cast<lgfx_tinfl_decompressor*>(
        heap_caps_malloc(sizeof(lgfx_tinfl_decompressor),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!inflater)return false;
    lgfx_tinfl_init(inflater);
    size_t inputSize=end-pos, n=expected;
    const auto status=lgfx_tinfl_decompress(inflater,in+pos,&inputSize,out,out,&n,
                                           TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
    heap_caps_free(inflater);
    if(status!=TINFL_STATUS_DONE||inputSize!=end-pos)return false;
#else
    const size_t n=lgfx_tinfl_decompress_mem_to_mem(out,expected,in+pos,end-pos,0);
#endif
    if(n!=expected||lgfx_mz_crc32(0,out,n)!=le32(in+size-8))return false;
    outSize=n;return true;
  }
  void message() {
    JsonDocument doc;
    if(deserializeJson(doc,buffer_,used_,DeserializationOption::NestingLimit(12))){fail("invalid_json");return;}
    const char* type=doc["type"]|"";
    if(!strcmp(type,"ping")){
      const char* ping=doc["pingId"]|"";if(!*ping||strlen(ping)>64){fail("invalid_ping");return;}
      JsonDocument pong;pong["type"]="pong";pong["pingId"]=ping;char bytes[180];size_t n=serializeJson(pong,bytes,sizeof bytes);
      if(esp_websocket_client_send_text(client_,bytes,n,pdMS_TO_TICKS(500))!=int(n))fail("pong_failed");
      return;
    }
    if(!strcmp(type,"pong")){
      const uint32_t outstanding=pingOutstanding_.load();
      char expected[32];snprintf(expected,sizeof(expected),"pixovue-%lu",static_cast<unsigned long>(outstanding));
      if(outstanding&&!strcmp(doc["pingId"]|"",expected)){
        lastAppPong_=clock_.load();pingOutstanding_=0;
      }
      return;
    }
    if(!strcmp(type,"start")){
      const auto formats=doc["formats"].as<JsonArrayConst>();
      bool xml=false, validFormats=!formats.isNull();
      for(auto f:formats){const char* value=f|"";xml|=!strcmp(value,"xml");validFormats&=!strcmp(value,"xml")||!strcmp(value,"a/n")||!strcmp(value,"binary");}
      if(subscribed_||!xml||!validFormats||strcmp(doc["test"]|"","no")||!expectedSubscription(doc.as<JsonObjectConst>())){fail("subscription_incomplete");return;}
      lastPing_=clock_.load();subscribed_=true;if(state_)state_(context_,true,"receiving");return;
    }
    if(!strcmp(type,"error")){fail("upstream_error");return;}
    if(strcmp(type,"data")||!subscribed_)return;
    const char* telegram=doc["head"]["type"]|"", *id=doc["id"]|"", *classification=doc["classification"]|"";
    if(!doc["head"]["test"].is<bool>()||doc["head"]["test"].as<bool>()||strcmp(doc["format"]|"","xml")||!*id||strlen(id)>128)return;
    const bool warning=!strcmp(telegram,"VXSE43")&&!strcmp(classification,"eew.warning");
    const bool forecast=!strcmp(telegram,"VXSE45")&&!strcmp(classification,"eew.forecast");
    const bool seismic=(!strcmp(telegram,"VXSE51")||!strcmp(telegram,"VXSE52")||!strcmp(telegram,"VXSE53")||!strcmp(telegram,"VXSE61")||!strcmp(telegram,"VTSE41")||!strcmp(telegram,"VTSE51")||!strcmp(telegram,"VTSE52"))&&!strcmp(classification,"telegram.earthquake");
    if(!warning&&!forecast&&!seismic)return;
    const char* encoding=doc["encoding"]|"",*compression=doc["compression"]|"",*body=doc["body"]|"";
    size_t n=strlen(body);if(!n)return;
    if(!strcmp(encoding,"utf-8")&&doc["compression"].isNull()){if(data_){lastData_=clock_.load();data_(context_,telegram,id,reinterpret_cast<const uint8_t*>(body),n);}return;}
    if(strcmp(encoding,"base64")){fail("unsupported_encoding");return;}
    auto* compressed=static_cast<uint8_t*>(heap_caps_malloc(n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!compressed){fail("memory");return;}
    size_t decoded=0;
    if(mbedtls_base64_decode(compressed,n,&decoded,reinterpret_cast<const unsigned char*>(body),n)!=0){heap_caps_free(compressed);fail("invalid_base64");return;}
    if(doc["compression"].isNull()){if(data_){lastData_=clock_.load();data_(context_,telegram,id,compressed,decoded);}}
    else if(!strcmp(compression,"gzip")){
      auto* xml=static_cast<uint8_t*>(heap_caps_malloc(maxXml,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));size_t size=0;
      if(xml&&gzip(compressed,decoded,xml,size)){if(data_){lastData_=clock_.load();data_(context_,telegram,id,xml,size);}}else fail("invalid_gzip");heap_caps_free(xml);
    }else fail("unsupported_compression");
    heap_caps_free(compressed);
  }
  void cleanup(){free(url_);url_=nullptr;heap_caps_free(buffer_);buffer_=nullptr;used_=fragmentLength_=fragmentOffset_=0;fragmented_=false;failed_=subscribed_=failureClaimed_=false;pingOutstanding_=0;}
#if PIXOVUE_CELLULAR
  pixovue::cellular::Binding route_{};
#endif
  void* context_;DataCallback data_;StateCallback state_;
  esp_websocket_client_handle_t client_=nullptr;
  std::atomic<bool> subscribed_{false},failed_{false},failureClaimed_{false};
  std::atomic<const char*> firstFailure_{"none"},latestFailure_{"none"};
  std::atomic<uint32_t> clock_{0},lastAppPong_{0},lastData_{0},pingOutstanding_{0};
  uint32_t pingSequence_=0,pingSent_=0;
  std::atomic<uint32_t> lastPing_{0};
  char* url_=nullptr;char* buffer_=nullptr;size_t used_=0,fragmentOffset_=0,fragmentLength_=0;bool fragmented_=false;
};
}
