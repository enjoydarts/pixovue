import assert from 'node:assert/strict';
import test from 'node:test';
import {CPI_SERIES,fetchEstatCpi,normalizeDailyCpi,parseEstatCpi} from '../src/providers/daily-cpi.ts';
import {SourceError} from '../src/types.ts';

const now=new Date('2026-12-23T06:00:00Z');
function fixture(){
 const values:Record<string,string>[]=[];
 for(let index=0;index<22;index++){const date=new Date(Date.UTC(2025,index,1)),year=String(date.getUTCFullYear()),month=String(date.getUTCMonth()+1).padStart(2,'0');for(const series of CPI_SERIES)for(const tab of ['1','3'])values.push({'@tab':tab,'@cat01':series.cat,'@area':'00000','@time':`${year}00${month}${month}`,'$':String(tab==='1'?100+(index+1)/10:2+(index+1)/10)});}
 for(const series of CPI_SERIES)for(const tab of ['1','3'])values.push({'@tab':tab,'@cat01':series.cat,'@area':'00000','@time':'2026001111','$':tab==='1'?'111.2':'3.4'});
 values.push({'@tab':'1','@cat01':'0001','@area':'00000','@time':'2025100000','$':'100'});
 return{GET_STATS_DATA:{RESULT:{STATUS:0},STATISTICAL_DATA:{TABLE_INF:{OPEN_DATE:'2026-12-18',UPDATED_DATE:'2026-12-23'},DATA_INF:{VALUE:values}}}};
}

test('e-Stat CPI parser keeps monthly national 2025-base series and YoY',()=>{
 const result=parseEstatCpi(fixture(),now);assert.ok(result);assert.equal(result.seriesCatalog.length,6);assert.equal(result.seriesCatalog[0]?.history.length,23);
 const total=result.seriesCatalog[0]!;assert.equal(total.definition.periodEnd,'2026-11-30');assert.equal(total.definition.value,111.2);assert.equal(total.definition.yearOverYearPct,3.4);assert.equal(total.definition.meta.issuedAt,'2026-12-18T00:00:00Z');
 assert.equal(result.seriesCatalog.find(item=>item.definition.seriesId==='estat:cpi:2025:utilities-water')?.definition.itemLabel,'光熱・水道');
});

test('CPI normalizer enforces six series, 24 history and YoY bounds',()=>{
 const source=parseEstatCpi(fixture(),now);assert.ok(source);const normalized=normalizeDailyCpi(source,now);assert.ok(normalized);assert.equal(normalized.seriesCatalog[0]?.history.length,23);
 const bad=structuredClone(source);bad.seriesCatalog[0]!.history[0]!.yearOverYearPct=1001;assert.equal(normalizeDailyCpi(bad,now),null);
});

test('CPI rejects empty/conflicting values and marks old publications stale',()=>{
 const empty=fixture();for(const item of empty.GET_STATS_DATA.STATISTICAL_DATA.DATA_INF.VALUE)item['$']='';assert.equal(parseEstatCpi(empty,now),null);
 const conflict=fixture();conflict.GET_STATS_DATA.STATISTICAL_DATA.DATA_INF.VALUE.push({...conflict.GET_STATS_DATA.STATISTICAL_DATA.DATA_INF.VALUE[0]!, '$':'999'});assert.equal(parseEstatCpi(conflict,now),null);
 const stale=parseEstatCpi(fixture(),new Date('2027-03-01T00:00:00Z'));assert.ok(stale);assert.equal(stale.status,'stale');
});

test('CPI request is bounded, does not fetch without AppID, and honors 429',async()=>{
 let calls=0;assert.equal(await fetchEstatCpi(true,undefined,now,async()=>{calls++;return new Response('');}),null);assert.equal(calls,0);
 const fetched=await fetchEstatCpi(true,'sample-app',now,async input=>{calls++;const url=new URL(String(input));assert.equal(url.hostname,'api.e-stat.go.jp');assert.equal(url.searchParams.get('statsDataId'),'0004052037');assert.equal(url.searchParams.get('cdTab'),'1,3');return Response.json(fixture());});
 assert.ok(fetched);assert.equal(fetched.payload?.seriesCatalog.length,6);assert.equal(calls,1);
 await assert.rejects(fetchEstatCpi(true,'sample-app',now,async()=>new Response('',{status:429,headers:{'Retry-After':'90'}})),(error:unknown)=>error instanceof SourceError&&error.retryAfter===90);
});
