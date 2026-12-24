#pragma once
#include <expat.h>
#include <cstring>
#include <cstdint>
#include <string>
#include <vector>
#include "AmbientData.hpp"
#include "EewState.hpp"

namespace pixovue::eew {
struct ParsedTelegram {
  Update update{};
  std::vector<std::string> regions;
  std::string hypocenter;
  bool valid=false;
};
namespace detail {
constexpr char rootNs[]="http://xml.kishou.go.jp/jmaxml1/";
constexpr char headNs[]="http://xml.kishou.go.jp/jmaxml1/informationBasis1/";
constexpr char bodyNs[]="http://xml.kishou.go.jp/jmaxml1/body/seismology1/";
struct Node {std::string name, ns, text, type;};
struct Prediction {std::string code, from, to;};
struct Xml {
  XML_Parser parser=nullptr;
  std::vector<Node> stack;
  ParsedTelegram out;
  std::vector<Prediction> predictions;
  Prediction prediction;
  bool bad=false, root=false, body=false, warningAreas=false, forecastAreas=false, hypothetical=false;
  size_t nodes=0;
  std::string report,event,serial,title,headTitle,status,kind,infoKind,itemKind,nextAdvisory;
  std::vector<std::string> itemCodes;
  void reject(){bad=true;XML_StopParser(parser,XML_FALSE);}
  bool path(std::initializer_list<const char*> names) const {
    if(stack.size()!=names.size())return false;
    size_t i=0;for(auto name:names)if(stack[i++].name!=name)return false;
    return true;
  }
};
inline void start(void* data,const XML_Char* name,const XML_Char** attributes){
  auto& x=*static_cast<Xml*>(data);
  if(x.stack.size()>=32||++x.nodes>12000){x.reject();return;}
  Node c;const char* sep=strchr(name,' ');
  if(sep){c.ns.assign(name,sep-name);c.name=sep+1;}else c.name=name;
  for(;attributes&&*attributes;attributes+=2){if(!strcmp(attributes[0],"type"))c.type=attributes[1];if(c.type.size()>128){x.reject();return;}}
  if(x.stack.empty()) {if(c.name!="Report"||c.ns!=rootNs){x.reject();return;}x.root=true;}
  x.stack.push_back(std::move(c));
  if(x.path({"Report","Body"})){if(x.stack.back().ns!=bodyNs){x.reject();return;}x.body=true;}
  if(x.path({"Report","Head","Headline","Information","Item"})){x.itemKind.clear();x.itemCodes.clear();}
  if(x.path({"Report","Head","Headline","Information"})&&x.stack.back().ns==headNs&&x.stack.back().type=="緊急地震速報（細分区域）")x.warningAreas=true;
  if(x.path({"Report","Body","Intensity","Forecast","Pref","Area"})){x.prediction={};x.forecastAreas=true;}

}
inline void chars(void* data,const XML_Char* s,int n){
  auto& x=*static_cast<Xml*>(data);if(x.stack.empty())return;
  if(x.stack.back().text.size()+size_t(n)>4096){x.reject();return;}x.stack.back().text.append(s,n);
}
inline void end(void* data,const XML_Char*){
  auto& x=*static_cast<Xml*>(data);if(x.stack.empty()){x.reject();return;}
  const auto& c=x.stack.back();
  if(c.ns==rootNs){if(x.path({"Report","Control","Title"}))x.title=c.text;else if(x.path({"Report","Control","Status"}))x.status=c.text;}
  if(c.ns==headNs){
    if(x.path({"Report","Head","Title"}))x.headTitle=c.text;
    else if(x.path({"Report","Head","ReportDateTime"}))x.report=c.text;
    else if(x.path({"Report","Head","EventID"}))x.event=c.text;
    else if(x.path({"Report","Head","Serial"}))x.serial=c.text;
    else if(x.path({"Report","Head","InfoType"}))x.kind=c.text;
    else if(x.path({"Report","Head","InfoKind"}))x.infoKind=c.text;
    else if(x.path({"Report","Head","Headline","Information","Item","Kind","Code"}))x.itemKind=c.text;
    else if(x.path({"Report","Head","Headline","Information","Item"})&&x.stack[3].type=="緊急地震速報（細分区域）"){
      if(x.itemKind=="31")x.out.regions.insert(x.out.regions.end(),x.itemCodes.begin(),x.itemCodes.end());
      else x.warningAreas=false;
    }
    else if(x.path({"Report","Head","Headline","Information","Item","Areas","Area","Code"})&&x.stack[3].type=="緊急地震速報（細分区域）"){
      if(c.text.size()!=3||c.text.find_first_not_of("0123456789")!=std::string::npos||x.itemCodes.size()>=200){x.reject();return;}
      x.itemCodes.push_back(c.text);
    }
  }
  if(c.ns==bodyNs){
    if(x.path({"Report","Body","Earthquake","Hypocenter","Area","Name"}))x.out.hypocenter=c.text.substr(0,120);
    else if(x.path({"Report","Body","Earthquake","Condition"}))x.hypothetical=c.text=="仮定震源要素";
    else if(x.path({"Report","Body","NextAdvisory"}))x.nextAdvisory=c.text;
    else if(x.path({"Report","Body","Intensity","Forecast","Pref","Area","Code"}))x.prediction.code=c.text;
    else if(x.path({"Report","Body","Intensity","Forecast","Pref","Area","ForecastInt","From"}))x.prediction.from=c.text;
    else if(x.path({"Report","Body","Intensity","Forecast","Pref","Area","ForecastInt","To"}))x.prediction.to=c.text;
    else if(x.path({"Report","Body","Intensity","Forecast","Pref","Area"})){
      if(x.predictions.size()>=200||x.prediction.code.size()!=3||x.prediction.code.find_first_not_of("0123456789")!=std::string::npos){x.reject();return;}
      x.predictions.push_back(x.prediction);
    }
  }
  x.stack.pop_back();
}
inline void doctype(void* data,const XML_Char*,const XML_Char*,const XML_Char*,int){static_cast<Xml*>(data)->reject();}
inline bool epoch(const std::string& input,int64_t& result){
  if(input.size()==20)return ambient::isoEpoch(input.c_str(),result);
  if(input.size()!=25||input.substr(19)!="+09:00")return false;
  if(!ambient::isoEpoch((input.substr(0,19)+"Z").c_str(),result))return false;
  result-=9*3600;return true;
}
}
inline ParsedTelegram parseTelegram(const uint8_t* data,size_t length,const char* type,const char* telegramId,
                                     const std::vector<std::string>& subscribed,int64_t now){
  ParsedTelegram invalid{};
  if(!data||!length||length>256*1024||!type||!telegramId)return invalid;
  const bool warning=!strcmp(type,"VXSE43"),forecast=!strcmp(type,"VXSE45");if(!warning&&!forecast)return invalid;
  detail::Xml x;XML_Parser p=XML_ParserCreateNS(nullptr,' ');if(!p)return invalid;x.parser=p;
  XML_SetUserData(p,&x);XML_SetElementHandler(p,detail::start,detail::end);XML_SetCharacterDataHandler(p,detail::chars);XML_SetStartDoctypeDeclHandler(p,detail::doctype);
  const bool ok=XML_Parse(p,reinterpret_cast<const char*>(data),int(length),XML_TRUE)==XML_STATUS_OK&&!x.bad;XML_ParserFree(p);
  const char* title=warning?"緊急地震速報（警報）":"緊急地震速報（地震動予報）";
  int64_t ep=0;
  if(!ok||!x.root||!x.body||x.title!=title||x.headTitle!=title||x.infoKind!="緊急地震速報"||
     !detail::epoch(x.report,ep)||ep>now||x.event.size()!=14||x.event.find_first_not_of("0123456789")!=std::string::npos||
     x.serial.empty()||x.serial.size()>9||x.serial.find_first_not_of("0123456789")!=std::string::npos||
     (x.kind!="発表"&&x.kind!="訂正"&&x.kind!="取消"))return invalid;
  auto& u=x.out.update;u.eventId=x.event;u.telegramId=telegramId;u.serial=strtoul(x.serial.c_str(),nullptr,10);if(!u.serial)return invalid;
  u.reportEpoch=ep;u.live=true;u.trusted=true;u.training=x.status!="通常";u.kind=warning?Kind::Warning:Kind::Forecast;
  u.cancel=x.kind=="取消";u.correction=x.kind=="訂正";u.final=x.nextAdvisory.find("最終報")!=std::string::npos;u.target=Target::Unknown;u.reliable=false;
  if(x.hypothetical)x.out.hypocenter.clear();
  if(warning&&x.warningAreas&&!x.out.regions.empty()&&!subscribed.empty()){
    u.target=Target::Out;for(auto& code:x.out.regions)for(auto& want:subscribed)if(code==want)u.target=Target::In;
  }
  if(forecast&&x.forecastAreas&&!subscribed.empty()){
    u.target=Target::Out;int rank=-1;
    for(auto& prediction:x.predictions)for(auto& want:subscribed)if(prediction.code==want){
      u.target=Target::In;int r=intensityRank(prediction.from);if(r>rank){rank=r;u.forecastIntensity=prediction.from;}
    }
    // DMDATA documents that one-station reports omit official intensity predictions.
    // Require an explicit regional forecast with a valid lower and upper intensity.
    for(const auto& prediction:x.predictions)for(const auto& want:subscribed)if(prediction.code==want && intensityRank(prediction.from)>=0 && intensityRank(prediction.to)>=intensityRank(prediction.from))u.reliable=true;
  }
  x.out.valid=true;return x.out;
}
}
