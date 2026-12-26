import assert from 'node:assert/strict';
import test from 'node:test';
import {gallerySearchPage,selectArtwork,type GalleryCandidate} from '../src/gallery/model.ts';

const providers=['aic','met','cleveland','rijksmuseum','europeana','smithsonian','japan-search'] as const;
const fineArt=new Set(['aic','met','cleveland','rijksmuseum']);
const themes=['fine-art','time-travel','historical-atlas','natural-history','vintage-design','japanese-heritage'] as const;
const limits={aic:100,met:100,cleveland:100,rijksmuseum:23,europeana:100,smithsonian:100,'japan-search':50};

function mixedTheme(hour:number,index:number){
  const art=providers.filter(provider=>fineArt.has(provider));
  const dedicated=new Set(Array.from({length:3},(_,offset)=>art[(hour+offset)%art.length]!));
  return (dedicated.has(providers[index]!)?'fine-art':themes[(hour+index)%themes.length]!);
}

test('mixed discovery does not repeat an exact provider/theme/page within 12 hours',()=>{
  for(const [index,provider] of providers.entries()){
    const conditions=Array.from({length:12},(_,hour)=>{
      const theme=mixedTheme(hour,index);
      return `${theme}/${gallerySearchPage(hour,provider)}`;
    });
    assert.equal(new Set(conditions).size,12,provider);
    for(const hour of [0,1,2,3,4,5,6,7,8,9,10,11]){
      for(const offset of [12,24,48])assert.notEqual(gallerySearchPage(hour,provider),gallerySearchPage(hour+offset,provider));
    }
    for(const condition of conditions){
      const page=Number(condition.slice(condition.lastIndexOf('/')+1));
      assert.ok(page>=1&&page<=limits[provider],`${provider} page ${page}`);
    }
  }
});

const candidate=(provider:string,id:string,title:string,creator:string,category='fine-art'):GalleryCandidate=>({
  provider,providerId:id,title,creator,category:category as GalleryCandidate['category'],
  creationDateStart:1900,image:{url:'https://example.org/image.jpg'},sourceUrl:'https://example.org/work',
});

test('ranking penalizes repeated provider, category, creator, and title family while retaining quality',()=>{
  const works=[
    candidate('aic','1','Blue series I','Same Artist'),candidate('aic','2','Blue series II','Same Artist'),
    candidate('met','3','Red landscape','Other Artist'),candidate('cleveland','4','Green portrait','Third Artist','natural-history'),
  ];
  const selected=selectArtwork(works,'rotation',4);
  assert.equal(selected.length,4);
  assert.notEqual(selected[0]?.provider,selected[1]?.provider);
  assert.notEqual(selected[1]?.creator,selected[2]?.creator);
});
