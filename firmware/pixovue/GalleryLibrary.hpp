#pragma once

#include <Preferences.h>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include "GalleryData.hpp"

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
inline bool gallerySkipId(const char* id) {
  if(!id||std::strlen(id)!=64)return false;
  for(size_t i=0;i<64;++i)if(!((id[i]>='0'&&id[i]<='9')||(id[i]>='a'&&id[i]<='f')))return false;
  return true;
}
inline void galleryBuildSkip(char* output,size_t capacity,const GalleryLibraryState& library,
                           const GalleryData* batch,uint32_t now) {
  if(!output||capacity<5){if(output&&capacity)output[0]='\0';return;}
  output[0]='\0';size_t used=0,count=0;char seen[38][5]{};
  const auto append=[&](const char* id){
    if(count>=38||!gallerySkipId(id)||used+4>=capacity)return;
    char prefix[5]{};std::memcpy(prefix,id,4);
    for(size_t i=0;i<count;++i)if(!std::strcmp(seen[i],prefix))return;
    std::memcpy(seen[count++],prefix,5);std::memcpy(output+used,prefix,4);used+=4;output[used]='\0';
  };
  // Prefer explicit exclusions and works in the current batch, then newest history.
  for(size_t i=0;i<library.hiddenCount;++i)append(library.hiddenArtworkIds[i]);
  if(batch)for(size_t i=0;i<batch->count;++i)append(batch->artworks[i].id);
  for(size_t i=0;i<library.historyCount;++i){
    const auto& entry=library.history[library.historyCount-1-i];
    if(entry.shownAt<=now&&now-entry.shownAt<=30u*24*3600)append(entry.artworkId);
  }
}
inline constexpr size_t kGalleryTransientImageFailureCapacity=kGalleryArtworkCapacity;
inline constexpr uint8_t kGalleryTransientImageFailureThreshold=2;
inline constexpr uint32_t kGalleryTransientImageFailureCooldownSeconds=15u*60u;
struct GalleryTransientImageFailure { char imageId[65]{}; uint8_t attempts=0; uint32_t retryAfter=0; };
struct GalleryTransientImageFailures {
  GalleryTransientImageFailure entries[kGalleryTransientImageFailureCapacity]{};
  uint8_t nextReplacement=0;
};
inline bool galleryTransientImageUnavailable(const GalleryTransientImageFailures& failures,const char* imageId,uint32_t nowSeconds) {
  if(!imageId||!imageId[0])return false;
  for(const auto& failure:failures.entries){
    if(!failure.imageId[0]||std::strcmp(failure.imageId,imageId))continue;
    return failure.retryAfter&&static_cast<int32_t>(failure.retryAfter-nowSeconds)>0;
  }
  return false;
}
inline bool galleryRecordTransientImageFailure(GalleryTransientImageFailures& failures,const char* imageId,uint32_t nowSeconds) {
  if(!imageId||!imageId[0]||std::strlen(imageId)>=sizeof(failures.entries[0].imageId))return false;
  GalleryTransientImageFailure* entry=nullptr;
  for(auto& failure:failures.entries)if(!std::strcmp(failure.imageId,imageId)){entry=&failure;break;}
  if(!entry){
    for(auto& failure:failures.entries)if(!failure.imageId[0]){entry=&failure;break;}
    if(!entry){entry=&failures.entries[failures.nextReplacement%kGalleryTransientImageFailureCapacity];
      failures.nextReplacement=static_cast<uint8_t>((failures.nextReplacement+1)%kGalleryTransientImageFailureCapacity);}
    *entry={};std::strncpy(entry->imageId,imageId,sizeof(entry->imageId)-1);
  }
  if(entry->retryAfter&&static_cast<int32_t>(entry->retryAfter-nowSeconds)>0)return true;
  if(entry->retryAfter){entry->attempts=0;entry->retryAfter=0;}
  if(entry->attempts<kGalleryTransientImageFailureThreshold)++entry->attempts;
  if(entry->attempts<kGalleryTransientImageFailureThreshold)return false;
  entry->retryAfter=nowSeconds+kGalleryTransientImageFailureCooldownSeconds;
  return true;
}
inline void galleryClearTransientImageFailure(GalleryTransientImageFailures& failures,const char* imageId) {
  if(!imageId||!imageId[0])return;
  for(auto& failure:failures.entries)if(!std::strcmp(failure.imageId,imageId)){failure={};return;}
}
inline bool galleryHasUnseenArtwork(const GalleryData& data,const GalleryLibraryState& library,uint32_t nowSeconds,
                                    const GalleryTransientImageFailures* failures=nullptr) {
  for(size_t i=0;i<data.count;++i){
    const auto& artwork=data.artworks[i];
    if(galleryIsHidden(library,artwork.id)||galleryWasRecentlyShown(library,artwork.id,nowSeconds))continue;
    if(failures&&galleryTransientImageUnavailable(*failures,artwork.imageId,nowSeconds))continue;
    return true;
  }
  return false;
}
inline bool galleryCatalogRefillDue(const GalleryData& data,const GalleryLibraryState& library,uint32_t nowSeconds,
                                    uint32_t nowMillis,uint32_t lastAttemptMillis,bool hasAttempted,
                                    uint32_t minimumIntervalMillis=3600000u,
                                    const GalleryTransientImageFailures* failures=nullptr) {
  if(galleryHasUnseenArtwork(data,library,nowSeconds,failures))return false;
  return !hasAttempted||static_cast<int32_t>(nowMillis-lastAttemptMillis)>=static_cast<int32_t>(minimumIntervalMillis);
}
inline size_t galleryAdjacentArtworkIndex(const GalleryData& data,const GalleryLibraryState& library,
                                          size_t current,int direction,uint32_t nowSeconds,
                                          const GalleryTransientImageFailures* failures=nullptr) {
  if(!data.count||current>=data.count)return 0;
  const int step=direction<0?-1:1;
  size_t nearestAvailable=current;
  for(size_t distance=1;distance<data.count;++distance){
    const size_t index=step<0?(current+data.count-(distance%data.count))%data.count:
                              (current+distance)%data.count;
    const char* id=data.artworks[index].id;
    if(galleryIsHidden(library,id))continue;
    if(failures&&galleryTransientImageUnavailable(*failures,data.artworks[index].imageId,nowSeconds))continue;
    if(nearestAvailable==current)nearestAvailable=index;
    if(!galleryWasRecentlyShown(library,id,nowSeconds))return index;
  }
  return nearestAvailable;
}
} // namespace pixovue
