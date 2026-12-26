// Included only in the standalone host audit. No firmware assets or network.
#pragma once
#if __has_include("HomeServicesRender.hpp")
#include "HomeServicesRender.hpp"
#define SERVICES_CURRENT 1
#else
#define SERVICES_CURRENT 0
#endif
namespace services_preview {
inline bool scaled(const Preview& p,const std::string& path,int scale) {
  png_image image{};
  image.version=PNG_IMAGE_VERSION; image.width=p.W/scale; image.height=p.H/scale; image.format=PNG_FORMAT_RGB;
  std::vector<uint8_t> pixels;
  pixels.reserve(image.width*image.height*3);
  for(int y=0;y<p.H;y+=scale)for(int x=0;x<p.W;x+=scale){
    unsigned r=0,g=0,b=0;
    for(int j=0;j<scale;++j)for(int i=0;i<scale;++i){
      const auto color=p.pixels[(y+j)*p.W+x+i];
      r+=color.r;g+=color.g;b+=color.b;
    }
    for(auto component:{r,g,b})pixels.push_back(component/(scale*scale));
  }
  return png_image_write_to_file(&image,path.c_str(),0,pixels.data(),0,nullptr)!=0;
}
inline bool capture(const std::string& input,const std::string& output) {
  constexpr int64_t now=1798260060;
  std::ofstream stats(output+"/render.csv");
  stats<<"file,host_render_us,render_data_bytes,png_bytes\n";
  std::vector<std::string> cases={"Journey","Cost","Cost-Small","Journey-Zero"};
#if SERVICES_CURRENT
  using namespace home_services;
  JourneyV2 journey;CostV2 cost;MyInfraV2 infra;ElevationProfile altitude;
  const auto load=[&](const char* name,auto& data,auto decode){
    const auto body=readFile(input+"/"+name+".json");
    if(body.size()>32768||!decode(reinterpret_cast<const uint8_t*>(body.data()),body.size(),now,data)){
      std::cerr<<"Invalid Worker fixture "<<name<<'\n';return false;
    }
    return true;
  };
  if(!load("journey",journey,decodeJourneyV2)||!load("cost",cost,decodeCostV2)||
     !load("infra",infra,decodeMyInfraV2)||!load("altitude",altitude,decodeElevationV2))return false;
  for(auto name:{"JourneyAltitude","MyInfra","Rotation","MyInfra-Expired","Journey-Missing",
                 "Cost-Large","Cost-Missing","JourneyAltitude-Missing",
                 "Journey-Logger","Journey-History","Journey-Map","Cost-Providers","Cost-Evaluation",
                 "Cost-History","MyInfra-List","MyInfra-Service"})cases.emplace_back(name);
#else
  (void)input;
#endif
  for(const auto& name:cases)for(bool low:{false,true})for(bool dark:{false,true})for(bool notice:{false,true}){
    Preview p(low);
    auto d=observations_preview::classicSample();
    d.nowEpoch=now;
    d.theme=dark?Theme::Dark:Theme::Light;
    d.journey="合成地点";d.journeyObserved="13:41 更新";d.journeyRouteStatus="available";
    d.journeyDistanceValid=name!="Journey-Missing";
    d.journeyDistanceKm=name=="Journey-Zero"?0:328.4;
    d.journeyPath={{120,820},{210,760},{250,630},{380,680},{465,580},{470,390},
                   {-1,-1},{540,330},{645,290},{700,310},{865,190}};
    if(!d.journeyDistanceValid||d.journeyDistanceKm==0)d.journeyPath.clear();
    d.costValid=name!="Cost-Missing";d.costDate="2026-12-26";d.costMonth="2026-12";
    d.costObserved="13:41";d.todayUsd=name=="Cost-Small"?.00001:name=="Cost-Large"?1234567.89:3.82;
    d.monthUsd=104.27;d.todayCalls=81;d.monthCalls=2443;
    SceneId scene=name.find("Cost")==0?SceneId::Cost:SceneId::Journey;
    size_t bytes=sizeof(Data);
    const auto started=std::chrono::steady_clock::now();
#if SERVICES_CURRENT
    const auto isInfra=name.find("MyInfra")==0;
    if(isInfra)scene=SceneId::MyInfra;
    home::background(p,name=="Rotation"||scene==SceneId::Journey?home::Tone::Green:home::Tone::Blue,dark);
    v2::Ui ui;
    ui.nowEpoch=now;ui.elevationEnabled=true;ui.costBudgetUsd=200;
    if(name=="Rotation"){
      v2::RotationView view{SmartProfile::Work,true,true,"16:41","",{"自分のサービス","API費用","市場","室内"},4};
      v2::rotation(p,view,notice);bytes=sizeof(view);
    }else if(isInfra){
      if(name=="MyInfra-List")ui.page=v2::Page::MyInfraAttention;
      if(name=="MyInfra-Service")ui.page=v2::Page::MyInfraService;
      v2::myInfra(p,&infra,name=="MyInfra-Expired"?now+901:now,ui,notice);bytes+=sizeof(infra);
    }else if(name.find("JourneyAltitude")==0){
      ui.page=v2::Page::JourneyAltitude;
      v2::journeyAltitude(p,name=="JourneyAltitude"?&altitude:nullptr,ui,notice);
      bytes+=sizeof(altitude);
    }else if(scene==SceneId::Cost){
      if(name=="Cost-History")ui.page=v2::Page::CostHistory;
      if(name=="Cost-Providers")ui.page=v2::Page::CostProviders;
      if(name=="Cost-Evaluation")ui.page=v2::Page::CostEvaluation;
      v2::cost(p,d,d.costValid&&d.todayUsd==3.82?&cost:nullptr,ui,notice);bytes+=sizeof(cost);
    }else {
      if(name=="Journey-Logger")ui.page=v2::Page::JourneyLogger;
      if(name=="Journey-History")ui.page=v2::Page::JourneyHistory;
      if(name=="Journey-Map")ui.page=v2::Page::JourneyMap;
      v2::journey(p,d,d.journeyDistanceValid&&d.journeyDistanceKm>0?&journey:nullptr,ui,notice);
      bytes+=sizeof(journey);
    }
#else
    if(!renderHome(p,scene,d,notice))return false;
#endif
    const auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(
      std::chrono::steady_clock::now()-started).count();
    StatusOverlayState status;
    status.home=true;status.showTime=true;status.time=d.time;
    status.wifiConnected=true;status.wifiBars=4;status.batteryPercent=86;
    drawStatusOverlay(p,status,p.W,p.H);
    if(notice){
      p.rect(0,755,p.W,45,rgb(0x101a26));
      p.text(24,787,25,"訓練　気象情報",rgb(0xe6edf4));
    }
    p.text(1216,notice?739:757,20,"合成データ",home::caution,true);
    const auto stem=name+(dark?"-dark":"-light")+(low?"-rgb565":"-rgb888")+(notice?"-notice":"");
    const auto path=output+"/"+stem;
    if(!p.save(path+".png")||!scaled(p,path+"-640.png",2)||!scaled(p,path+"-320.png",4))return false;
    stats<<stem<<".png,"<<elapsed<<','<<bytes<<','<<std::filesystem::file_size(path+".png")<<'\n';
  }
  return bool(stats);
}
} // namespace services_preview
