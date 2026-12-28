#include <cassert>
#include <cstring>
#include <string>

#include "GalleryData.hpp"
#include "GalleryLibrary.hpp"

using namespace pixovue;
int main(){
  static_assert(kGalleryExhibitionCapacity==9);
  assert(!galleryWikimediaAllowed(0x7f,true,false));
  assert(!galleryWikimediaAllowed(0xff,false,false));
  assert(galleryWikimediaAllowed(0xff,true,false));
  assert(galleryWikimediaAllowed(0xff,false,true));
  // Only real artwork digests enter the request, in priority order. A metadata
  // refresh must not exclude works that were only prefetched.
  GalleryLibraryState remembered{};
  const auto key=[](const char* prefix){return std::string(prefix)+std::string(60,'a');};
  galleryRememberArtwork(remembered,key("cccc").c_str(),100);
  galleryRememberArtwork(remembered,key("aaaa").c_str(),3000000);
  galleryRememberArtwork(remembered,key("bbbb").c_str(),3000001);
  galleryRememberArtwork(remembered,"fixture:1",3000002);
  galleryHideArtwork(remembered,key("dead").c_str());
  GalleryData batch{};batch.count=2;
  std::strcpy(batch.artworks[0].id,key("1234").c_str());
  std::strcpy(batch.artworks[1].id,key("aaaa").c_str());
  char skip[153]{};
  galleryBuildSkip(skip,sizeof skip,remembered,nullptr,3000002);
  assert(!std::strcmp(skip,"deadbbbbaaaa"));
  galleryBuildSkip(skip,sizeof skip,remembered,&batch,3000002);
  assert(!std::strcmp(skip,"dead1234aaaabbbb"));
  galleryBuildSkip(skip,10,remembered,&batch,3000002);
  assert(!std::strcmp(skip,"dead1234"));

  const std::string hash(64,'a');
  std::string json=R"({"payload":{"artworks":[{"id":"fixture:1","title":"","provider":"fixture","category":"","image":{"id":")"+hash+R"("},"rights":{}}],"exhibitions":[{"id":"winter-show","title":"冬の展示"}]}})";
  GalleryData data;
  assert(decodeGallery(reinterpret_cast<const uint8_t*>(json.data()),json.size(),data));
  assert(data.valid&&data.count==1&&!std::strcmp(data.artworks[0].provider,"fixture"));
  assert(data.exhibitionCount==1&&!std::strcmp(data.exhibitions[0].id,"winter-show"));
  assert(!data.artworks[0].title[0]&&data.artworks[0].imageWidth==0);
  assert(sizeof(data.descriptionLong)==2001);
  std::string nineShows=R"({"payload":{"artworks":[],"exhibitions":[)";
  for(unsigned i=0;i<9;++i){if(i)nineShows+=',';nineShows+="{\"id\":\"show-"+std::to_string(i)+"\",\"title\":\"Show\"}";}
  nineShows+="]}}";
  assert(decodeGallery(reinterpret_cast<const uint8_t*>(nineShows.data()),nineShows.size(),data));
  assert(data.exhibitionCount==9&&!std::strcmp(data.exhibitions[8].id,"show-8"));
  nineShows.insert(nineShows.size()-3,R"(,{"id":"show-9","title":"Show"})");
  assert(!decodeGallery(reinterpret_cast<const uint8_t*>(nineShows.data()),nineShows.size(),data));
  const std::string wikimediaJson=R"({"payload":{"artworks":[{"id":"commons:1","provider":"wikimedia","image":{"id":")"+hash+R"("}}]}})";
  assert(!decodeGallery(reinterpret_cast<const uint8_t*>(wikimediaJson.data()),wikimediaJson.size(),data));
  assert(decodeGallery(reinterpret_cast<const uint8_t*>(wikimediaJson.data()),wikimediaJson.size(),data,true));
  assert(!std::strcmp(data.artworks[0].provider,"wikimedia"));
  std::string extendedDescription;for(int i=0;i<500;++i)extendedDescription+="展";
  const std::string longDetailResponse=R"({"payload":{"descriptionLong":")"+extendedDescription+R"(","descriptionLongAi":true,"artworks":[{"id":"fixture:long","title":"Long description","image":{"id":")"+hash+R"("}}]}})";
  assert(decodeGallery(reinterpret_cast<const uint8_t*>(longDetailResponse.data()),longDetailResponse.size(),data));
  assert(std::strlen(data.descriptionLong)==1500&&!std::strcmp(data.descriptionLong,extendedDescription.c_str()));
  assert(data.descriptionLongAi&&std::strlen(data.artworks[0].descriptionJa)==0);
  std::string fourByteDescription;for(int i=0;i<500;++i)fourByteDescription+="𠮷";
  const std::string maxByteDetailResponse=R"({"payload":{"descriptionLong":")"+fourByteDescription+R"(","artworks":[{"id":"fixture:long-utf8","image":{"id":")"+hash+R"("}}]}})";
  assert(decodeGallery(reinterpret_cast<const uint8_t*>(maxByteDetailResponse.data()),maxByteDetailResponse.size(),data));
  assert(std::strlen(data.descriptionLong)==2000&&!std::strcmp(data.descriptionLong,fourByteDescription.c_str()));
  assert(!data.descriptionLongAi);
  const std::string oversized=maxByteDetailResponse.substr(0,maxByteDetailResponse.find(fourByteDescription))+
      "a"+maxByteDetailResponse.substr(maxByteDetailResponse.find(fourByteDescription));
  assert(!decodeGallery(reinterpret_cast<const uint8_t*>(oversized.data()),oversized.size(),data));
  assert(!data.valid&&!data.descriptionLong[0]);
  const std::string invalidLongDetail=R"({"payload":{"descriptionLong":"text","descriptionLongAi":"true","artworks":[{"id":"fixture:long","image":{"id":")"+hash+R"("}}]}})";
  assert(!decodeGallery(reinterpret_cast<const uint8_t*>(invalidLongDetail.data()),invalidLongDetail.size(),data));
  assert(!data.valid&&!data.descriptionLong[0]&&!data.descriptionLongAi);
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

  GalleryData navigation{};navigation.count=4;
  std::strcpy(navigation.artworks[0].id,"fixture:0");
  std::strcpy(navigation.artworks[1].id,"fixture:1");
  std::strcpy(navigation.artworks[2].id,"fixture:2");
  std::strcpy(navigation.artworks[3].id,"fixture:3");
  GalleryLibraryState navigationLibrary{};
  galleryRememberArtwork(navigationLibrary,"fixture:1",900);
  assert(galleryAdjacentArtworkIndex(navigation,navigationLibrary,0,1,1000)==2);
  assert(galleryAdjacentArtworkIndex(navigation,navigationLibrary,3,-1,1000)==2);
  assert(galleryHideArtwork(navigationLibrary,"fixture:2"));
  assert(galleryAdjacentArtworkIndex(navigation,navigationLibrary,0,1,1000)==3);
  assert(galleryAdjacentArtworkIndex(navigation,navigationLibrary,3,-1,1000)==0);
  galleryRememberArtwork(navigationLibrary,"fixture:3",900);
  galleryRememberArtwork(navigationLibrary,"fixture:0",900);
  assert(galleryAdjacentArtworkIndex(navigation,navigationLibrary,0,1,1000)==1);
  assert(galleryAdjacentArtworkIndex(navigation,navigationLibrary,3,-1,1000)==1);
  assert(!galleryHasUnseenArtwork(navigation,navigationLibrary,1000));
  assert(galleryCatalogRefillDue(navigation,navigationLibrary,1000,5000,0,false));
  assert(galleryCatalogRefillDue(navigation,navigationLibrary,1000,3600500,500, true));
  assert(!galleryCatalogRefillDue(navigation,navigationLibrary,1000,3600499,500, true));
  assert(galleryCatalogRefillDue(navigation,navigationLibrary,1000,1000,0,false));
  GalleryLibraryState unseenLibrary{};
  assert(galleryHasUnseenArtwork(navigation,unseenLibrary,1000));
  assert(!galleryCatalogRefillDue(navigation,unseenLibrary,1000,1000,0,false));
  assert(!galleryCatalogRefillDue(navigation,navigationLibrary,1000,0x00000000u,0xfff00000u,true));
  assert(galleryCatalogRefillDue(navigation,navigationLibrary,1000,0x00380000u,0xfff00000u,true));
  GalleryData singleton{};singleton.count=1;std::strcpy(singleton.artworks[0].id,"fixture:single");
  GalleryLibraryState singletonLibrary{};galleryRememberArtwork(singletonLibrary,"fixture:single",900);
  assert(!galleryHasUnseenArtwork(singleton,singletonLibrary,1000));
  assert(galleryCatalogRefillDue(singleton,singletonLibrary,1000,3601000,500,true));
  assert(galleryHasUnseenArtwork(singleton,singletonLibrary,1000+30u*24u*60u*60u+1));
  GalleryData failuresCatalog{};failuresCatalog.count=3;
  std::strcpy(failuresCatalog.artworks[0].id,"fixture:good");std::strcpy(failuresCatalog.artworks[0].imageId,"good-image");
  std::strcpy(failuresCatalog.artworks[1].id,"fixture:bad");std::strcpy(failuresCatalog.artworks[1].imageId,"bad-image");
  std::strcpy(failuresCatalog.artworks[2].id,"fixture:next");std::strcpy(failuresCatalog.artworks[2].imageId,"next-image");
  GalleryTransientImageFailures failures{};
  assert(!galleryRecordTransientImageFailure(failures,"bad-image",1000));
  assert(!galleryTransientImageUnavailable(failures,"bad-image",1000));
  assert(galleryRecordTransientImageFailure(failures,"bad-image",1010));
  assert(galleryTransientImageUnavailable(failures,"bad-image",1010));
  assert(galleryAdjacentArtworkIndex(failuresCatalog,GalleryLibraryState{},0,1,1010,&failures)==2);
  assert(galleryHasUnseenArtwork(failuresCatalog,GalleryLibraryState{},1010,&failures));
  assert(!galleryCatalogRefillDue(failuresCatalog,GalleryLibraryState{},1010,2000,1000,true,1000,&failures));
  galleryClearTransientImageFailure(failures,"bad-image");
  assert(!galleryTransientImageUnavailable(failures,"bad-image",1010));
  assert(galleryAdjacentArtworkIndex(failuresCatalog,GalleryLibraryState{},0,1,1010,&failures)==1);
  GalleryTransientImageFailures allFailed{};
  for(const char* imageId:{"bad-image","good-image","next-image"}){
    assert(!galleryRecordTransientImageFailure(allFailed,imageId,1000));
    assert(galleryRecordTransientImageFailure(allFailed,imageId,1010));
  }
  assert(galleryAdjacentArtworkIndex(failuresCatalog,GalleryLibraryState{},0,1,1010,&allFailed)==0);
  assert(galleryCatalogRefillDue(failuresCatalog,GalleryLibraryState{},1010,2000,1000,true,1000,&allFailed));
  assert(!galleryTransientImageUnavailable(allFailed,"bad-image",1010+kGalleryTransientImageFailureCooldownSeconds));
  assert(galleryHideArtwork(navigationLibrary,"fixture:0"));
  assert(galleryHideArtwork(navigationLibrary,"fixture:1"));
  assert(galleryAdjacentArtworkIndex(navigation,navigationLibrary,3,1,1000)==3);
}
