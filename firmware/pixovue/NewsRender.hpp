#pragma once

#include "HomeRender.hpp"
#include "NewsLayout.hpp"

namespace pixovue::news_layout {
struct Page {
  std::vector<std::string> headline, body;
  std::vector<size_t> offsets;
  int first=0, step=0, capacity=1;
  size_t current=0;
};

// Never derive a page number from the previous orientation's line count.
inline Page paginate(std::string_view title, std::string_view summary, size_t offset, bool portrait) {
  Page page;
  const int width=portrait?728:1152;
  page.headline=uitext::wrapPixels(title.empty()?"記事未取得":title,width,portrait?46:49,portrait?4:3);
  page.first=(portrait?221:211)+int(page.headline.size())*(portrait?61:60)+54;
  page.step=portrait?46:43;
  page.capacity=std::max(1,1+((portrait?1030:595)-page.first)/page.step);
  page.body=lines(summary,width,portrait?30:29);
  // A trailing newline must not create an unreachable empty page.
  while(!page.body.empty()&&page.body.back().empty())page.body.pop_back();
  size_t pos=0;
  for(size_t i=0;i<page.body.size();++i){
    if(i%page.capacity==0)page.offsets.push_back(pos);
    pos+=page.body[i].size();
    if(pos<summary.size()&&summary[pos]=='\n')++pos;
  }
  if(!page.offsets.empty()&&offset<summary.size())
    page.current=size_t(std::upper_bound(page.offsets.begin(),page.offsets.end(),offset)-page.offsets.begin()-1);
  return page;
}

inline home::Rect pageButton(bool portrait, bool forward) {
  const int left=portrait?36:64,right=portrait?764:1216;
  return {forward?right-188:left,portrait?1067:626,188,62};
}

inline bool turn(const Page& page,bool portrait,int x,int y,size_t& offset) {
  if(page.current>0&&pageButton(portrait,false).contains(x,y)){
    offset=page.offsets[page.current-1];return true;
  }
  if(page.current+1<page.offsets.size()&&pageButton(portrait,true).contains(x,y)){
    offset=page.offsets[page.current+1];return true;
  }
  return false;
}

inline void draw(Canvas& c,const Data& d,bool portrait) {
  const auto page=paginate(d.headline,d.summary,d.newsOffset,portrait);
  const int edge=portrait?36:64, width=portrait?728:1152;
  int y=portrait?221:211;
  for(const auto& line:page.headline){
    c.text(edge,y,portrait?46:49,line,home::ink);
    y+=portrait?61:60;
  }
  c.alphaRect(edge,y-12,width,2,home::muted,48);
  const size_t first=page.current*page.capacity;
  for(size_t i=first;i<page.body.size()&&i<first+page.capacity;++i)
    c.text(edge,page.first+int(i-first)*page.step,portrait?30:29,page.body[i],home::ink);
  if(page.offsets.size()<2)return;
  const auto button=[&](bool forward) {
    const auto b=pageButton(portrait,forward);
    home::surface(c,b.x,b.y,b.w,b.h,rgb(0x263e51),9);
    c.text(b.x+b.w/2,b.y+42,27,forward?"次へ":"前へ",home::ink,false,true);
  };
  if(page.current)button(false);
  if(page.current+1<page.offsets.size())button(true);
  const auto box=pageButton(portrait,false);
  c.text(edge+width/2,box.y+41,25,std::to_string(page.current+1)+" / "+
         std::to_string(page.offsets.size()),home::muted,false,true);
}
} // namespace pixovue::news_layout
