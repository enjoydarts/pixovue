#pragma once

#include "HomeRender.hpp"
#include "NewsLayout.hpp"

namespace pixovue::news_layout {
struct Page {
  std::vector<std::string> headline, body;
  std::vector<size_t> offsets;
  int titleFirst=0, titleSize=0, titleStep=0;
  int first=0, step=0, size=0, capacity=1;
  size_t current=0;
};

// Try the nearest sentence ending in the last two lines. The caller checks
// that the reflow still fits every page before accepting these boundaries.
inline size_t sentenceEnd(std::string_view text,size_t start,size_t end) {
  const auto tail=text.substr(start,end-start);
  size_t best=0;
  for(std::string_view mark:{"。","！","？","!","?",". ","\n"}){
    const auto at=tail.rfind(mark);
    if(at!=std::string_view::npos)best=std::max(best,at+mark.size());
  }
  if(!best)return end;
  for(std::string_view quote:{"」","』","）","”"," "})
    if(tail.substr(best,quote.size())==quote)best+=quote.size();
  return start+best;
}

inline std::vector<std::string> bodyLines(std::string_view text,int width,int size) {
  auto result=lines(text,width,size);
  while(!result.empty()&&result.back().empty())result.pop_back();
  return result;
}

// Never derive a page number from the previous orientation's line count.
inline Page paginate(std::string_view title, std::string_view summary, size_t offset, bool portrait) {
  Page page;
  const int width=portrait?704:1152;
  // A headline is repeated on each page. Fit the complete title, folding
  // embedded line breaks to spaces so they cannot displace the reading area.
  std::string heading(title.empty()?"記事未取得":title);
  for(char& ch:heading)if(ch=='\n'||ch=='\r'||ch=='\t')ch=' ';
  page.titleFirst=portrait?282:211;
  page.titleSize=portrait?58:49;
  for(;;){
    page.headline=lines(heading,width,page.titleSize);
    if(page.headline.size()<=(portrait?4u:3u)||page.titleSize<=24)break;
    page.titleSize=std::max(24,page.titleSize-3);
  }
  page.titleStep=page.titleSize+(portrait?14:11);
  page.first=page.titleFirst+int(page.headline.size())*page.titleStep+54;
  page.step=portrait?46:43;
  page.size=portrait?32:29;
  page.capacity=std::max(1,1+((portrait?986:595)-page.first)/page.step);
  page.body=bodyLines(summary,width,page.size);
  const int count=int(page.body.size());
  if(count>page.capacity){
    // Balance the pages first. Keep this layout if a sentence break would
    // overflow the next page or create an extra page.
    const int pages=(count+page.capacity-1)/page.capacity;
    int boundary=0;
    std::vector<size_t> candidates;
    size_t pos=0,tail=0;
    for(int i=0;i<count;++i){
      if(i==boundary){
        page.offsets.push_back(pos);
        candidates.push_back(i&&count/pages>2?sentenceEnd(summary,tail,pos):pos);
        boundary+=count/pages+(int(page.offsets.size())<=count%pages);
      }
      if(i==boundary-2)tail=pos;
      pos+=page.body[i].size();
      if(pos<summary.size()&&summary[pos]=='\n')++pos;
    }
    const auto slice=[&](const std::vector<size_t>& starts,size_t i){
      const size_t end=i+1<starts.size()?starts[i+1]:summary.size();
      return summary.substr(starts[i],end-starts[i]);
    };
    if(candidates!=page.offsets){
      bool fits=true;
      for(size_t i=0;i<candidates.size();++i){
        const auto part=bodyLines(slice(candidates,i),width,page.size);
        if(part.empty()||int(part.size())>page.capacity){fits=false;break;}
      }
      if(fits)page.offsets=std::move(candidates);
    }
    if(offset<summary.size())
      page.current=size_t(std::upper_bound(page.offsets.begin(),page.offsets.end(),offset)-page.offsets.begin()-1);
    page.body=bodyLines(slice(page.offsets,page.current),width,page.size);
  }else if(count>0){
    page.offsets.push_back(0);
    if(portrait && count<page.capacity){
      // Spend spare vertical space on legibility without adding another page.
      auto larger=bodyLines(summary,width,36);
      if(page.first+(int(larger.size())-1)*54<=986){
        page.body=std::move(larger);
        page.size=36;
        page.step=54;
        page.capacity=1+(986-page.first)/page.step;
      }
    }
  }
  if(portrait){
    constexpr int bottom=986;
    const int gaps=std::max(0,int(page.body.size())-1);
    if(gaps)page.step=std::min(page.size+24,(bottom-page.first)/gaps);
    const int shift=std::min(32,std::max(0,bottom-page.first-gaps*page.step)*2/5);
    page.titleFirst+=shift;
    page.first+=shift;
  }
  return page;
}

inline home::Rect pageButton(bool portrait, bool forward) {
  const int left=portrait?48:64,right=portrait?752:1216;
  return {forward?right-188:left,portrait?1032:626,188,62};
}

inline bool advance(const Page& page,size_t& offset) {
  if(page.current+1>=page.offsets.size())return false;
  offset=page.offsets[page.current+1];
  return true;
}

inline bool turn(const Page& page,bool portrait,int x,int y,size_t& offset) {
  if(page.current>0&&pageButton(portrait,false).contains(x,y)){
    offset=page.offsets[page.current-1];return true;
  }
  return pageButton(portrait,true).contains(x,y)&&advance(page,offset);
}

inline void draw(Canvas& c,const Data& d,bool portrait) {
  const auto page=paginate(d.headline,d.summary,d.newsOffset,portrait);
  const int edge=portrait?48:64, width=portrait?704:1152;
  int y=page.titleFirst;
  for(const auto& line:page.headline){
    c.text(edge,y,page.titleSize,line,home::ink);
    y+=page.titleStep;
  }
  c.alphaRect(edge,y-12,width,2,home::muted,48);
  for(size_t i=0;i<page.body.size();++i)
    c.text(edge,page.first+int(i)*page.step,page.size,page.body[i],home::ink);
  if(portrait&&page.body.empty())
    c.text(edge,page.first,32,d.headline.empty()?"ニュースを取得していません":"要約未取得",home::muted);
  if(page.offsets.size()<2&&d.newsParts<=1&&(!portrait||page.body.empty()))return;
  const auto button=[&](bool forward,bool enabled) {
    if(!portrait&&!enabled)return;
    const auto b=pageButton(portrait,forward);
    if(enabled)home::surface(c,b.x,b.y,b.w,b.h,rgb(0x263e51),9);
    else c.alphaRect(b.x,b.y,b.w,b.h,home::muted,20);
    c.text(b.x+b.w/2,b.y+42,27,forward?"次へ":"前へ",enabled?home::ink:home::muted,false,true);
  };
  button(false,page.current||d.newsPart);
  button(true,page.current+1<page.offsets.size()||d.newsPart+1<d.newsParts);
  const auto box=pageButton(portrait,false);
  std::string counter=std::to_string(page.current+1)+" / "+std::to_string(std::max<size_t>(1,page.offsets.size()));
  if(d.newsParts>1)
    counter=std::to_string(d.newsPart+1)+"/"+std::to_string(d.newsParts)+" 部　"+counter+" 頁";
  const auto fit=uitext::fitText(d.newsNotice.empty()?counter:d.newsNotice,width-400,25,18,0);
  c.text(edge+width/2,box.y+41,fit.size,fit.value,home::muted,false,true);
}
} // namespace pixovue::news_layout
