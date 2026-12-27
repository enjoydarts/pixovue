#include "NewsRender.hpp"

#include <cassert>
#include <iostream>
#include <string>

using pixovue::news_layout::lines;

int main() {
  assert(lines("", 200, 24).empty());
  assert(lines("text", 0, 24).empty());
  assert(lines("text", 200, 0).empty());
  const auto explicitLines = lines("最初\n\n最後\n", 1000, 24);
  assert(explicitLines.size() == 4 && explicitLines[0] == "最初" && explicitLines[1].empty());
  assert(explicitLines[2] == "最後" && explicitLines[3].empty());
  std::string input;
  for (int i = 0; i < 170; ++i) input += "日本語 mixed 😀";
  input += "末尾";
  for (int width : {1, 180, 720}) {
    const auto wrapped = lines(input, width, 24);
    std::string joined;
    for (const auto& line : wrapped) {
      assert(!line.empty());
      joined += line;
      const auto metrics = pixovue::aa::SmoothFont::measureScaled(line, 24, pixovue::aa::SmoothFont::kUiSize);
      if (metrics.complete && pixovue::uitext::utf8ScalarLength(static_cast<unsigned char>(line[0])) != line.size())
        assert(metrics.advance <= width);
    }
    assert(joined == input);
    assert(wrapped.back().find("末尾") != std::string::npos || width < 50);
  }
  using namespace pixovue::news_layout;
  std::string article;
  for(int i=0;i<50;++i)article+="駅前の案内板を更新。";
  article+="記事の末尾";
  const std::string title="読みやすさを調べるため、各駅の案内板を試験的に更新";
  for(const bool portrait:{true,false}){
    size_t offset=0;
    const auto next=pageButton(portrait,true),prev=pageButton(portrait,false);
    std::string displayed;
    auto page=paginate(title,article,offset,portrait);
    assert(page.offsets.size()>1 && !turn(page,portrait,prev.x,prev.y,offset));
    for(size_t n=0;n<page.offsets.size();++n){
      assert(page.current==n && offset==displayed.size());
      const auto rotated=paginate(title,article,offset,!portrait);
      assert(rotated.offsets[rotated.current]<=offset &&
             (rotated.current+1==rotated.offsets.size() || offset<rotated.offsets[rotated.current+1]));
      assert(int(page.body.size())<=page.capacity);
      for(const auto& line:page.body)displayed+=line;
      if(n+1<page.offsets.size())assert(displayed.substr(displayed.size()-3)=="。");
      if(n+1==page.offsets.size())break;
      assert(turn(page,portrait,next.x+1,next.y+1,offset));
      page=paginate(title,article,offset,portrait);
    }
    assert(displayed==article && !turn(page,portrait,next.x,next.y,offset));
    while(page.current){
      const auto old=page.current;
      assert(turn(page,portrait,prev.x+1,prev.y+1,offset));
      page=paginate(title,article,offset,portrait);
      assert(page.current==old-1);
    }
    assert(offset==0 && paginate(title,"",0,portrait).offsets.empty());
    std::string onePage;
    for(int i=0;i<page.capacity;++i)onePage+="一行\n";
    assert(paginate(title,onePage,0,portrait).offsets.size()==1);
  }
  std::string longTitle,full;
  for(int i=0;i<192;++i)longTitle+="報";
  for(int i=0;i<4094;++i)full+="文";
  full+="末尾";
  for(bool portrait:{true,false}){
    size_t offset=0;
    auto page=paginate(longTitle,full,0,portrait);
    std::string titleRead,bodyRead;
    for(const auto& line:page.headline)titleRead+=line;
    assert(titleRead==longTitle && page.offsets.size()>1);
    for(;;){
      assert(offset==bodyRead.size());
      for(size_t i=0;i<page.body.size();++i){
        assert(page.first+int(i)*page.step+12<pageButton(portrait,true).y);
        bodyRead+=page.body[i];
      }
      if(!advance(page,offset))break;
      page=paginate(longTitle,full,offset,portrait);
    }
    assert(bodyRead==full && page.current+1==page.offsets.size());
    const auto shortPage=paginate(title,"短い記事も最後まで。",0,portrait);
    assert(!advance(shortPage,offset) && shortPage.offsets.size()==1);
  }
  std::cout << "news layout: ok\n";
}
