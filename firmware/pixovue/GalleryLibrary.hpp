#pragma once

#include <Preferences.h>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace pixovue {
inline constexpr size_t kGalleryFavoriteCapacity=8;
inline constexpr size_t kGalleryHistoryCapacity=30;
inline constexpr size_t kGalleryHiddenCapacity=8;
inline constexpr size_t kGalleryStoredIdCapacity=97;

struct GalleryHistoryItem { char artworkId[kGalleryStoredIdCapacity]{}; uint32_t shownAt=0; };
struct GalleryLibraryState {
  char pinnedArtworkId[kGalleryStoredIdCapacity]{};
  uint8_t favoriteCount=0;
  char favoriteArtworkIds[kGalleryFavoriteCapacity][kGalleryStoredIdCapacity]{};
  uint8_t historyCount=0;
  GalleryHistoryItem history[kGalleryHistoryCapacity]{};
  char exhibitionId[41]{};
  bool favoritesOnly=false;
  uint8_t hiddenCount=0;
  char hiddenArtworkIds[kGalleryHiddenCapacity][kGalleryStoredIdCapacity]{};
};
struct GalleryLibraryRecord { uint32_t magic=0x47564c31; GalleryLibraryState state{}; uint32_t checksum=0; };
struct GalleryLibraryStateV1 {
  char pinnedArtworkId[kGalleryStoredIdCapacity]{};
  uint8_t favoriteCount=0;
  char favoriteArtworkIds[kGalleryFavoriteCapacity][kGalleryStoredIdCapacity]{};
  uint8_t historyCount=0;
  GalleryHistoryItem history[kGalleryHistoryCapacity]{};
};
struct GalleryLibraryRecordV1 { uint32_t magic=0x47564c31; GalleryLibraryStateV1 state{}; uint32_t checksum=0; };
static_assert(std::is_trivially_copyable<GalleryLibraryState>::value,"GalleryLibraryState must remain byte-resettable");
static_assert(std::is_trivially_copyable<GalleryLibraryStateV1>::value,"GalleryLibraryStateV1 must remain byte-resettable");
static_assert(std::is_trivially_copyable<GalleryHistoryItem>::value,"GalleryHistoryItem must remain byte-resettable");
static_assert(sizeof(GalleryLibraryRecord)<5120,"Gallery library record must stay within its bounded NVS budget");
inline void resetGalleryLibraryState(GalleryLibraryState& state) {
  std::memset(static_cast<void*>(&state),0,sizeof(state));
}
inline void resetGalleryHistoryItem(GalleryHistoryItem& item) {
  std::memset(static_cast<void*>(&item),0,sizeof(item));
}

inline bool galleryStoredIdValid(const char* id,bool emptyAllowed=false) {
  if(!id)return false;
  size_t length=0;
  while(length<kGalleryStoredIdCapacity&&id[length])++length;
  if(!length)return emptyAllowed;
  if(length>=kGalleryStoredIdCapacity)return false;
  for(size_t i=0;i<length;++i){const char c=id[i];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c==':'||c=='.'))return false;}
  return true;
}
inline uint32_t galleryLibraryChecksum(const GalleryLibraryRecord& record) {
  const auto* bytes=reinterpret_cast<const uint8_t*>(&record);
  uint32_t hash=2166136261u;
  for(size_t i=0;i<offsetof(GalleryLibraryRecord,checksum);++i){hash^=bytes[i];hash*=16777619u;}
  return hash;
}
inline uint32_t galleryLibraryChecksumV1(const GalleryLibraryRecordV1& record) {
  const auto* bytes=reinterpret_cast<const uint8_t*>(&record);
  uint32_t hash=2166136261u;
  for(size_t i=0;i<offsetof(GalleryLibraryRecordV1,checksum);++i){hash^=bytes[i];hash*=16777619u;}
  return hash;
}
inline bool galleryExhibitionIdValid(const char* id,bool emptyAllowed=true) {
  if(!id)return false;
  size_t length=0;while(length<41&&id[length])++length;
  if(!length)return emptyAllowed;
  if(length>40)return false;
  for(size_t i=0;i<length;++i){const char c=id[i];if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'))return false;}
  return true;
}
inline bool galleryLibraryValid(const GalleryLibraryState& state) {
  if(state.favoriteCount>kGalleryFavoriteCapacity||state.historyCount>kGalleryHistoryCapacity||state.hiddenCount>kGalleryHiddenCapacity||
     !galleryStoredIdValid(state.pinnedArtworkId,true)||!galleryExhibitionIdValid(state.exhibitionId))return false;
  for(size_t i=0;i<state.favoriteCount;++i){if(!galleryStoredIdValid(state.favoriteArtworkIds[i]))return false;
    for(size_t j=0;j<i;++j)if(!std::strcmp(state.favoriteArtworkIds[i],state.favoriteArtworkIds[j]))return false;}
  for(size_t i=0;i<state.historyCount;++i)if(!galleryStoredIdValid(state.history[i].artworkId))return false;
  for(size_t i=0;i<state.hiddenCount;++i){if(!galleryStoredIdValid(state.hiddenArtworkIds[i]))return false;
    for(size_t j=0;j<i;++j)if(!std::strcmp(state.hiddenArtworkIds[i],state.hiddenArtworkIds[j]))return false;}
  return true;
}
inline bool galleryLibraryValidV1(const GalleryLibraryStateV1& state) {
  if(state.favoriteCount>kGalleryFavoriteCapacity||state.historyCount>kGalleryHistoryCapacity||
     !galleryStoredIdValid(state.pinnedArtworkId,true))return false;
  for(size_t i=0;i<state.favoriteCount;++i){if(!galleryStoredIdValid(state.favoriteArtworkIds[i]))return false;
    for(size_t j=0;j<i;++j)if(!std::strcmp(state.favoriteArtworkIds[i],state.favoriteArtworkIds[j]))return false;}
  for(size_t i=0;i<state.historyCount;++i)if(!galleryStoredIdValid(state.history[i].artworkId))return false;
  return true;
}

class GalleryLibraryStore {
 public:
  bool load(GalleryLibraryState& state) {
    resetGalleryLibraryState(state);
    Preferences preferences;if(!preferences.begin("pixgallery",true))return false;
    const size_t length=preferences.getBytesLength("state");
    bool loaded=false;
    if(length==sizeof(GalleryLibraryRecord)) {
      GalleryLibraryRecord record{};
      const bool read=preferences.getBytes("state",&record,sizeof(record))==sizeof(record);
      if(read&&record.magic==0x47564c31&&record.checksum==galleryLibraryChecksum(record)&&galleryLibraryValid(record.state)){
        state=record.state;loaded=true;
      }
    } else if(length==sizeof(GalleryLibraryRecordV1)) {
      GalleryLibraryRecordV1 record{};
      const bool read=preferences.getBytes("state",&record,sizeof(record))==sizeof(record);
      if(read&&record.magic==0x47564c31&&record.checksum==galleryLibraryChecksumV1(record)&&galleryLibraryValidV1(record.state)){
        std::memcpy(state.pinnedArtworkId,record.state.pinnedArtworkId,sizeof(state.pinnedArtworkId));
        state.favoriteCount=record.state.favoriteCount;
        std::memcpy(state.favoriteArtworkIds,record.state.favoriteArtworkIds,sizeof(state.favoriteArtworkIds));
        state.historyCount=record.state.historyCount;
        std::memcpy(state.history,record.state.history,sizeof(state.history));
        loaded=true;
      }
    }
    preferences.end();
    return loaded;
  }
  bool save(const GalleryLibraryState& state) {
    if(!galleryLibraryValid(state))return false;
    GalleryLibraryRecord record{};record.state=state;record.checksum=galleryLibraryChecksum(record);
    Preferences preferences;if(!preferences.begin("pixgallery",false))return false;
    const bool saved=preferences.putBytes("state",&record,sizeof(record))==sizeof(record);preferences.end();return saved;
  }
};

inline bool galleryIsFavorite(const GalleryLibraryState& state,const char* id) {
  if(!galleryStoredIdValid(id))return false;
  for(size_t i=0;i<state.favoriteCount;++i)if(!std::strcmp(state.favoriteArtworkIds[i],id))return true;
  return false;
}
inline bool galleryToggleFavorite(GalleryLibraryState& state,const char* id) {
  if(!galleryStoredIdValid(id))return false;
  for(size_t i=0;i<state.favoriteCount;++i)if(!std::strcmp(state.favoriteArtworkIds[i],id)){
    for(size_t j=i+1;j<state.favoriteCount;++j)std::memcpy(state.favoriteArtworkIds[j-1],state.favoriteArtworkIds[j],kGalleryStoredIdCapacity);
    --state.favoriteCount;std::memset(state.favoriteArtworkIds[state.favoriteCount],0,kGalleryStoredIdCapacity);return true;
  }
  if(state.favoriteCount>=kGalleryFavoriteCapacity)return false;
  std::strncpy(state.favoriteArtworkIds[state.favoriteCount++],id,kGalleryStoredIdCapacity-1);return true;
}
inline void galleryPinArtwork(GalleryLibraryState& state,const char* id) {
  if(galleryStoredIdValid(id))std::strncpy(state.pinnedArtworkId,id,kGalleryStoredIdCapacity-1);
}
inline void galleryUnpinArtwork(GalleryLibraryState& state) { std::memset(state.pinnedArtworkId,0,sizeof(state.pinnedArtworkId)); }
inline bool gallerySetExhibition(GalleryLibraryState& state,const char* id) {
  if(!galleryExhibitionIdValid(id))return false;
  std::strncpy(state.exhibitionId,id,sizeof(state.exhibitionId)-1);
  return true;
}
inline void gallerySetFavoritesOnly(GalleryLibraryState& state,bool enabled) { state.favoritesOnly=enabled; }
inline bool galleryIsHidden(const GalleryLibraryState& state,const char* id) {
  if(!galleryStoredIdValid(id))return false;
  for(size_t i=0;i<state.hiddenCount;++i)if(!std::strcmp(state.hiddenArtworkIds[i],id))return true;
  return false;
}
inline bool galleryHideArtwork(GalleryLibraryState& state,const char* id) {
  if(!galleryStoredIdValid(id))return false;
  if(galleryIsHidden(state,id))return true;
  if(state.hiddenCount>=kGalleryHiddenCapacity)return false;
  std::strncpy(state.hiddenArtworkIds[state.hiddenCount++],id,kGalleryStoredIdCapacity-1);
  return true;
}
inline bool galleryUnhideArtwork(GalleryLibraryState& state,const char* id) {
  if(!galleryStoredIdValid(id))return false;
  for(size_t i=0;i<state.hiddenCount;++i)if(!std::strcmp(state.hiddenArtworkIds[i],id)){
    for(size_t j=i+1;j<state.hiddenCount;++j)std::memcpy(state.hiddenArtworkIds[j-1],state.hiddenArtworkIds[j],kGalleryStoredIdCapacity);
    --state.hiddenCount;std::memset(state.hiddenArtworkIds[state.hiddenCount],0,kGalleryStoredIdCapacity);return true;
  }
  return false;
}
inline const GalleryHistoryItem* galleryHistoryAt(const GalleryLibraryState& state,size_t index) {
  return index<state.historyCount?&state.history[state.historyCount-1-index]:nullptr;
}
inline void galleryRememberArtwork(GalleryLibraryState& state,const char* id,uint32_t shownAt) {
  if(!galleryStoredIdValid(id))return;
  size_t found=state.historyCount;
  for(size_t i=0;i<state.historyCount;++i)if(!std::strcmp(state.history[i].artworkId,id)){found=i;break;}
  if(found<state.historyCount){for(size_t i=found+1;i<state.historyCount;++i)state.history[i-1]=state.history[i];--state.historyCount;}
  if(state.historyCount==kGalleryHistoryCapacity){for(size_t i=1;i<state.historyCount;++i)state.history[i-1]=state.history[i];--state.historyCount;}
  auto& item=state.history[state.historyCount++];resetGalleryHistoryItem(item);
  std::strncpy(item.artworkId,id,sizeof(item.artworkId)-1);item.shownAt=shownAt;
}
inline bool galleryWasRecentlyShown(const GalleryLibraryState& state,const char* id,uint32_t now,uint32_t periodSeconds=30u*24u*60u*60u) {
  if(!galleryStoredIdValid(id))return false;
  for(size_t i=0;i<state.historyCount;++i)if(!std::strcmp(state.history[i].artworkId,id)){
    const uint32_t shownAt=state.history[i].shownAt;return shownAt<=now&&now-shownAt<=periodSeconds;
  }
  return false;
}
} // namespace pixovue
