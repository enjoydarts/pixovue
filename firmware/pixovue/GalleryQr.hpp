#pragma once

#include <cstddef>
#include <cstdint>
#include "render.hpp"

namespace pixovue::gallery {

// The API supplies visible modules in row-major order, without row padding.
// A four-module quiet zone is applied here to preserve scan reliability.
inline bool renderSourceQr(Canvas& canvas,int x,int y,int extent,uint8_t side,
                           const uint8_t* modules,size_t bytes) {
  if(!modules||side<21||side>49||(side-21)%4||extent<=0)return false;
  const size_t cells=size_t(side)*side;
  if(bytes!=(cells+7)/8)return false;
  constexpr int quiet=4;
  const int span=side+2*quiet;
  const int scale=extent/span;
  if(scale<2)return false;
  const int originX=x+(extent-span*scale)/2;
  const int originY=y+(extent-span*scale)/2;
  canvas.rect(originX,originY,span*scale,span*scale,rgb(0xffffff));
  const auto dark=[&](int row,int column){
    const size_t bit=size_t(row)*side+static_cast<unsigned>(column);
    return bool(modules[bit/8]&(0x80u>>(bit%8)));
  };
  for(int row=0;row<side;++row){
    for(int column=0;column<side;){
      if(!dark(row,column)){++column;continue;}
      const int start=column++;
      while(column<side&&dark(row,column))++column;
      canvas.rect(originX+(quiet+start)*scale,originY+(quiet+row)*scale,
                  (column-start)*scale,scale,rgb(0x000000));
    }
  }
  return true;
}

} // namespace pixovue::gallery
