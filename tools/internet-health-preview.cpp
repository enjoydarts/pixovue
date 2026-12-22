#include "InternetHealthRender.hpp"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>

using namespace pixovue;
class SvgCanvas final:public Canvas{
 public:
  explicit SvgCanvas(bool rgb565):rgb565_(rgb565){}
  int width()const{return 1280;}int height()const{return 800;}
  void fill(Color c)override{rect(0,0,width(),height(),c);}
  void rect(int x,int y,int w,int h,Color c)override{c=quantize(c);out_<<"<rect x=\""<<x<<"\" y=\""<<y<<"\" width=\""<<w<<"\" height=\""<<h<<"\" fill=\""<<hex(c)<<"\"/>\n";}
  void line(Point a,Point b,Color c,int w)override{c=quantize(c);out_<<"<line x1=\""<<a.x<<"\" y1=\""<<a.y<<"\" x2=\""<<b.x<<"\" y2=\""<<b.y<<"\" stroke=\""<<hex(c)<<"\" stroke-width=\""<<w<<"\"/>\n";}
  void circle(Point p,int r,Color c)override{c=quantize(c);out_<<"<circle cx=\""<<p.x<<"\" cy=\""<<p.y<<"\" r=\""<<r<<"\" fill=\""<<hex(c)<<"\"/>\n";}
  void text(int x,int y,int px,std::string_view value,Color c,bool right,bool center)override{c=quantize(c);out_<<"<text x=\""<<x<<"\" y=\""<<y<<"\" font-family=\"sans-serif\" font-size=\""<<px<<"\" text-anchor=\""<<(right?"end":center?"middle":"start")<<"\" fill=\""<<hex(c)<<"\">"<<escape(value)<<"</text>\n";}
  bool save(const std::string& path){std::ofstream f(path);if(!f)return false;f<<"<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"1280\" height=\"800\" viewBox=\"0 0 1280 800\">\n"<<out_.str()<<"</svg>\n";return bool(f);}
 private:
  bool rgb565_;std::ostringstream out_;
  Color quantize(Color c)const{if(!rgb565_)return c;auto q=[](uint8_t value,int levels){return uint8_t(((int(value)*levels+127)/255*255+levels/2)/levels);};return {q(c.r,31),q(c.g,63),q(c.b,31)};}
  static std::string hex(Color c){char text[8];snprintf(text,sizeof(text),"#%02x%02x%02x",c.r,c.g,c.b);return text;}
  static std::string escape(std::string_view s){std::string out;for(char c:s){switch(c){case '&':out+="&amp;";break;case '<':out+="&lt;";break;case '>':out+="&gt;";break;case '"':out+="&quot;";break;default:out+=c;}}return out;}
};
int main(int argc,char**argv){
 if(argc!=3){std::cerr<<"usage: internet-health-preview <fixture-json> <output-folder>\n";return 2;}
 std::ifstream input(argv[1],std::ios::binary);const std::string data((std::istreambuf_iterator<char>(input)),{});
 internet_health::Snapshot snapshot{};constexpr int64_t now=1797919800;
 if(!internet_health::decode(reinterpret_cast<const uint8_t*>(data.data()),data.size(),now,snapshot)){std::cerr<<"invalid synthetic fixture\n";return 3;}
 for(bool low:{false,true}){
   SvgCanvas canvas(low);internet_health::render(canvas,snapshot,"JP",false,0,true,now);
   const std::string path=std::string(argv[2])+(low?"/synthetic-rgb565.svg":"/synthetic-rgb888.svg");if(!canvas.save(path))return 4;
 }
 const std::filesystem::path fixtureDir=std::filesystem::path(argv[1]).parent_path();
 auto readFixture=[](const std::filesystem::path& path){std::ifstream file(path,std::ios::binary);return std::string((std::istreambuf_iterator<char>(file)),{});};
 const auto summaryData=readFixture(fixtureDir/"world-synthetic.json"),detailData=readFixture(fixtureDir/"world-detail-synthetic.json");
 internet_health::WorldSnapshot world{};internet_health::WorldDetail detail{};
 if(summaryData.empty()||detailData.empty()||!internet_health::decodeWorldSummary(reinterpret_cast<const uint8_t*>(summaryData.data()),summaryData.size(),world)||
    !internet_health::decodeWorldDetail(reinterpret_cast<const uint8_t*>(detailData.data()),detailData.size(),now,detail)){
   std::cerr<<"invalid synthetic world fixture\n";return 5;
 }
 for(bool low:{false,true}){
   SvgCanvas canvas(low);internet_health::renderWorld(canvas,world,&detail,"JP",false,0,true,now);
   const std::string path=std::string(argv[2])+(low?"/world-synthetic-rgb565.svg":"/world-synthetic-rgb888.svg");if(!canvas.save(path))return 6;
 }
 return 0;
}
