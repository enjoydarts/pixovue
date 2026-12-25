import qrcode from 'qrcode-generator';
import {galleryUrl, type GalleryArtwork, type GallerySourceQr} from './model.ts';

export const maxGalleryQrSide = 49;
const maxSourceUrlBytes = 192;
const credentialParams = /^(?:api[_-]?key|key|access[_-]?token|token|auth(?:orization)?|signature|sig|password|x-amz-.+)$/iu;

export function gallerySourceQr(source:unknown):GallerySourceQr|null {
  const url=galleryUrl(source);
  if(!url||url.href.length>maxSourceUrlBytes||/[^\x21-\x7E]/u.test(url.href)||
     Array.from(url.searchParams.keys()).some(name=>credentialParams.test(name)))return null;
  try{
    const qr=qrcode(0,'L');
    qr.addData(url.href,'Byte');
    qr.make();
    const size=qr.getModuleCount();
    if(size<21||size>maxGalleryQrSide)return null;
    const bytes=new Uint8Array(Math.ceil(size*size/8));
    for(let row=0;row<size;row++)for(let column=0;column<size;column++){
      if(!qr.isDark(row,column))continue;
      const bit=row*size+column;
      bytes[bit>>3]=bytes[bit>>3]!|(0x80>>(bit%8));
    }
    return {size,bits:btoa(String.fromCharCode(...bytes))};
  }catch{return null;}
}

export function galleryDetailArtwork(artwork:GalleryArtwork):GalleryArtwork {
  const qr=gallerySourceQr(artwork.sourceUrl);
  return qr?{...artwork,qr}:artwork;
}
