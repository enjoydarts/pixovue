#pragma once

#include <ArduinoJson.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <type_traits>
#if defined(ESP_PLATFORM)
#include <esp_heap_caps.h>
#endif

#include "core.hpp"

namespace pixovue {
inline constexpr size_t kGalleryArtworkCapacity = 6;
inline constexpr size_t kGalleryExhibitionCapacity = 9;
inline constexpr char kGalleryMasterpiecesExhibition[] = "masterpieces";
inline constexpr size_t kGalleryQrMaxSize = 49;
inline constexpr size_t kGalleryQrMaxPackedBytes = (kGalleryQrMaxSize*kGalleryQrMaxSize+7)/8;
#if defined(ESP_PLATFORM)
class GalleryJsonAllocator final:public ArduinoJson::Allocator {
 public:
  void* allocate(size_t size) override { return heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT); }
  void deallocate(void* pointer) override { heap_caps_free(pointer); }
  void* reallocate(void* pointer,size_t size) override { return heap_caps_realloc(pointer,size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT); }
};
inline GalleryJsonAllocator galleryJsonAllocator;
#endif

// Fixed-size metadata keeps batch memory use predictable on D1001.
struct GalleryArtwork {
  char id[97]{}, title[193]{}, titleJa[193]{};
  char creator[129]{}, creatorJa[129]{}, creationDate[65]{};
  char institution[129]{}, country[65]{};
  char descriptionJa[513]{}, description[513]{};
  char category[65]{}, provider[33]{}, imageId[65]{};
  uint16_t imageWidth=0, imageHeight=0;
  char rightsIdentifier[65]{}, rightsUrl[257]{}, rightsAttribution[193]{};
  char sourceUrl[321]{};
  uint8_t qrSize=0;
  uint8_t qrBits[kGalleryQrMaxPackedBytes]{};
  bool hasQr=false;
  bool descriptionAi=false;
};
struct GalleryExhibition { char id[41]{}, title[129]{}; };

struct GalleryData {
  std::array<GalleryArtwork,kGalleryArtworkCapacity> artworks{};
  std::array<GalleryExhibition,kGalleryExhibitionCapacity> exhibitions{};
  // Populated only by the single artwork detail response, never catalog batches.
  char descriptionLong[2001]{};
  bool descriptionLongAi=false;
  uint8_t count=0;
  uint8_t exhibitionCount=0;
  uint32_t fetchedAt=0;
  bool valid=false;
};
static_assert(std::is_trivially_copyable<GalleryArtwork>::value,"GalleryArtwork must remain byte-resettable");
static_assert(std::is_trivially_copyable<GalleryData>::value,"GalleryData must remain byte-resettable");
inline void resetGalleryArtwork(GalleryArtwork& artwork) {
  std::memset(static_cast<void*>(&artwork),0,sizeof(artwork));
}
inline void resetGalleryData(GalleryData& data) {
  std::memset(static_cast<void*>(&data),0,sizeof(data));
}

inline bool galleryCopy(JsonVariantConst value,char* output,size_t capacity,bool required=false) {
  if(!capacity)return false;
  output[0]='\0';
  if(value.isNull())return !required;
  if(!value.is<const char*>())return false;
  const char* text=value.as<const char*>();const size_t length=std::strlen(text);
  if(required&&!length)return false;
  for(size_t i=0;i<length;++i)if(static_cast<uint8_t>(text[i])<0x20)return false;
  size_t copyLength=length<capacity-1?length:capacity-1;
  if(copyLength<length&&copyLength){
    while(copyLength&&((static_cast<uint8_t>(text[copyLength])&0xc0)==0x80))--copyLength;
  }
  std::memcpy(output,text,copyLength);output[copyLength]='\0';return true;
}
inline bool galleryImageId(const char* value) {
  if(!value||std::strlen(value)!=64)return false;
  for(size_t i=0;i<64;++i)if(!((value[i]>='0'&&value[i]<='9')||(value[i]>='a'&&value[i]<='f')))return false;
  return true;
}
inline bool galleryExhibitionId(const char* value) {
  if(!value||!value[0]||std::strlen(value)>40)return false;
  for(const char* c=value;*c;++c)if(!((*c>='a'&&*c<='z')||(*c>='0'&&*c<='9')||*c=='-'))return false;
  return true;
}
inline int galleryBase64Value(char value) {
  if(value>='A'&&value<='Z')return value-'A';
  if(value>='a'&&value<='z')return value-'a'+26;
  if(value>='0'&&value<='9')return value-'0'+52;
  if(value=='+')return 62;
  if(value=='/')return 63;
  return -1;
}
inline bool galleryDecodeQrBits(const char* encoded,uint8_t size,uint8_t* output,size_t capacity) {
  if(!encoded||!output||size<21||size>kGalleryQrMaxSize||((size-21)%4)!=0)return false;
  const size_t bitCount=size_t(size)*size,byteCount=(bitCount+7)/8;
  if(byteCount>capacity)return false;
  const size_t chars=std::strlen(encoded),expectedChars=((byteCount+2)/3)*4;
  if(chars!=expectedChars)return false;
  std::memset(output,0,capacity);
  size_t out=0;
  for(size_t i=0;i<chars;i+=4){
    const int a=galleryBase64Value(encoded[i]),b=galleryBase64Value(encoded[i+1]);
    const bool pad2=encoded[i+2]=='=',pad3=encoded[i+3]=='=';
    const int c=pad2?0:galleryBase64Value(encoded[i+2]),d=pad3?0:galleryBase64Value(encoded[i+3]);
    if(a<0||b<0||c<0||d<0||(pad2&&!pad3)||(i+4<chars&&(pad2||pad3)))return false;
    const uint32_t word=(uint32_t(a)<<18)|(uint32_t(b)<<12)|(uint32_t(c)<<6)|uint32_t(d);
    if(out<byteCount)output[out++]=static_cast<uint8_t>(word>>16);
    if(!pad2&&out<byteCount)output[out++]=static_cast<uint8_t>(word>>8);
    if(!pad3&&out<byteCount)output[out++]=static_cast<uint8_t>(word);
  }
  if(out!=byteCount)return false;
  const unsigned usedBits=bitCount%8;
  if(usedBits&&(output[byteCount-1]&static_cast<uint8_t>((1u<<(8-usedBits))-1u)))return false;
  return true;
}
inline bool decodeGalleryArtwork(JsonObjectConst object,GalleryArtwork& output,bool allowWikimedia=false) {
  resetGalleryArtwork(output);
  if(object.isNull())return false;
  auto& item=output;
  if(!galleryCopy(object["id"],item.id,sizeof(item.id),true)||
     !galleryCopy(object["title"],item.title,sizeof(item.title))||
     !galleryCopy(object["titleJa"],item.titleJa,sizeof(item.titleJa))||
     !galleryCopy(object["creator"],item.creator,sizeof(item.creator))||
     !galleryCopy(object["creatorJa"],item.creatorJa,sizeof(item.creatorJa))||
     !galleryCopy(object["creationDate"],item.creationDate,sizeof(item.creationDate))||
     !galleryCopy(object["institution"],item.institution,sizeof(item.institution))||
     !galleryCopy(object["country"],item.country,sizeof(item.country))||
     !galleryCopy(object["descriptionJa"],item.descriptionJa,sizeof(item.descriptionJa))||
     !galleryCopy(object["description"],item.description,sizeof(item.description))||
     !galleryCopy(object["category"],item.category,sizeof(item.category))||
     !galleryCopy(object["provider"],item.provider,sizeof(item.provider))||
     !galleryCopy(object["sourceUrl"],item.sourceUrl,sizeof(item.sourceUrl)))return false;
  if(!allowWikimedia&&!std::strcmp(item.provider,"wikimedia"))return false;
  if(!object["descriptionAi"].isNull()){
    if(!object["descriptionAi"].is<bool>())return false;
    item.descriptionAi=object["descriptionAi"].as<bool>();
  }
  const JsonObjectConst image=object["image"].as<JsonObjectConst>();
  if(image.isNull()||!galleryCopy(image["id"],item.imageId,sizeof(item.imageId),true)||!galleryImageId(item.imageId))return false;
  if(!image["width"].isNull()&&!image["width"].is<uint16_t>())return false;
  if(!image["height"].isNull()&&!image["height"].is<uint16_t>())return false;
  item.imageWidth=image["width"].as<uint16_t>();item.imageHeight=image["height"].as<uint16_t>();
  if(item.imageWidth>12000||item.imageHeight>12000)return false;
  const JsonObjectConst rights=object["rights"].as<JsonObjectConst>();
  if(!rights.isNull()&&(!galleryCopy(rights["identifier"],item.rightsIdentifier,sizeof(item.rightsIdentifier))||
     !galleryCopy(rights["url"],item.rightsUrl,sizeof(item.rightsUrl))||
     !galleryCopy(rights["attribution"],item.rightsAttribution,sizeof(item.rightsAttribution))))return false;
  const JsonObjectConst qr=object["qr"].as<JsonObjectConst>();
  if(!qr.isNull()){
    if(!qr["size"].is<uint8_t>()||!qr["bits"].is<const char*>())return false;
    item.qrSize=qr["size"].as<uint8_t>();
    if(!galleryDecodeQrBits(qr["bits"].as<const char*>(),item.qrSize,item.qrBits,sizeof(item.qrBits)))return false;
    item.hasQr=true;
  }
  return true;
}

inline bool galleryWikimediaAllowed(uint8_t providerMask,bool masterpiecesActive,bool artworkRequested) {
  return providerMask==0xff&&(masterpiecesActive||artworkRequested);
}
inline constexpr size_t gallerySkipCapacity(size_t baseLength,size_t pathCapacity) {
  constexpr size_t parameterLength=sizeof("&skip=")-1;
  return baseLength<pathCapacity&&pathCapacity-baseLength>parameterLength
      ?pathCapacity-baseLength-parameterLength:0;
}
inline const char* galleryRequestExhibition(GalleryTheme theme,const char* selected) {
  return !selected[0]&&theme==GalleryTheme::Masterpieces?kGalleryMasterpiecesExhibition:selected;
}
// Decodes the standard API envelope and rejects malformed batches atomically.
inline bool decodeGallery(const uint8_t* bytes,size_t length,GalleryData& output,bool allowWikimedia=false) {
  resetGalleryData(output);
  if(!bytes||!length||length>32768)return false;
#if defined(ESP_PLATFORM)
  JsonDocument document(&galleryJsonAllocator);
#else
  JsonDocument document;
#endif
  if(deserializeJson(document,bytes,length,DeserializationOption::NestingLimit(8)))return false;
  JsonObjectConst payload=document["payload"].as<JsonObjectConst>();
  if(payload.isNull())return false;
  // A long explanation belongs to one work. Fail closed on an oversized
  // response instead of displaying a truncated sentence for another work.
  const auto longText=payload["descriptionLong"];
  if(!longText.isNull()&&(payload["artworks"].size()!=1||!longText.is<const char*>()||
     longText.as<JsonString>().size()>=sizeof(output.descriptionLong)||
     !galleryCopy(longText,output.descriptionLong,sizeof(output.descriptionLong)))){
    resetGalleryData(output);return false;
  }
  if(!payload["descriptionLongAi"].isNull()){
    if(!payload["descriptionLongAi"].is<bool>()){resetGalleryData(output);return false;}
    output.descriptionLongAi=payload["descriptionLongAi"].as<bool>();
  }
  JsonArrayConst artworks=payload["artworks"].as<JsonArrayConst>();
  if(artworks.isNull()||artworks.size()>kGalleryArtworkCapacity)return false;
  const JsonArrayConst exhibitions=payload["exhibitions"].as<JsonArrayConst>();
  if(!exhibitions.isNull()&&exhibitions.size()>kGalleryExhibitionCapacity)return false;
  if(payload["fetchedAt"].is<uint32_t>())output.fetchedAt=payload["fetchedAt"].as<uint32_t>();
  for(JsonVariantConst value:artworks){
    if(output.count>=kGalleryArtworkCapacity||!value.is<JsonObjectConst>()||!decodeGalleryArtwork(value.as<JsonObjectConst>(),output.artworks[output.count],allowWikimedia)){resetGalleryData(output);return false;}
    for(size_t i=0;i<output.count;++i)if(!std::strcmp(output.artworks[i].id,output.artworks[output.count].id)){resetGalleryData(output);return false;}
    ++output.count;
  }
  if(!exhibitions.isNull()) {
    for(JsonVariantConst value:exhibitions) {
      if(!value.is<JsonObjectConst>()||output.exhibitionCount>=kGalleryExhibitionCapacity){resetGalleryData(output);return false;}
      auto& exhibition=output.exhibitions[output.exhibitionCount];
      if(!galleryCopy(value["id"],exhibition.id,sizeof(exhibition.id),true)||!galleryExhibitionId(exhibition.id)||
         !galleryCopy(value["title"],exhibition.title,sizeof(exhibition.title),true)){resetGalleryData(output);return false;}
      for(size_t i=0;i<output.exhibitionCount;++i)if(!std::strcmp(output.exhibitions[i].id,exhibition.id)){resetGalleryData(output);return false;}
      ++output.exhibitionCount;
    }
  }
  output.valid=true;return true;
}
inline const char* galleryThemeQuery(GalleryTheme theme) {
  if(theme==GalleryTheme::Masterpieces)return "fine-art";
  static constexpr const char* names[]={"fine-art","time-travel","historical-atlas","natural-history","vintage-design","japanese-heritage","mixed"};
  const auto index=static_cast<unsigned>(theme);return index<sizeof(names)/sizeof(names[0])?names[index]:"mixed";
}
inline void galleryProviderQuery(uint8_t mask,char* output,size_t capacity) {
  if(!capacity)return;
  output[0]='\0';
  const char* names[]={"europeana","aic","met","cleveland","smithsonian","japan-search","ndl","rijksmuseum"};size_t used=0;
  for(size_t i=0;i<8;++i)if(mask&(1u<<i)){
    const size_t size=std::strlen(names[i]),separator=used?1:0;
    if(used+separator+size>=capacity)break;
    if(separator)output[used++]=',';
    std::memcpy(output+used,names[i],size);used+=size;output[used]='\0';
  }
}
} // namespace pixovue
