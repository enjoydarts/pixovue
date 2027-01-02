#pragma once
#include "HomeRender.hpp"
#include "SmartSettingsControls.hpp"
#include "SettingsLabels.hpp"
#include "ObservatoryStyle.hpp"

namespace pixovue::settings_style {
inline constexpr Color ink=rgb(0xf1f0e9), muted=rgb(0xbcc7c1), faint=rgb(0x82918a);
inline constexpr Color accent=rgb(0xd4b887), surface=rgb(0x111a1a), selected=rgb(0x20302b);
inline constexpr Color rule=rgb(0x2a3833), secondary=rgb(0x93c0b2), warning=rgb(0xe8c18d);

inline void panel(Canvas& c,int x,int y,int w,int h,Color color) {
  if(color.r!=surface.r||color.g!=surface.g||color.b!=surface.b)c.rect(x,y,w,h,color);
  c.rect(x,y+h-1,w,1,rule);
}

inline int pageNumber(int page) {
  for(size_t i=0;i<settings_navigation::kPageOrder.size();++i)
    if(settings_navigation::kPageOrder[i]==page)return int(i)+1;
  return 0;
}

inline constexpr const char* titles[]={
  "表示順・時間 1 / 2","画面・夜間・連携","描画品質","チャイム","防災情報",
  "緊急地震速報の音","津波の音","ファームウェア更新","スマートローテーション",
  "スマート判定ルール","日常モニター設定","表示順・時間 2 / 2","設定メニュー","Gallery","宇宙天気通知","通信","位置情報"};

inline constexpr Color background=rgb(0x0b1112);

inline void sectionHeader(Canvas& c,std::string_view title,std::string_view subtitle) {
  const int width=c.width()-96;
  c.fill(background);
  home::label(c,48,64,width,title,32,ink);
  home::label(c,48,105,width,subtitle,24,muted);
  c.rect(48,123,width,1,rule);
}

inline void header(Canvas& c,int page) {
  if(page==7)sectionHeader(c,"システム",titles[page]);
  else if(page==15)sectionHeader(c,"通信","Wi-Fi / LTE ・ 通信");
  else if(page==16)sectionHeader(c,"位置情報","GNSS ・ 端末内の位置情報");
  else sectionHeader(c,"設定",page==13?"ギャラリー":titles[page]);
}

template<class Rect>
inline void control(Canvas& c,Rect box,std::string_view title,Color color=accent,bool split=false) {
  if(split)c.rect(box.x,box.y+12,1,box.h-24,rule);
  const auto text=uitext::fitText(title,box.w-16,25,16,0);
  c.text(box.x+box.w/2,box.y+box.h/2+9,text.size,text.value,color,false,true);
}

inline constexpr int menuPages[]={0,1,2,3,4,5,6,8,9,10,13,14,15,16,7};

inline constexpr home::Rect menuChoice(bool portrait,size_t index) {
  const int column=int(index/8),row=int(index%8);
  return portrait?home::Rect{48+column*372,157+row*88,332,74}
                 :home::Rect{48+column*612,158+row*57,572,52};
}

inline constexpr Point menuTarget(size_t index) {
  if(index>=std::size(menuPages))return {-1,-1};
  for(size_t i=0;i<settings_navigation::kPageOrder.size();++i){
    if(settings_navigation::menuPageAt(i)!=menuPages[index])continue;
    const auto box=settings_navigation::menuTile(i);
    return {box.x+box.w/2,box.y+box.h/2};
  }
  return {-1,-1};
}

inline std::string_view menuCaption(size_t index) {
  return index==0?"表示順・時間":menuPages[index]==13?"ギャラリー":titles[menuPages[index]];
}

inline void menu(Canvas& c,bool portrait) {
  for(size_t i=0;i<std::size(menuPages);++i){
    const auto box=menuChoice(portrait,i);
    c.rect(box.x,box.y,box.w,1,rule);
    home::label(c,box.x+7,box.y+box.h/2+8,box.w-49,menuCaption(i),24,ink);
    const int x=box.x+box.w-17,y=box.y+box.h/2;
    c.line({x-6,y-7},{x,y},accent,2);
    c.line({x,y},{x-6,y+7},accent,2);
  }
}

inline void row(Canvas& c,int y,std::string_view name,std::string_view value,
                int x=80,int right=1200,Color color=accent) {
  const bool toggle=value=="ON"||value=="OFF";
  const bool on=value=="ON";
  c.text(x,y,26,name,ink);
  c.text(toggle?right-54:right,y,25,toggle?(on?"オン":"オフ"):value,toggle?(on?secondary:muted):color,true);
  if(toggle){
    c.rect(right-42,y-10,36,3,on?secondary:rule);
    c.circle({on?right-6:right-42,y-9},8,on?secondary:faint);
  }
  c.rect(x,y+20,right-x,1,rule);
}

enum class FooterAction { Save, Discard, Back, Previous, Next, Check, Install, Locate, Coordinates, None };
struct FooterItems {
  std::array<FooterAction,5> actions{};
  unsigned count=0;
};

inline constexpr FooterItems footerItems(int page) {
  using A=FooterAction;
  switch(page){
    case 0:case 11:return {{A::Previous,A::Save,A::Next,A::Back},4};
    case 7:return {{A::Check,A::Install,A::Back},3};
    case 8:case 9:return {{A::Save,A::Back,A::Discard},3};
    case 12:return {{A::Discard},1};
    case 15:return {{A::Save,A::Back},2};
    case 16:return {{A::Locate,A::Coordinates,A::Save,A::Back},4};
    default:return {{A::Save,A::Discard,A::Back,A::Previous,A::Next},5};
  }
}

inline constexpr bool compactFooter(int page) {
  return page==0||page==7||page==8||page==9||page==11||page==12||page==15||page==16;
}

inline constexpr home::Rect footerRow(bool portrait,int page) {
  return {48,portrait?(compactFooter(page)?1122:1148):(compactFooter(page)?670:720),
          portrait?704:1184,66};
}

inline constexpr home::Rect footerBox(bool portrait,int page,unsigned index) {
  const auto row=footerRow(portrait,page);
  const auto count=footerItems(page).count;
  const int left=int(index)*row.w/int(count),right=int(index+1)*row.w/int(count);
  return {row.x+left,row.y,right-left,row.h};
}

inline bool footerEnabled(int page,FooterAction action) {
  const auto n=pageNumber(page);
  return !(action==FooterAction::Previous&&n<=1)&&
         !(action==FooterAction::Next&&n>=static_cast<int>(settings_navigation::kPageOrder.size()));
}

inline std::string_view footerCaption(int page,FooterAction action) {
  using A=FooterAction;
  switch(action){
    case A::Save:return "保存";
    case A::Discard:return page==12?"閉じる":"破棄";
    case A::Back:return "戻る";
    case A::Previous:return "前へ";
    case A::Next:return "次へ";
    case A::Check:return "確認";
    case A::Install:return "更新する";
    case A::Locate:return "一度だけ測位";
    case A::Coordinates:return "座標表示";
    default:return "";
  }
}

inline constexpr Point footerTarget(FooterAction action) {
  using A=FooterAction;
  switch(action){
    case A::Save:return {settings_navigation::kFooterX[0]+10,748};
    case A::Discard:return {settings_navigation::kFooterX[1]+10,748};
    case A::Back:return {settings_navigation::kFooterX[2]+10,748};
    case A::Previous:return {settings_navigation::kFooterX[3]+10,748};
    case A::Next:return {settings_navigation::kFooterX[4]+10,748};
    case A::Check:return {home::update::check.x+20,home::update::check.y+20};
    case A::Install:return {home::update::install.x+20,home::update::install.y+20};
    case A::Locate:return {930,241};
    case A::Coordinates:return {930,377};
    default:return {-1,-1};
  }
}

inline FooterAction footerAt(bool portrait,int page,int x,int y) {
  const auto items=footerItems(page);
  for(unsigned i=0;i<items.count;++i)
    if(footerBox(portrait,page,i).contains(x,y)&&footerEnabled(page,items.actions[i]))return items.actions[i];
  return FooterAction::None;
}

inline void footer(Canvas& c,int page,const char* notice,bool portrait=false) {
  const auto row=footerRow(portrait,page);
  const int width=c.width()-96;
  const auto items=footerItems(page);
  c.rect(48,row.y-5,width,1,rule);
  for(unsigned i=0;i<items.count;++i) {
    const auto action=items.actions[i];
    const auto box=footerBox(portrait,page,i);
    if(action==FooterAction::Check||action==FooterAction::Install)continue;
    const bool enabled=footerEnabled(page,action);
#if defined(PIXOVUE_PORTRAIT_PREVIEW)
    if(enabled)c.traceAction(box.x,box.y,box.w,box.h,footerCaption(page,action));
#endif
    control(c,box,footerCaption(page,action),enabled?accent:faint,i>0);
  }
  std::string_view text=notice&&*notice?notice:"";
  if(text.empty())switch(page){
    case 0:case 11:text="変更は保存後に適用";break;
    case 7:text="実行は署名・検証・既存の安全条件に従います";break;
    case 8:text="保存すると切替方式を適用します";break;
    case 12:text="Pixovue D1001";break;
    case 15:text="通信量は端末推定値・請求量ではありません";break;
    case 16:text="座標は明示操作時のみ表示・端末外へ送信しません";break;
    default:break;
  }
  if(!text.empty())home::label(c,48,compactFooter(page)?(portrait?1228:773):row.y-13,width,text,19,notice&&*notice?warning:faint);
}

inline constexpr home::Rect otaRollbackChoice(bool portrait) {
  return portrait?home::Rect{458,634,294,70}:home::Rect{942,491,290,47};
}

inline constexpr home::Rect otaStopChoice(bool portrait) {
  return portrait?home::Rect{48,972,704,66}:home::Rect{830,604,402,54};
}

inline constexpr home::Rect locationModeChoice(bool portrait) {
  return {48,154,portrait?704:1184,portrait?94:62};
}

inline constexpr home::Rect locationStopChoice(bool portrait) {
  return portrait?home::Rect{48,985,362,64}:home::Rect{48,608,301,52};
}

inline Point landscapeNavigation(int page,int x,int y) {
  if(y>=footerRow(false,page).y)return footerTarget(footerAt(false,page,x,y));
  if(page==7){
    if(otaRollbackChoice(false).contains(x,y))return {home::update::rollback.x+20,home::update::rollback.y+20};
    if(otaStopChoice(false).contains(x,y))return {home::update::stop.x+20,home::update::stop.y+20};
    return {-1,-1};
  }
  if(page==16){
    if(locationModeChoice(false).contains(x,y))return {930,173};
    if(locationStopChoice(false).contains(x,y))return {930,309};
    return {-1,-1};
  }
  if(page==settings_navigation::kMenuPage){
    for(size_t i=0;i<std::size(menuPages);++i)if(menuChoice(false,i).contains(x,y))return menuTarget(i);
    return {-1,-1};
  }
  // Remaining taps keep their screen coordinates for the page-specific handlers.
  return {x,y};
}

inline constexpr home::Rect discardChoice(bool portrait,bool discard) {
  const int half=(portrait?704:1184)/2;
  return {48+(discard?half:0),portrait?1120:698,half,66};
}

inline void emptyState(Canvas& c,std::string_view title,std::string_view subtitle,
                       std::string_view message,std::string_view details) {
  sectionHeader(c,title,subtitle);
  const bool portrait=c.height()>c.width();
  const int center=c.width()/2, y=portrait?420:290, width=c.width()-124;
  const int radius=50;
  c.circle({center,y},radius,accent);
  c.circle({center,y},radius-2,background);
  c.rect(center+radius-7,y-18,12,36,background);
  c.rect(center-15,y-1,30,2,muted);
  const auto fit=uitext::fitText(message,width,46,27,0);
  c.text(center,y+146,fit.size,fit.value,ink,false,true);
  const auto lines=uitext::wrapPixels(details,width,26,3);
  for(size_t i=0;i<lines.size();++i)home::label(c,64,y+204+int(i)*36,width,lines[i],26,muted);
}

inline void discardDialog(Canvas& c,bool portrait) {
  emptyState(c,"設定","変更破棄確認","変更を破棄しますか？",
             "保存していない変更のみ破棄されます。既存の設定は維持されます。");
  const auto keep=discardChoice(portrait,false), discard=discardChoice(portrait,true);
  c.rect(48,keep.y-5,c.width()-96,1,rule);
  control(c,keep,"編集を続ける");
  control(c,discard,"破棄",accent,true);
}

inline constexpr home::Rect rotationChoice(int index,settings_navigation::RotationAction action) {
  const int local=index%settings_navigation::kRowsPerPage;
  const int x=48+(local/6)*614,y=158+(local%6)*79;
  using Action=settings_navigation::RotationAction;
  switch(action) {
    case Action::Toggle:return {x,y,306,68};
    case Action::Decrease:return {x+392,y,44,68};
    case Action::Increase:return {x+436,y,44,68};
    case Action::MoveUp:return {x+480,y,44,68};
    case Action::MoveDown:return {x+524,y,44,68};
    default:return {};
  }
}

inline constexpr settings_navigation::RotationHit rotationTouch(int x,int y,bool second) {
  using Action=settings_navigation::RotationAction;
  const int start=second?settings_navigation::kRowsPerPage:0;
  for(int i=start;i<start+settings_navigation::kRowsPerPage&&i<int(kRotationCount);++i)
    for(const auto action:{Action::Toggle,Action::Decrease,Action::Increase,Action::MoveUp,Action::MoveDown})
      if(rotationChoice(i,action).contains(x,y))return {i,action};
  return {};
}
inline constexpr int kChimeControlMinusX=620, kChimeControlPlusX=880;
inline constexpr int kChimeControlWidth=230, kChimeControlHeight=80;
inline constexpr int kChimeControlY[3]={230,320,410};
inline constexpr int kSpaceVolumeControlY[2]={430,505};
inline constexpr int kSpaceVolumeControlHeight=60;

struct Adjustment {
  int x,y,delta;
  static constexpr int w=116,h=60;
  constexpr bool contains(int px,int py)const{return px>=x&&px<x+w&&py>=y&&py<y+h;}
};
inline constexpr Adjustment adjustments[]={
  {304,134,-1},{448,134,1},{880,214,-1},{1024,214,1},
  {304,294,-1},{448,294,1},{880,294,-1},{1024,294,1}
};

inline constexpr home::Rect settingRow(int column,int row) {
  return {48+column*612,156+row*76,572,66};
}

inline constexpr home::Rect adjustmentBox(home::Rect row,bool more) {
  return {row.x+row.w-(more?50:112),row.y,48,row.h};
}

inline constexpr Point midpoint(home::Rect box) { return {box.x+box.w/2,box.y+box.h/2}; }

template<class T,size_t N>
inline void adjustRange(T& value,const int (&steps)[N],bool more) {
  const auto first=std::begin(steps),last=std::end(steps);
  if(more){
    const auto next=std::upper_bound(first,last,int(value));
    value=T(next==last?*first:*next);
  }else{
    const auto previous=std::lower_bound(first,last,int(value));
    value=T(previous==first?*(last-1):*(previous-1));
  }
}

inline home::Rect smartNumberRow(int page,bool portrait,int index) {
  if(portrait)return {36,152+index*76,728,64};
  return page==8?settingRow(index/6,index%6):settingRow(index/5,index%5);
}

inline bool adjustSmartAt(Settings& draft,int page,bool portrait,int x,int y) {
  const auto step=[&](int index,auto& value,const auto& steps){
    const auto box=smartNumberRow(page,portrait,index);
    for(bool more:{false,true}){
      if(!adjustmentBox(box,more).contains(x,y))continue;
      adjustRange(value,steps,more);
      return true;
    }
    return false;
  };
  auto& smart=draft.smartRotation;
  constexpr int streak[]={1,2,3,4},wait[]={300,600,900,1200,1500,1800};
  constexpr int outdoor[]={25,28,31},budget[]={0,5,10,20,50,100,200,500,1000};
  if(page==8)return step(8,smart.maxPriorityConsecutive,streak)||step(9,smart.maxStarvationSec,wait);
  if(page==9)return step(6,smart.outdoorForecastThreshold,outdoor)||step(9,draft.costBudgetUsd,budget);
  return false;
}

inline void flatRow(Canvas& c,home::Rect box,std::string_view title,std::string_view value,
                    bool adjustable=false,bool link=false) {
  c.rect(box.x,box.y,box.w,1,rule);
  const int y=box.y+43;
  home::label(c,box.x+8,y,box.w-187,title,24,ink);
  if(value=="ON"||value=="OFF"){
    const bool active=value=="ON";
    c.text(box.x+box.w-62,y,23,active?"オン":"オフ",active?secondary:muted,true);
    const int end=box.x+box.w-14;
    c.rect(end-31,y-9,31,3,active?secondary:rule);
    c.circle({active?end:end-31,y-8},8,active?secondary:faint);
  }else{
    const int right=box.x+box.w-(adjustable?128:link?42:12);
    const auto fit=uitext::fitText(value,adjustable?88:195,24,17,0);
    c.text(right,y,fit.size,fit.value,adjustable?ink:accent,true);
  }
  if(adjustable){
    control(c,adjustmentBox(box,false),"−");
    control(c,adjustmentBox(box,true),"＋");
  }
  if(link){
    const int x=box.x+box.w-17;
    c.line({x-6,y-14},{x,y-7},accent,2);
    c.line({x,y-7},{x-6,y},accent,2);
  }
}

inline constexpr bool reflowedPage(int page) {
  return page==1||page==5||page==6||page==8||page==9||page==10||page==13;
}

inline constexpr home::Rect galleryRow(bool portrait,int index) {
  const int column=index/8,row=index%8;
  return portrait?home::Rect{48+column*365,154+row*118,339,92}
                 :home::Rect{48+column*612,150+row*64,572,59};
}

inline constexpr Point gallerySettingPoint(int index) {
  if(index<7)return {250,170+index*75};
  const int provider=index-7;
  return {provider%2==0?700:970,182+(provider/2)*78};
}

inline constexpr home::Rect regionControl(home::Rect row,int index) {
  return {row.x+row.w-174+index*58,row.y,56,row.h};
}

inline constexpr home::Rect smartMode(bool enabled) {
  const auto row=settingRow(0,0);
  return {row.x+284+(enabled?143:0),row.y,140,row.h};
}

inline Point landscapeTouch(int page,int x,int y) {
  const auto adjustment=[&](home::Rect area,const auto& minus,const auto& plus) -> Point {
    if(adjustmentBox(area,false).contains(x,y))return {minus.x+12,minus.y+12};
    if(adjustmentBox(area,true).contains(x,y))return {plus.x+12,plus.y+12};
    return {-1,-1};
  };
  if(page==1){
    constexpr int index[]={0,-1,-1,2,4,6};
    constexpr Point left[]={ {-1,-1},{650,175},{300,248},{-1,-1},{-1,-1},{-1,-1} };
    constexpr Point right[]={ {300,410},{650,410},{300,480},{-1,-1},{300,650} };
    for(int i=0;i<6;++i) {
      const auto box=settingRow(0,i);
      if(box.contains(x,y))return index[i]>=0?adjustment(box,adjustments[index[i]],adjustments[index[i]+1]):left[i];
    }
    for(int i=0;i<5;++i)if(settingRow(1,i).contains(x,y))return right[i];
    return {-1,-1};
  }
  if(page==8){
    for(int i=0;i<2;++i)if(smartMode(i!=0).contains(x,y)){
      const auto box=smart_controls::mode[i].box;
      return {box.x+box.w/2,box.y+box.h/2};
    }
    for(int i=0;i<10;++i){
      if(!settingRow((i+1)/6,(i+1)%6).contains(x,y))continue;
      if(i==7||i==8)return {-1,-1};
      const auto box=smart_controls::rules[i].box;
      return {box.x+box.w/2,box.y+box.h/2};
    }
    return {-1,-1};
  }
  if(page==9){
    constexpr Point actions[]={{120,174},{680,174},{120,252},{680,252},{120,330},
        {680,330},{130,498},{250,570},{800,570},{800,480}};
    for(int i=0;i<int(std::size(actions));++i)if(settingRow(i/5,i%5).contains(x,y))return i==6||i==9?Point{-1,-1}:actions[i];
    return {-1,-1};
  }
  if(page==10){
    constexpr int oldY[]={180,260,340,420,500,580,660};
    constexpr int oldX[]={825,975,1095};
    for(int i=0;i<int(std::size(oldY));++i){
      const auto box=settingRow(i/4,i%4);
      if(!box.contains(x,y))continue;
      if(i!=1&&i!=2)return {100,oldY[i]};
      for(int action=0;action<3;++action)
        if(regionControl(box,action).contains(x,y))return {oldX[action],oldY[i]};
    }
    return {-1,-1};
  }
  if(page==13){
    for(int i=0;i<15;++i)if(galleryRow(false,i).contains(x,y))return gallerySettingPoint(i);
    return {-1,-1};
  }
  const bool tsunami=page==6;
  const int rows=tsunami?4:6;
  for(int i=0;i<rows*2;++i){
    const auto box=settingRow(i/rows,i%rows);
    if(!box.contains(x,y))continue;
    if(i<2)return {i==0?250:800,164};
    if(i<6){
      const int level=i-2,col=level%2,row=level/2;
      return adjustment(box,audio_controls::button(false,col,row),audio_controls::button(true,col,row));
    }
    if(tsunami||i>=10)return {i%2==0?250:800,552};
    return {i%2==0?250:800,i<8?408:490};
  }
  return {-1,-1};
}

struct State {
  bool chimeFailed=false, customWarning=false, eewEnabled=false, eewConnected=false;
  int bits=24;
  const char* api="未接続";
  const char* status="";
  bool scheduledNight=false;
  bool eewGap=false,eewSubscribing=false;
};

inline const char* settingsSceneLabel(SceneId id){
      static constexpr const char* labels[]={"時計","天気","週間予報","市場","室内","ニュース","移動","交通情報","月と太陽","Sifto 利用コスト","夜間","サービス稼働","世界の通信障害","通信実測","地球観測","屋外大気質","宇宙天気","鉄道運行","燃料価格","生活物価","外出環境","衛星画像","昼夜境界","ギャラリー","自分のサービス"};
      static_assert(std::size(labels)==kSceneCount);
      const auto index=static_cast<size_t>(id);return index<std::size(labels)?labels[index]:"不明";
}

inline void content(Canvas& c,int settingsPage_,const Settings& draft_,const bool* available_,State state) {
    const auto sub=muted;
    const auto enabledText=[](bool enabled){return enabled?"ON":"OFF";};
    const auto drawRotationRow=[&](int index){
      using Action=settings_navigation::RotationAction;
      const auto& entry=draft_.rotation[index];
      const auto base=rotationChoice(index,Action::Toggle);
      const bool ready=available_&&available_[static_cast<unsigned>(entry.id)];
      const int baseline=base.y+43;
      c.rect(base.x,base.y,570,1,rule);
      c.circle({base.x+12,base.y+35},6,entry.enabled?secondary:faint);
      home::label(c,base.x+28,baseline,272,settingsSceneLabel(entry.id),23,entry.enabled?ink:muted);
      c.text(base.x+384,baseline,22,std::to_string(entry.seconds)+"秒",muted,true);
      if(entry.enabled&&!ready)c.circle({base.x+286,base.y+38},3,warning);
      control(c,rotationChoice(index,Action::Decrease),"−");
      control(c,rotationChoice(index,Action::Increase),"＋");
      control(c,rotationChoice(index,Action::MoveUp),"↑",index>0?accent:faint);
      control(c,rotationChoice(index,Action::MoveDown),"↓",index+1<int(kRotationCount)?accent:faint);
    };
    if(settingsPage_==12){
      menu(c,false);
    } else if(settingsPage_==13){
      const auto& g=draft_.gallery;
      constexpr const char* themes[]={"Fine Art","Time Travel","Historical Atlas","Natural History","Vintage Design","Japanese Heritage","Mixed Gallery","世界の名画"};
      constexpr const char* modes[]={"美術館","没入","作品解説","歴史資料"};
      constexpr uint32_t intervals[]={60,300,900,1800,3600,10800,86400};
      constexpr const char* intervalNames[]={"1 分","5 分","15 分","30 分","1 時間","3 時間","24 時間"};
      const auto bounded=[](unsigned value,unsigned count){return value<count?value:0;};
      size_t intervalIndex=2;
      for(size_t i=0;i<std::size(intervals);++i)if(intervals[i]==g.artworkIntervalSeconds)intervalIndex=i;
      const char* labels[]={"Gallery","テーマ","表示モード","作品切替","日本語翻訳","AI解説","時計表示"};
      const char* values[]={enabledText(g.enabled),themes[bounded(static_cast<unsigned>(g.theme),std::size(themes))],
        modes[bounded(static_cast<unsigned>(g.viewMode),std::size(modes))],intervalNames[intervalIndex],
        enabledText(g.translateJapanese),enabledText(g.aiDescription),enabledText(g.showClock)};
      for(int i=0;i<7;++i)flatRow(c,galleryRow(false,i),labels[i],values[i]);
      constexpr const char* providers[]={"Europeana","Art Institute of Chicago","The Met","Cleveland Museum of Art",
          "Smithsonian","Japan Search","National Diet Library","Rijksmuseum"};
      for(int i=0;i<int(std::size(providers));++i)
        flatRow(c,galleryRow(false,i+7),providers[i],enabledText(g.providerMask&(1u<<i)));
      home::label(c,48,674,1184,"Galleryの画面切替は表示順設定で変更",21,sub);
    } else if(settingsPage_==14){
      const auto& a=draft_.spaceWeatherAlerts;
      row(c,170,"速報データ取得",enabledText(a.pollingEnabled));
      row(c,245,"画面割り込み",enabledText(a.visualInterruptEnabled));
      row(c,320,"夜間も取得",enabledText(a.nightPolling));
      row(c,395,"速報チャイム",enabledText(a.soundEnabled));
      row(c,470,"通常時の音量",std::to_string(a.soundVolumePct)+"%",80,560);
      row(c,545,"夜間の音量",std::to_string(a.nightVolumePct)+"%",80,560);
      for(const int y:kSpaceVolumeControlY){
        panel(c,kChimeControlMinusX,y,kChimeControlWidth,kSpaceVolumeControlHeight,surface);
        c.text(kChimeControlMinusX+kChimeControlWidth/2,y+42,34,"−",ink,false,true);
        panel(c,kChimeControlPlusX,y,kChimeControlWidth,kSpaceVolumeControlHeight,surface);
        c.text(kChimeControlPlusX+kChimeControlWidth/2,y+42,34,"＋",ink,false,true);
      }
      c.text(80,625,21,"公式速報と観測閾値判定を分けて表示します。音声は合成チャイムのみ。",sub);
      c.text(80,660,20,"宇宙天気は補助情報です。地震・津波など既存の緊急表示が優先されます。",sub);
    } else if (settingsPage_ == 0) {
      for(int i=0;i<settings_navigation::kRowsPerPage;++i)drawRotationRow(i);
    } else if(settingsPage_==11){
      for(int i=settings_navigation::kRowsPerPage;i<int(kRotationCount);++i)drawRotationRow(i);
    } else if(settingsPage_==1){
      flatRow(c,settingRow(0,0),"明るさ",std::to_string(draft_.brightnessPct)+"%",true);
      flatRow(c,settingRow(0,1),"テーマ",draft_.theme==Theme::Auto?"自動":draft_.theme==Theme::Light?"ライト":"ダーク");
      flatRow(c,settingRow(0,2),"夜間",enabledText(draft_.nightEnabled));
      flatRow(c,settingRow(0,3),"夜間輝度",std::to_string(draft_.nightBrightnessPct)+"%",true);
      flatRow(c,settingRow(0,4),"夜間の開始",minuteText(draft_.nightFromMinute),true);
      flatRow(c,settingRow(0,5),"夜間の終了",minuteText(draft_.nightUntilMinute),true);
      flatRow(c,settingRow(1,0),"動き",draft_.motion==Motion::Gentle?"gentle":"off");
      flatRow(c,settingRow(1,1),"チャイム",state.chimeFailed?"利用不可":enabledText(draft_.chime.enabled));
      flatRow(c,settingRow(1,2),"Wi-Fi 設定を開く","",false,true);
      flatRow(c,settingRow(1,4),"初期設定に戻す","",false,true);
      home::label(c,668,561,548,std::string("Pixovue API　")+state.api+"　・　位置情報秘匿 ON",20,sub);
      home::label(c,668,600,548,"詳細診断　USB STATUS",20,sub);
      home::label(c,668,640,548,state.status,19,sub);
    } else if (settingsPage_ == 2) {
      row(c,180,"描画品質",qualityName(draft_.renderQuality));
      row(c,270,"ディザリング",enabledText(draft_.dithering));
      row(c,360,"LCD出力",std::to_string(state.bits)+" bit",80,1200,sub);
      panel(c,80,400,1120,84,surface);
      c.text(104,454,30,"描画品質診断を開く",accent);
      c.text(80,550,26,"保存後の描画設定を診断へ反映",sub);
    } else if (settingsPage_ == 3) {
      row(c,180,"毎時チャイム",enabledText(draft_.chime.enabled));
      row(c,280,"音量",std::to_string(draft_.chime.volumePct)+"%",80,560);
      row(c,370,"開始",minuteText(draft_.chime.fromMinute),80,560);
      row(c,460,"終了",minuteText(draft_.chime.untilMinute),80,560);
      for(int i=0;i<3;++i){
        const int y=kChimeControlY[i];
        panel(c,kChimeControlMinusX,y,kChimeControlWidth,kChimeControlHeight,surface);
        c.text(kChimeControlMinusX+kChimeControlWidth/2,y+54,40,"−",ink,false,true);
        panel(c,kChimeControlPlusX,y,kChimeControlWidth,kChimeControlHeight,surface);
        c.text(kChimeControlPlusX+kChimeControlWidth/2,y+54,40,"＋",ink,false,true);
      }
      c.text(80, 550, 28, state.chimeFailed ? "音声出力エラー" : "夜間・時刻未同期では鳴りません", sub);
    }

    else if (settingsPage_ == 4) {
      const auto& d=draft_.disaster;
      row(c,180,"気象警報",enabledText(d.weatherAlertsEnabled));
      row(c,270,"重大警報の割り込み",enabledText(d.alertInterruptEnabled));
      row(c,360,"夜間の警報取得",enabledText(d.alertNightPolling));
      row(c,450,"緊急地震速報",enabledText(d.eewEnabled));
      c.text(80,550,26,"気象庁の公式情報を確認してください",sub);
      c.text(1200,550,26,!d.eewEnabled?"停止中":!state.eewEnabled?"保存後に接続":state.eewConnected?(state.eewGap?"受信中・未受信区間あり":"受信中"):state.eewSubscribing?"購読中":"未接続・復旧待ち",sub,true);
    }
    else if(settingsPage_==5||settingsPage_==6){
      const auto& d=draft_.disaster;
      const bool tsunami=settingsPage_==6;
      const int rows=tsunami?4:6;
      const auto area=[&](int index){return settingRow(index/rows,index%rows);};
      flatRow(c,area(0),tsunami?"津波警報音":"警報音",enabledText(tsunami?d.tsunamiWarningSound:d.warningSound));
      flatRow(c,area(1),tsunami?"津波注意報音":"予報音",enabledText(tsunami?d.tsunamiAdvisorySound:d.forecastSound));
      const char* volumeLabels[]={"警報・昼",tsunami?"注意報・昼":"予報・昼","警報・夜",tsunami?"注意報・夜":"予報・夜"};
      const int volumes[]={tsunami?d.tsunamiWarningDay:d.warningDay,tsunami?d.tsunamiAdvisoryDay:d.forecastDay,
          tsunami?d.tsunamiWarningNight:d.warningNight,tsunami?d.tsunamiAdvisoryNight:d.forecastNight};
      for(int i=0;i<4;++i)flatRow(c,area(i+2),volumeLabels[i],std::to_string(volumes[i])+"%",true);
      if(!tsunami){
        constexpr const char* intensity[]={"0","1","2","3","4","5弱","5強","6弱","6強","7"};
        flatRow(c,area(6),"夜間警報音",enabledText(d.nightWarning));
        flatRow(c,area(7),"夜間予報音",enabledText(d.nightForecast));
        flatRow(c,area(8),"予報の通知震度",intensity[std::min<size_t>(d.forecastThreshold,std::size(intensity)-1)]);
        flatRow(c,area(9),"全国警報音",enabledText(d.nationwideWarning));
      }
      flatRow(c,area(tsunami?6:10),tsunami?"津波警報音を試聴":"警報音を試聴（テスト）","",false,true);
      flatRow(c,area(tsunami?7:11),tsunami?"津波注意報音を試聴":"予報音を試聴（テスト）","",false,true);
      home::label(c,48,658,1184,state.chimeFailed?"音声出力不可":!tsunami&&state.customWarning?
          "登録した警報音を使用・試聴はテスト音です。":"試聴はテスト音です。実際の警報ではありません。",22,sub);
    }
    else if(settingsPage_==8){
      const auto& smart=draft_.smartRotation;
      flatRow(c,settingRow(0,0),"切替方式","");
      control(c,smartMode(false),"固定順",smart.enabled?faint:accent);
      control(c,smartMode(true),"Smart 有効",smart.enabled?accent:faint,true);
      const char* labels[]={"夜間の優先抑制","切替理由を表示","降水予報","通信障害","大気質","宇宙天気",
          "自然現象新着","連続優先上限","待ち判定","プロファイル"};
      const bool enabled[]={smart.quietAtNight,smart.showReason,smart.precipitation,smart.infraAnomaly,
          smart.airQuality,smart.spaceWeather,smart.earthEvent};
      for(int i=0;i<10;++i){
        const auto box=settingRow((i+1)/6,(i+1)%6);
        const std::string value=i<7?enabledText(enabled[i]):i==7?std::to_string(smart.maxPriorityConsecutive):
            i==8?std::to_string(smart.maxStarvationSec)+"秒":smart.profilesEnabled?"設定":"未設定";
        flatRow(c,box,labels[i],value,i==7||i==8,i==9);
      }
      if(available_)home::label(c,48,658,570,
          "実効待ち判定 "+std::to_string(Controller(draft_).smartStarvationSec(available_))+"秒",21,sub);
      if(smart.enabled&&state.scheduledNight&&smart.quietAtNight)
        home::label(c,660,658,572,"夜間は優先表示を停止",23,warning);
    } else if(settingsPage_==9){
      const auto& smart=draft_.smartRotation;
      const bool values[]={smart.transitDisruption,smart.nationwideRailDisruption,smart.fuelUpdated,
          smart.livingPriceUpdated,smart.outdoorExtreme,smart.outdoorForecast};
      const char* labels[]={"地域の鉄道障害 (75)","全国の鉄道障害 (55)","燃料統計の更新 (20)","生活物価の更新 (20)","暑さ指数・公式警報 (55)","外出予報 (40)"};
      for(int i=0;i<6;++i)flatRow(c,settingRow(i/5,i%5),labels[i],enabledText(values[i]));
      flatRow(c,settingRow(1,1),"外出予報の暑さ指数",std::to_string(smart.outdoorForecastThreshold),true);
      flatRow(c,settingRow(1,2),"移動の履歴・ロガー",enabledText(draft_.journeyExtras));
      flatRow(c,settingRow(1,3),"高度の取得（詳細のみ）",enabledText(draft_.journeyElevation));
      flatRow(c,settingRow(1,4),"月の予算",draft_.costBudgetUsd?std::to_string(draft_.costBudgetUsd)+" USD":"未設定",true);
      c.text(48,614,22,"追加取得には提供元の許可も必要です",sub);
      c.text(48,653,22,"予算は推定費用の目安です。課金の上限は変更しません。",sub);
    } else if(settingsPage_==10){
      const auto& d=draft_.daily;constexpr const char* fuelNames[]={"レギュラー","ハイオク","軽油","灯油"};
      constexpr const char* prefectures[]={"北海道","青森県","岩手県","宮城県","秋田県","山形県","福島県","茨城県","栃木県","群馬県","埼玉県","千葉県","東京都","神奈川県","新潟県","富山県","石川県","福井県","山梨県","長野県","岐阜県","静岡県","愛知県","三重県","滋賀県","京都府","大阪府","兵庫県","奈良県","和歌山県","鳥取県","島根県","岡山県","広島県","山口県","徳島県","香川県","愛媛県","高知県","福岡県","佐賀県","長崎県","熊本県","大分県","宮崎県","鹿児島県","沖縄県"};
      auto prefectureName=[&](const char code[3]){if(!code[0])return std::string("未指定");const int i=(code[0]-'0')*10+(code[1]-'0')-1;return i>=0&&i<47?std::string(prefectures[i]):std::string("未指定");};
      flatRow(c,settingRow(0,0),"鉄道 全国表示",enabledText(d.showNationwide));
      for(int i=0;i<2;++i){
        const auto box=settingRow(0,i+1);
        c.rect(box.x,box.y,box.w,1,rule);
        c.text(box.x+8,box.y+43,24,i==0?"鉄道地域":"燃料地域",ink);
        const auto name=prefectureName(i==0?d.transitFixedRegion:d.fuelFixedPrefecture);
        c.text(box.x+box.w-187,box.y+43,24,name,muted,true);
        control(c,regionControl(box,0),(i==0?d.transitAutoRegion:d.fuelAutoPrefecture)?"自動":"固定",accent,true);
        control(c,regionControl(box,1),"−");
        control(c,regionControl(box,2),"＋");
      }
      flatRow(c,settingRow(0,3),"燃料品目",fuelNames[d.fuelProduct%std::size(fuelNames)],false,true);
      flatRow(c,settingRow(1,0),"生活物価","全国CPI・野菜卸売価格");
      flatRow(c,settingRow(1,1),"暑さ指数",enabledText(d.wbgtEnabled));
      flatRow(c,settingRow(1,2),"室内と天気の地点が同じ",enabledText(d.indoorWeatherSameSite));
    }
}

struct UpdateState {
  const char* version;
  int bits;
  struct { const char* version; const char* profile; uint32_t size; } offer;
  bool active,valid;
  const char *stage,*status;
  uint32_t received,total;
  bool downloading;
  const char* previous;
  bool confirm,rollback;
};

inline std::string updateSize(uint32_t bytes) {
  if(!bytes)return "未取得";
  char result[32];
  std::snprintf(result,sizeof(result),"%.2f MB",double(bytes)/1000000.);
  return result;
}

inline constexpr home::Rect updateDecision(bool portrait,bool cancel) {
  const int width=(portrait?704:1184)/2;
  return {48+(cancel?width:0),portrait?1120:698,width,66};
}

inline void updateModal(Canvas& c,const UpdateState& state) {
  const bool portrait=c.height()>c.width();
  const int width=c.width()-96,right=48+width;
  c.text(48,172,24,"現在のバージョン",muted);
  home::label(c,48,298,width,state.version,107,ink);
  home::label(c,48,350,width,state.rollback?"前の版へ戻しますか？":"この版をインストールしますか？",28,warning);
  const int start=portrait?438:405,stride=portrait?87:54;
  row(c,start,state.rollback?"戻す版":"更新候補",state.rollback?state.previous:state.offer.version,48,right);
  row(c,start+stride,"描画",state.bits==24?"RGB888 / 24 bit":"RGB565 / 16 bit",48,right);
  row(c,start+2*stride,state.rollback?"更新候補サイズ":"更新サイズ",updateSize(state.offer.size),48,right);
  row(c,start+3*stride,state.rollback?"更新候補":"復元可能",state.rollback?
      (state.offer.version[0]?state.offer.version:"未確認"):(state.previous[0]?state.previous:"未確認"),48,right);
  home::label(c,48,portrait?826:628,width,state.status,21,muted);
  const auto button=updateDecision(portrait,false);
  c.rect(48,button.y-6,width,1,rule);
  control(c,button,state.rollback?"前の版へ戻す":"更新を開始");
  control(c,updateDecision(portrait,true),"キャンセル",accent,true);
}

inline void updatePage(Canvas& c,const UpdateState& state) {
  if(state.confirm||state.rollback){updateModal(c,state);return;}
  const bool portrait=c.height()>c.width();
  const int width=c.width()-96;
  c.text(48,172,24,"現在のバージョン",muted);
  home::label(c,48,298,width,state.version,107,ink);
  const int start=portrait?417:385,stride=portrait?87:46;
  row(c,start,"更新候補",state.offer.version[0]?state.offer.version:"未取得",48,48+width);
  row(c,start+stride,"描画",state.bits==24?"RGB888 / 24 bit":"RGB565 / 16 bit",48,48+width);
  row(c,start+2*stride,"更新サイズ",updateSize(state.offer.size),48,48+width);
  const auto rollback=otaRollbackChoice(portrait);
  row(c,start+3*stride,"復元可能",state.previous[0]?state.previous:"未確認",48,rollback.x-14);
  control(c,rollback,"前の版へ戻す",state.previous[0]&&!state.active?accent:faint,true);
  const int statusY=portrait?854:623;
  home::label(c,48,statusY,state.downloading&&!portrait?748:width,state.status,22,muted);
  if(state.total){
    const auto pct=std::min<uint64_t>(100,uint64_t(state.received)*100/state.total);
    home::label(c,48,statusY+28,width,std::string(state.stage)+" "+std::to_string(pct)+"%",19,muted);
  }
  if(state.downloading)control(c,otaStopChoice(portrait),"ダウンロードを中止");
  control(c,footerBox(portrait,7,0),"確認",state.active?faint:accent);
  control(c,footerBox(portrait,7,1),"更新する",state.valid&&!state.active?accent:faint,true);
}
} // namespace pixovue::settings_style
