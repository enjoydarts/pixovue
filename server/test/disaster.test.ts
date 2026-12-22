import { test } from 'node:test';
import assert from 'node:assert/strict';
import { resolveDisasterArea, spatialArea } from '../src/providers/disaster-area.ts';
import { fetchTyphoons, parseTyphoon } from '../src/providers/typhoons.ts';
import { parseEarthquake, parseTsunami, readSeismicSnapshot } from '../src/providers/seismic.ts';
const now = new Date('2026-12-21T04:00:00Z');
const report = (body:string, status='通常',ns='seismology1',kind='発表') => `<Report xmlns="http://xml.kishou.go.jp/jmaxml1/"><Control><Status>${status}</Status></Control><Head xmlns="http://xml.kishou.go.jp/jmaxml1/informationBasis1/"><EventID>20261221125900</EventID><ReportDateTime>2026-12-21T12:59:00+09:00</ReportDateTime><InfoType>${kind}</InfoType><Serial>1</Serial></Head><Body xmlns="http://xml.kishou.go.jp/jmaxml1/body/${ns}/">${body}</Body></Report>`;

test('synthetic fixed monitoring and conservative current-region boundaries',async()=>{
 const r=await resolveDisasterArea({PIXOVUE_JMA_LOCATION_MODE:'fixed',PIXOVUE_JMA_FIXED_OFFICE_CODE:'120000',PIXOVUE_JMA_FIXED_AREA_CODE:'1220200'},now,async()=>{throw Error('unexpected fetch')});
 assert.equal(r.area?.name,'銚子市');assert.deepEqual(r.eew.codes,['340']);assert.deepEqual(r.tsunami.codes,['310']);
 assert.equal((await resolveDisasterArea({PIXOVUE_JMA_LOCATION_MODE:'fixed',PIXOVUE_JMA_FIXED_OFFICE_CODE:'130000',PIXOVUE_JMA_FIXED_AREA_CODE:'1220200'},now)).reason,'invalid_fixed_area');
 assert.equal(spatialArea(35.765,139.895,5).code,'1220700');assert.equal(spatialArea(35.765,139.895,0).code,null);assert.equal(spatialArea(0,0,10).code,null);
});
test('current mode uses the latest authorized old fix as an explicitly labeled monitoring area',async()=>{
 const observedAt='2026-12-20T23:23:00Z';
 const fetcher:typeof fetch=async()=>Response.json({latitude:35.765,longitude:139.895,accuracyM:5,observedAt});
 const result=await resolveDisasterArea({PIXOVUE_JMA_LOCATION_MODE:'current',PIXOVUE_DISASTER_LOCATION_CONSENT:'true',PIXOVUE_LOCATION_SOURCE:'vistink',VISTINK_LOCATION_READ_TOKEN:'synthetic'},now,fetcher);
 assert.equal(result.area?.code,'1220700');assert.equal(result.area?.mode,'fixed');assert.equal(result.area?.locationBasis,'last_known');
 assert.match(result.area?.name??'',/最終測位 12\/21 08:23/);assert.equal(result.locationBasis,'last_known');
 assert.equal(result.eew.state,'unavailable');assert.deepEqual(result.eew.codes,[]);
 assert.equal(result.observed.state,'resolved');assert.equal(result.tsunami.state,'not_applicable');
 assert.equal(Date.parse(result.validUntil),now.getTime()+300000);
 const denied=await resolveDisasterArea({PIXOVUE_JMA_LOCATION_MODE:'current',PIXOVUE_LOCATION_SOURCE:'vistink',VISTINK_LOCATION_READ_TOKEN:'synthetic'},now,fetcher);
 assert.equal(denied.reason,'location_disabled');
});
test('current typhoon list distinguishes verified empty and malformed',async()=>{
 const fetcher:typeof fetch=async(input)=>{assert.equal(new URL(String(input)).hostname,'www.jma.go.jp');return Response.json([]);};
 const result=await fetchTyphoons(now,fetcher);assert.equal(result?.payload?.coverage,'complete');assert.equal(result?.payload?.activeCount,0);
 assert.equal(await fetchTyphoons(now,async()=>Response.json({})),null);
 const parsed=parseTyphoon(report('<MeteorologicalInfos><MeteorologicalInfo><DateTime type="実況">2026-12-21T12:00:00+09:00</DateTime><Item><Kind><Property><TyphoonNamePart><NameKana>合成</NameKana><Number>01</Number></TyphoonNamePart></Property></Kind></Item></MeteorologicalInfo></MeteorologicalInfos>','通常','meteorology1').replace('20261221125900','TC2601'));
 assert.equal(parsed?.storm.points.length,1);assert.equal(parsed?.storm.name,'合成');
});
test('seismic XML retains observed intensity and rejects training',()=>{
 const body='<Earthquake><OriginTime>2026-12-21T12:58:00+09:00</OriginTime><Hypocenter><Area><Name>合成震央</Name></Area></Hypocenter></Earthquake><Intensity><Observation><MaxInt>5-</MaxInt><Pref><Area><Code>341</Code><Name>合成地域</Name><MaxInt>4</MaxInt></Area></Pref></Observation></Intensity>';
 const quake=parseEarthquake(report(body),'VXSE53');assert.equal(quake?.maxIntensity,'5弱');assert.equal(quake?.observations[0]?.value,'4');assert.equal(parseEarthquake(report(body,'訓練'),'VXSE53'),null);
 const tsunami=parseTsunami(report('<Tsunami><Forecast><Item><Area><Code>310</Code><Name>合成沿岸</Name></Area><Category><Kind><Name>津波警報</Name><Code>52</Code></Kind></Category><MaxHeight><TsunamiHeight xmlns="http://xml.kishou.go.jp/jmaxml1/elementBasis1/" description="高い">NaN</TsunamiHeight></MaxHeight></Item></Forecast></Tsunami>'),'VTSE41');
 assert.equal(tsunami?.areas[0]?.wave,'高い');assert.equal(tsunami?.areas[0]?.kind,'津波警報');
});
test('recovery uses official datetime format and never assumes complete tsunami coverage',async()=>{
 let calls=0;const result=await readSeismicSnapshot({DMDATA_API_KEY:'synthetic'},now,async(input)=>{calls++;const url=new URL(String(input));assert.equal(url.hostname,'api.dmdata.jp');assert.match(url.searchParams.get('datetime')??'',/^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d~\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d$/);return Response.json({status:'ok',items:[]});});
 assert.equal(calls,2);assert.equal(result?.payload?.earthquakes.coverage,'complete');assert.equal(result?.payload?.tsunami.coverage,'partial');assert.equal(result?.status,'partial');
});
test('official-style typhoon probability circle and offshore tsunami observations preserve geometry and text',()=>{
 const typhoon=report('<MeteorologicalInfos><MeteorologicalInfo><DateTime type="予報">2026-12-21T18:00:00+09:00</DateTime><Item><Kind><Property><CenterPart><ProbabilityCircle type="予報円"><BasePoint type="中心位置（度）">+28.2+138.4/</BasePoint><Circle type="予報円"><Axes><Axis><Direction condition="全域"/><Radius unit="km">120</Radius></Axis></Axes></Circle></ProbabilityCircle></CenterPart></Property></Kind></Item></MeteorologicalInfo></MeteorologicalInfos>','通常','meteorology1').replace('20261221125900','TC2601');
 const p=parseTyphoon(typhoon)?.storm.points[0];assert.equal(p?.latitude,28.2);assert.equal(p?.longitude,138.4);assert.equal(p?.radiusKm,120);
 const observation=report('<Tsunami><Observation><Item><Area><Name/><Code/></Area><Station><Name>合成沖合観測点</Name><MaxHeight><DateTime>2026-12-21T12:58:00+09:00</DateTime><TsunamiHeight description="観測中">NaN</TsunamiHeight></MaxHeight></Station></Item></Observation></Tsunami>');
 const t=parseTsunami(observation,'VTSE52');assert.equal(t?.areas[0]?.code,'');assert.equal(t?.areas[0]?.observations[0]?.name,'合成沖合観測点');assert.equal(t?.areas[0]?.observations[0]?.wave,'観測中');
});
