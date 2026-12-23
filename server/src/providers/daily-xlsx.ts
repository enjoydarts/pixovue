type Cell=string|number|null;
export type DailyWorkbookSheet={name:string;rows:Cell[][]};
const utf8=new TextDecoder();
function ascii(bytes:Uint8Array,offset:number,length:number):string{return new TextDecoder('latin1').decode(bytes.subarray(offset,offset+length));}
function u16(view:DataView,offset:number):number{return view.getUint16(offset,true);}
function u32(view:DataView,offset:number):number{return view.getUint32(offset,true);}
async function inflateRaw(bytes:Uint8Array,maxOutput=8_000_000):Promise<Uint8Array>{
  const stream=new DecompressionStream('deflate-raw');const writer=stream.writable.getWriter();
  const output=new Response(stream.readable).arrayBuffer();
  await writer.write(bytes as unknown as BufferSource);await writer.close();
  const result=new Uint8Array(await output);
  if(result.length>maxOutput)throw new Error('xlsx expanded file too large');return result;
}
async function zipEntries(bytes:Uint8Array):Promise<Map<string,Uint8Array>>{
  if(bytes.length<22||bytes.length>4_000_000)throw new Error('xlsx archive size invalid');
  const view=new DataView(bytes.buffer,bytes.byteOffset,bytes.byteLength);let eocd=-1;
  for(let at=bytes.length-22;at>=Math.max(0,bytes.length-65_557);at--){if(u32(view,at)===0x06054b50){eocd=at;break;}}
  if(eocd<0)throw new Error('xlsx zip directory missing');
  const count=u16(view,eocd+10),directorySize=u32(view,eocd+12),directoryOffset=u32(view,eocd+16);
  if(count>128||directoryOffset+directorySize>bytes.length)throw new Error('xlsx zip directory invalid');
  const output=new Map<string,Uint8Array>();let cursor=directoryOffset;
  for(let index=0;index<count;index++){
    if(u32(view,cursor)!==0x02014b50||cursor+46>bytes.length)throw new Error('xlsx central entry invalid');
    const method=u16(view,cursor+10),compressed=u32(view,cursor+20),uncompressed=u32(view,cursor+24),nameLen=u16(view,cursor+28),extraLen=u16(view,cursor+30),commentLen=u16(view,cursor+32),localOffset=u32(view,cursor+42);
    if(uncompressed>8_000_000||compressed>4_000_000||cursor+46+nameLen+extraLen+commentLen>bytes.length)throw new Error('xlsx entry too large');
    const name=utf8.decode(bytes.subarray(cursor+46,cursor+46+nameLen));
    if(name.includes('..')||name.startsWith('/')||name.includes('\\'))throw new Error('xlsx path rejected');
    if(u32(view,localOffset)!==0x04034b50||localOffset+30>bytes.length)throw new Error('xlsx local entry invalid');
    const localName=u16(view,localOffset+26),localExtra=u16(view,localOffset+28),start=localOffset+30+localName+localExtra,end=start+compressed;
    if(end>bytes.length)throw new Error('xlsx compressed data invalid');
    if(!name.endsWith('/')){
      const payload=bytes.subarray(start,end);let data:Uint8Array;
      if(method===0)data=new Uint8Array(payload);
      else if(method===8)data=await inflateRaw(payload);
      else throw new Error('xlsx compression not supported');
      if(data.length!==uncompressed)throw new Error('xlsx uncompressed size mismatch');
      output.set(name,data);
    }
    cursor+=46+nameLen+extraLen+commentLen;
  }
  return output;
}
function xmlUnescape(value:string):string{return value.replace(/&lt;/g,'<').replace(/&gt;/g,'>').replace(/&quot;/g,'"').replace(/&apos;/g,"'").replace(/&amp;/g,'&').replace(/&#(\d+);/g,(_,n:string)=>String.fromCodePoint(Number(n))).replace(/&#x([0-9a-f]+);/gi,(_,n:string)=>String.fromCodePoint(parseInt(n,16)));}
function attribute(tag:string,name:string):string|null{
  const match=new RegExp(`(?:^|\\s)(?:[\\w.-]+:)?${name}\\s*=\\s*(?:"([^"]*)"|'([^']*)')`).exec(tag);
  return match?xmlUnescape(match[1]??match[2]??''):null;
}
function colIndex(reference:string):number{
  const letters=/^[A-Z]+/.exec(reference.toUpperCase())?.[0];if(!letters)return -1;
  let value=0;for(const char of letters)value=value*26+char.charCodeAt(0)-64;return value-1;
}
function excelDate(value:number):string|null{
  if(!Number.isFinite(value)||value<20_000||value>90_000)return null;
  return new Date(Date.UTC(1899,11,30)+Math.floor(value)*86_400_000).toISOString().slice(0,10);
}
function sharedStrings(xml:string):string[]{
  const out:string[]=[];for(const match of xml.matchAll(/<(?:\w+:)?si\b[^>]*>([\s\S]*?)<\/(?:\w+:)?si\s*>/g)){
    const text=[...match[1]!.matchAll(/<(?:\w+:)?t(?:\s[^>]*)?>([\s\S]*?)<\/(?:\w+:)?t\s*>/g)].map(item=>xmlUnescape(item[1]!)).join('');out.push(text);
  }return out;
}
function parseSheet(name:string,xml:string,strings:string[]):DailyWorkbookSheet{
  const rows:Cell[][]=[];
  for(const rowMatch of xml.matchAll(/<(?:\w+:)?row\b[^>]*>([\s\S]*?)<\/(?:\w+:)?row\s*>/g)){
    const rowIndex=Number(attribute(rowMatch[0]!.slice(0,rowMatch[0]!.indexOf('>')+1),'r'));
    if(!Number.isInteger(rowIndex)||rowIndex<1||rowIndex>10_000)throw new Error('xlsx row index invalid');
    const row:Cell[]=[];
    for(const cellMatch of rowMatch[1]!.matchAll(/<(?:\w+:)?c\b([^>]*)>([\s\S]*?)<\/(?:\w+:)?c\s*>/g)){
      const ref=attribute(`<c${cellMatch[1]}>`,'r'),type=attribute(`<c${cellMatch[1]}>`,'t'),index=ref?colIndex(ref):-1;
      if(index<0||index>=256)continue;
      let raw:string|null=null;const inline=/<(?:\w+:)?is\b[^>]*>([\s\S]*?)<\/(?:\w+:)?is\s*>/.exec(cellMatch[2]!);
      if(inline)raw=[...inline[1]!.matchAll(/<(?:\w+:)?t(?:\s[^>]*)?>([\s\S]*?)<\/(?:\w+:)?t\s*>/g)].map(item=>xmlUnescape(item[1]!)).join('');
      else raw=/<(?:\w+:)?v\b[^>]*>([\s\S]*?)<\/(?:\w+:)?v\s*>/.exec(cellMatch[2]!)?.[1]??null;
      if(raw===null)continue;
      let cell:Cell=xmlUnescape(raw);
      if(type==='s')cell=strings[Number(raw)]??null;
      else if(type==='inlineStr')cell=xmlUnescape(raw);
      else if(type==='b')cell=raw==='1'?'TRUE':'FALSE';
      else if(type==='n'||type===null){const numeric=Number(raw);if(Number.isFinite(numeric)){cell=excelDate(numeric)??numeric;}}
      row[index]=cell;
    }
    rows[rowIndex-1]=row;
    if(rows.length>10_000)throw new Error('xlsx row count exceeded');
  }
  return {name,rows};
}

/** Parses only bounded XLSX data files; it never evaluates formulas or fetches external workbook links. */
export async function parseDailyXlsx(bytes:Uint8Array):Promise<DailyWorkbookSheet[]>{
  const entries=await zipEntries(bytes);const workbook=entries.get('xl/workbook.xml'),relations=entries.get('xl/_rels/workbook.xml.rels');
  if(!workbook||!relations)throw new Error('xlsx workbook manifest missing');
  const relationMap=new Map<string,string>();
  for(const match of utf8.decode(relations).matchAll(/<(?:\w+:)?Relationship\b[^>]*>/g)){
    const id=attribute(match[0],'Id'),target=attribute(match[0],'Target');if(id&&target&&!target.includes('..'))relationMap.set(id,target.replace(/^\//,'').startsWith('xl/')?target.replace(/^\//,''):`xl/${target.replace(/^\//,'')}`);
  }
  const shared=entries.get('xl/sharedStrings.xml'),strings=shared?sharedStrings(utf8.decode(shared)):[];
  const sheets:DailyWorkbookSheet[]=[];
  for(const match of utf8.decode(workbook).matchAll(/<(?:\w+:)?sheet\b[^>]*>/g)){
    const name=attribute(match[0],'name'),id=attribute(match[0],'id'),target=id?relationMap.get(id):null;
    if(!name||!target||!target.startsWith('xl/worksheets/'))continue;
    const data=entries.get(target);if(!data)throw new Error('xlsx worksheet missing');
    sheets.push(parseSheet(name,utf8.decode(data),strings));
  }
  if(!sheets.length)throw new Error('xlsx has no readable worksheet');
  return sheets;
}
