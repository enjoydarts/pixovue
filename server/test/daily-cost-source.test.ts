import assert from 'node:assert/strict';
import test from 'node:test';
import {fetchMaffVegetableWholesale,parseMaffVegetableWorkbook,discoverMaffVegetableWorkbookUrl} from '../src/providers/daily-cost-source.ts';
import {parseDailyXlsx} from '../src/providers/daily-xlsx.ts';

function zipStored(files:Record<string,string>):Uint8Array{
 const encoder=new TextEncoder(),parts:Uint8Array[]=[],central:Uint8Array[]=[];let offset=0;
 const header=(length:number,fn:(view:DataView)=>void)=>{const bytes=new Uint8Array(length);fn(new DataView(bytes.buffer));return bytes;};
 for(const [name,contents] of Object.entries(files)){
  const n=encoder.encode(name),data=encoder.encode(contents);
  const local=header(30,(v)=>{v.setUint32(0,0x04034b50,true);v.setUint16(4,20,true);v.setUint16(8,0,true);v.setUint32(18,data.length,true);v.setUint32(22,data.length,true);v.setUint16(26,n.length,true);});
  parts.push(local,n,data);
  const entry=header(46,(v)=>{v.setUint32(0,0x02014b50,true);v.setUint16(4,20,true);v.setUint16(6,20,true);v.setUint16(10,0,true);v.setUint32(20,data.length,true);v.setUint32(24,data.length,true);v.setUint16(28,n.length,true);v.setUint32(42,offset,true);});
  central.push(entry,n);offset+=local.length+n.length+data.length;
 }
 const centralLength=central.reduce((sum,item)=>sum+item.length,0),end=header(22,(v)=>{v.setUint32(0,0x06054b50,true);v.setUint16(8,Object.keys(files).length,true);v.setUint16(10,Object.keys(files).length,true);v.setUint32(12,centralLength,true);v.setUint32(16,offset,true);});
 const total=[...parts,...central,end].reduce((sum,item)=>sum+item.length,0),out=new Uint8Array(total);let cursor=0;
 for(const bytes of [...parts,...central,end]){out.set(bytes,cursor);cursor+=bytes.length;}return out;
}
function workbook():Uint8Array{
 const serial=(date:string)=>(Date.parse(`${date}T00:00:00Z`)-Date.UTC(1899,11,30))/86_400_000;
 const items=['だいこん','にんじん','はくさい','キャベツ','ほうれんそう','ねぎ','ブロッコリー','レタス','きゅうり','なす','トマト','ピーマン','ばれいしょ','さといも','たまねぎ'];
 const rows=[`<row r="2"><c r="C2"><v>${serial('2026-12-19')}</v></c><c r="E2"><v>${serial('2026-12-20')}</v></c></row>`,
  '<row r="3"><c r="C3" t="inlineStr"><is><t>価格</t></is></c><c r="D3" t="inlineStr"><is><t>平年比</t></is></c><c r="E3" t="inlineStr"><is><t>価格</t></is></c><c r="F3" t="inlineStr"><is><t>平年比</t></is></c></row>'];
 items.forEach((name,index)=>rows.push(`<row r="${index+4}"><c r="B${index+4}" t="inlineStr"><is><t>${name}</t></is></c><c r="C${index+4}"><v>${100+index}</v></c><c r="D${index+4}"><v>120</v></c><c r="E${index+4}"><v>${110+index}</v></c><c r="F${index+4}"><v>125</v></c></row>`));
 return zipStored({'xl/workbook.xml':'<workbook xmlns:r="urn:r"><sheets><sheet name="価格動向" sheetId="1" r:id="rId1"/></sheets></workbook>',
  'xl/_rels/workbook.xml.rels':'<Relationships><Relationship Id="rId1" Target="worksheets/sheet1.xml"/></Relationships>',
  'xl/worksheets/sheet1.xml':`<worksheet><sheetData>${rows.join('')}</sheetData></worksheet>`});
}
const now=new Date('2026-12-23T06:00:00Z');

test('MAFF workbook discovery accepts only the fixed official vegetable workbook path',()=>{
 assert.equal(discoverMaffVegetableWorkbookUrl('<a href="/j/seisan/ryutu/yasai/attach/xls/index-912.xlsx">東京都中央卸売市場における指定野菜の価格動向</a>'),
  'https://www.maff.go.jp/j/seisan/ryutu/yasai/attach/xls/index-912.xlsx');
 assert.equal(discoverMaffVegetableWorkbookUrl('<a href="https://evil.example/attach/xls/index-912.xlsx">指定野菜</a>'),null);
 assert.equal(discoverMaffVegetableWorkbookUrl('<a href="/j/seisan/ryutu/yasai/attach/xls/index-912.xlsx">別の資料</a>'),null);
});

test('bounded XLSX parser and MAFF normalization use only explicit 価格 columns with daily dates',async()=>{
 const sheets=await parseDailyXlsx(workbook());assert.equal(sheets[0]?.name,'価格動向');
 const parsed=parseMaffVegetableWorkbook(sheets,now);assert.ok(parsed);assert.equal(parsed.latestDate,'2026-12-20');
 assert.equal(parsed.items.length,15);assert.deepEqual(parsed.items[0]?.values,[{date:'2026-12-19',value:100},{date:'2026-12-20',value:110}]);
});

test('MAFF adapter is disabled without a flag, fetches only current official workbook, and labels wholesale data',async()=>{
 const bytes=workbook();let requests=0;
 assert.equal(await fetchMaffVegetableWholesale(false,now,async()=>{requests++;return new Response('');}),null);assert.equal(requests,0);
 const response=await fetchMaffVegetableWholesale(true,now,async(input)=>{
  requests++;const url=String(input);
  if(url==='https://www.maff.go.jp/j/seisan/ryutu/yasai/index.html')return new Response('<a href="/j/seisan/ryutu/yasai/attach/xls/index-912.xlsx">東京都中央卸売市場における指定野菜の価格動向</a>');
  assert.equal(url,'https://www.maff.go.jp/j/seisan/ryutu/yasai/attach/xls/index-912.xlsx');
  return new Response(new Blob([bytes.buffer as ArrayBuffer]),{headers:{'Last-Modified':'Tue, 22 Dec 2026 15:00:19 GMT'}});
 });
 assert.ok(response);assert.equal(requests,2);const payload=response.payload;if(!payload||!('selectedSeries'in payload))throw new Error('Cost fixture response has the wrong payload');
 assert.equal(payload.selectedSeries?.definition.geographyLabel,'東京都中央卸売市場（卸売）');
 assert.equal(payload.selectedSeries?.definition.unit,'円/kg');assert.equal(payload.selectedSeries?.history.length,2);
 assert.equal(payload.selectedSeries?.definition.meta.sourceId,'maff-tokyo-central-vegetable-wholesale');
 assert.ok(Buffer.byteLength(JSON.stringify(response))<28_000);
});
