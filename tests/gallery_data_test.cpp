#include <cassert>
#include <cstring>
#include <string>

#include "GalleryData.hpp"
#include "GalleryLibrary.hpp"

using namespace pixovue;
int main(){
  const std::string hash(64,'a');
  std::string json=R"({"payload":{"artworks":[{"id":"fixture:1","title":"","provider":"fixture","category":"","image":{"id":")"+hash+R"("},"rights":{}}],"exhibitions":[{"id":"winter-show","title":"冬の展示"}]}})";
  GalleryData data;
  assert(decodeGallery(reinterpret_cast<const uint8_t*>(json.data()),json.size(),data));
  assert(data.valid&&data.count==1&&!std::strcmp(data.artworks[0].provider,"fixture"));
  assert(data.exhibitionCount==1&&!std::strcmp(data.exhibitions[0].id,"winter-show"));
  assert(!data.artworks[0].title[0]&&data.artworks[0].imageWidth==0);
  std::string longTitle;for(int i=0;i<100;++i)longTitle+="絵";
  const std::string longJson=R"({"payload":{"artworks":[{"id":"fixture:2","title":")"+longTitle+R"(","image":{"id":")"+hash+R"("}}]}})";
  assert(decodeGallery(reinterpret_cast<const uint8_t*>(longJson.data()),longJson.size(),data));
  assert(std::strlen(data.artworks[0].title)==192);
  const std::string qrBits=std::string(72,'A')+"AAA=";
  const std::string detailJson=R"({"payload":{"artworks":[{"id":"fixture:qr","title":"QR sample","image":{"id":")"+hash+R"("},"qr":{"size":21,"bits":")"+qrBits+R"("}}]}})";
  assert(decodeGallery(reinterpret_cast<const uint8_t*>(detailJson.data()),detailJson.size(),data));
  assert(data.artworks[0].hasQr&&data.artworks[0].qrSize==21&&data.artworks[0].qrBits[0]==0);
  const std::string invalidQr=R"({"payload":{"artworks":[{"id":"fixture:qr","image":{"id":")"+hash+R"("},"qr":{"size":22,"bits":")"+qrBits+R"("}}]}})";
  assert(!decodeGallery(reinterpret_cast<const uint8_t*>(invalidQr.data()),invalidQr.size(),data));
  char providers[128];galleryProviderQuery(0xff,providers,sizeof(providers));
  assert(!std::strcmp(providers,"europeana,aic,met,cleveland,smithsonian,japan-search,ndl,rijksmuseum"));
  galleryProviderQuery(0x20,providers,sizeof(providers));
  assert(!std::strcmp(providers,"japan-search"));
  assert(!std::strcmp(galleryThemeQuery(GalleryTheme::JapaneseHeritage),"japanese-heritage"));
  const auto broken=json.find(hash);json.replace(broken,64,std::string(64,'G'));
  assert(!decodeGallery(reinterpret_cast<const uint8_t*>(json.data()),json.size(),data));
  assert(!data.valid&&!data.count);
  GalleryLibraryState library{};
  assert(galleryToggleFavorite(library,"fixture:1")&&galleryIsFavorite(library,"fixture:1"));
  galleryPinArtwork(library,"fixture:1");galleryRememberArtwork(library,"fixture:1",1000);
  assert(gallerySetExhibition(library,"winter-show"));
  gallerySetFavoritesOnly(library,true);
  assert(galleryHideArtwork(library,"fixture:2")&&galleryIsHidden(library,"fixture:2"));
  assert(galleryWasRecentlyShown(library,"fixture:1",1001));
  GalleryLibraryStore store;assert(store.save(library));
  GalleryLibraryState restored{};assert(store.load(restored));
  assert(galleryIsFavorite(restored,"fixture:1")&&!std::strcmp(restored.pinnedArtworkId,"fixture:1"));
  assert(restored.favoritesOnly&&!std::strcmp(restored.exhibitionId,"winter-show")&&galleryIsHidden(restored,"fixture:2"));
  assert(galleryWasRecentlyShown(restored,"fixture:1",1001));
  const auto* history=galleryHistoryAt(restored,0);assert(history&&!std::strcmp(history->artworkId,"fixture:1")&&galleryHistoryAt(restored,restored.historyCount)==nullptr);
  GalleryLibraryRecordV1 oldRecord{};std::strcpy(oldRecord.state.pinnedArtworkId,"fixture:legacy");
  oldRecord.state.favoriteCount=1;std::strcpy(oldRecord.state.favoriteArtworkIds[0],"fixture:old-fav");
  oldRecord.checksum=galleryLibraryChecksumV1(oldRecord);
  Preferences legacyPreferences;assert(legacyPreferences.begin("pixgallery",false));
  assert(legacyPreferences.putBytes("state",&oldRecord,sizeof(oldRecord))==sizeof(oldRecord));legacyPreferences.end();
  GalleryLibraryState migrated{};assert(store.load(migrated));
  assert(!std::strcmp(migrated.pinnedArtworkId,"fixture:legacy")&&galleryIsFavorite(migrated,"fixture:old-fav"));
  assert(!migrated.favoritesOnly&&!migrated.exhibitionId[0]&&!migrated.hiddenCount);
}
