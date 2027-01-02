#pragma once

#include "AmbientData.hpp"
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>

namespace pixovue::news_reader {

constexpr char feedPath[]="/v1/pixovue/scenes/news?paged=1";

struct Request {
  uint32_t ticket=0;
  char path[192]{};
};

// Called under the application's data lock. Only the transport task performs
// HTTP, and only the UI task changes the visible part. Neither a feed refresh
// nor the size of an article changes the size of this sliding window.
class Reader {
 public:
  using Item=ambient::News::Item;
  void clear() {
    ++ticket_;
    item_={};
    nearby_.clear();
    waiting_=queued_=expired_=failed_=false;
  }
  void open(const Item& first) {
    clear();
    if(first.part!=0)return;
    item_=first;
    prefetch();
  }
  const Item& current() const {return item_;}
  bool waiting() const {return waiting_;}
  void timeout() { if(waiting_){waiting_=false;failed_=true;} }
  const char* notice() const {
    if(expired_)return "記事の更新・期限切れ";
    if(failed_)return "取得失敗・再試行";
    return waiting_?"別の部分を取得中　現在のページを保持":"";
  }
  // A new selection or a change of direction invalidates an in-flight reply.
  bool request(Request& out) const {
    if(!queued_)return false;
    out.ticket=ticket_;
    const int size=std::snprintf(out.path,sizeof out.path,"%s&id=%s&part=%lu&revision=%s",
        feedPath,item_.id,static_cast<unsigned long>(target_),item_.revision);
    return size>0&&size<int(sizeof out.path);
  }
  bool receive(const Request& sent,Item* part,bool expired) {
    if(!queued_||sent.ticket!=ticket_)return false;
    queued_=false;
    if(!part||part->part!=target_||part->parts!=item_.parts||part->summary.empty()||
       std::strcmp(item_.id,part->id)||std::strcmp(item_.revision,part->revision)){
      expired_=expired;
      failed_=waiting_&&!expired;
      waiting_=false;
      return failed_||expired_;
    }
    nearby_=std::move(part->summary);
    nearbyPart_=target_;
    return waiting_;
  }
  // At a transport boundary the previous part opens on its last visual page.
  bool seek(bool forward,bool automatic,size_t& offset) {
    if(forward?item_.part+1>=item_.parts:item_.part==0)return false;
    const auto to=forward?item_.part+1:item_.part-1;
    if(waiting_&&target_==to)return true;
    if(!nearby_.empty()&&nearbyPart_==to){
      switchPart(offset);
      return true;
    }
    if(expired_||(failed_&&automatic))return false;
    if(!queued_||target_!=to)queue(to);
    waiting_=true;
    return true;
  }
  bool resume(size_t& offset) {
    if(!waiting_||nearby_.empty()||nearbyPart_!=target_)return false;
    switchPart(offset);
    return true;
  }
  void cancelWait() {waiting_=false;failed_=false;}

 private:
  void queue(uint32_t part) {
    ++ticket_;
    target_=part;
    queued_=true;
    failed_=false;
  }
  void prefetch() {
    if(item_.part+1<item_.parts&&
       (nearby_.empty()||nearbyPart_!=item_.part+1))queue(item_.part+1);
  }
  void switchPart(size_t& offset) {
    const bool forward=nearbyPart_>item_.part;
    ++ticket_;
    queued_=waiting_=failed_=false;
    item_.summary.swap(nearby_);
    std::swap(item_.part,nearbyPart_);
    offset=forward?0:item_.summary.size()-1;
    if(!expired_)prefetch();
  }

  Item item_{};
  std::string nearby_;
  uint32_t nearbyPart_=0,target_=0,ticket_=0;
  bool waiting_=false,queued_=false,failed_=false,expired_=false;
};
} // namespace pixovue::news_reader
