import { isoSeconds,type Envelope } from '../types.ts';
import { normalizeDailyCost } from './daily-cost.ts';
import { normalizeDailyFuel } from './daily-fuel.ts';
import { normalizeDailyOutdoor } from './daily-outdoor.ts';
import { normalizeDailyTransit } from './daily-transit.ts';
import type { DailyLifePayload,DailyLifeScene,DailySourceMeta } from './daily-life-contract.ts';

const PREFECTURES=['北海道','青森県','岩手県','宮城県','秋田県','山形県','福島県','茨城県','栃木県','群馬県','埼玉県','千葉県','東京都','神奈川県','新潟県','富山県','石川県','福井県','山梨県','長野県','岐阜県','静岡県','愛知県','三重県','滋賀県','京都府','大阪府','兵庫県','奈良県','和歌山県','鳥取県','島根県','岡山県','広島県','山口県','徳島県','香川県','愛媛県','高知県','福岡県','佐賀県','長崎県','熊本県','大分県','宮崎県','鹿児島県','沖縄県'];
const PRODUCTS=[['regular','レギュラー','円/L'],['premium','ハイオク','円/L'],['diesel','軽油','円/L'],['kerosene','灯油','円/18L']] as const;
const utc=(date:Date)=>isoSeconds(date);
function meta(now:Date,sourceId:string,kind:DailySourceMeta['kind']):DailySourceMeta{
  return {sourceId,attribution:'Pixovue 合成データ（画面確認用）',status:'unknown',kind,fetchedAt:utc(now),revision:`synthetic-${now.toISOString().slice(0,10)}`,reasonCode:'synthetic_fixture'};
}

/** Stable fully synthetic scene data for renderer previews; never calls an upstream source. */
export function dailyLifeFixture(scene:DailyLifeScene,now:Date):Envelope<DailyLifePayload>|null{
  const fetchedAt=utc(now),metaId=`fixture-${scene}`;
  let payload:DailyLifePayload|null=null;
  if(scene==='fuel_prices'){
    const weekEnd=utc(new Date(now.getTime()-((now.getUTCDay()+6)%7+2)*86400_000)).slice(0,10);
    const common={...meta(now,metaId,'official_statistic'),periodStart:weekEnd,periodEnd:weekEnd,issuedAt:fetchedAt};
    const products=PRODUCTS.map(([product,label,unit],index)=>({product,label,unit,value:product==='kerosene'?2240+index*35:171+index*4}));
    const nationalProducts=PRODUCTS.map(([product,label,unit],index)=>({product,label,unit,value:product==='kerosene'?2180+index*30:166+index*3}));
    const history=Array.from({length:52},(_,index)=>({periodEnd:utc(new Date(Date.parse(`${weekEnd}T00:00:00Z`)-(51-index)*7*86400_000)).slice(0,10),value:169+4*Math.sin(index/5)}));
    history[history.length-1]!.value=products[0]!.value!;
    payload=normalizeDailyFuel({status:'unknown',meta:common,prefecture:{code:'13',label:'東京都',meta:common},national:{products:nationalProducts,meta:common},products,
      comparisonProduct:'regular',prefectureComparison:PREFECTURES.map((label,index)=>({code:String(index+1).padStart(2,'0'),label,value:160+index/2})),history},now);
  }else if(scene==='cost_of_living'){
    const common=meta(now,metaId,'official_statistic');
    const latest=utc(new Date(now.getTime()-7*86400_000)).slice(0,10);
    const definitions=[['rice','米','全国','4000','円/5kg','weekly'],['eggs','卵','全国','320','円/10個','weekly'],['cabbage','キャベツ','東京都中央卸売市場','185','円/kg','daily'],['onion','たまねぎ','東京都中央卸売市場','246','円/kg','daily'],['tomato','トマト','東京都中央卸売市場','540','円/kg','daily'],['pork','豚肉','全国','268','円/100g','monthly']] as const;
    const points=definitions.map(([id,itemLabel,geographyLabel,raw,unit,frequency])=>({seriesId:`synthetic-${id}`,itemLabel,geographyId:geographyLabel==='全国'?'JP':'japan:tokyo-central-wholesale',geographyLabel,
      value:Number(raw),unit,frequency,periodStart:latest,periodEnd:latest,surveyMethod:'合成値（画面確認用）',meta:common}));
    const history=Array.from({length:52},(_,index)=>({periodEnd:utc(new Date(Date.parse(`${latest}T00:00:00Z`)-(51-index)*7*86400_000)).slice(0,10),value:3900+Math.round(180*Math.sin(index/4))}));
    history[history.length-1]!.value=Number(points[0]!.value);
    const monthEnd=(offset:number)=>{const d=new Date(now.getUTCFullYear(),now.getUTCMonth()-offset+1,0);return utc(d).slice(0,10);};
    const cpiEnd=monthEnd(0),cpi={...points[0]!,seriesId:'synthetic-cpi-food',itemLabel:'食料CPI',value:108,unit:'2025年=100',frequency:'monthly' as const,periodStart:cpiEnd.slice(0,7)+'-01',periodEnd:cpiEnd,baseYear:2025,yearOverYearPct:3.1,surveyMethod:'合成値（画面確認用）'};
    const cpiHistory=Array.from({length:24},(_,index)=>({periodEnd:monthEnd(23-index),value:101+index*0.3+Math.sin(index/3),yearOverYearPct:1.2+index*0.08}));
    cpiHistory[cpiHistory.length-1]!.value=Number(cpi.value);
    payload=normalizeDailyCost({status:'unknown',meta:common,cards:points,selectedSeries:{seriesId:points[0]!.seriesId,history},cpi:{series:[cpi],selectedSeriesId:cpi.seriesId,history:cpiHistory}},now);
  }else if(scene==='outdoor_conditions'){
    const weatherMeta=meta(now,metaId,'forecast'),wbgtMeta={...meta(now,'fixture-wbgt','observation'),status:'out_of_season' as const,reasonCode:'season_closed'},alertMeta={...meta(now,'fixture-alert','operator_status'),status:'unavailable' as const,reasonCode:'source_unconfirmed'};
    const currentTime=utc(new Date(Math.floor(now.getTime()/3600000)*3600000));
    const current={time:currentTime,temperatureC:14,apparentTemperatureC:11,humidityPct:58,windKmh:9,windGustKmh:16,precipitationPct:10,uvIndex:0};
    const hourly=Array.from({length:24},(_,index)=>({time:utc(new Date(Date.parse(currentTime)+index*3600000)),temperatureC:14+Math.sin(index/4)*4,apparentTemperatureC:11+Math.sin(index/4)*4,humidityPct:58,windKmh:9,windGustKmh:16,precipitationPct:10,uvIndex:index>7&&index<17?Math.max(0,Math.round(3*Math.sin((index-7)/10))):0}));
    const todayJst=new Date(now.getTime()+9*3600_000).toISOString().slice(0,10);
    const dailyUvMax=Array.from({length:5},(_,index)=>({date:new Date(Date.parse(`${todayJst}T00:00:00Z`)+index*86400_000).toISOString().slice(0,10),uvIndexMax:index===0?4.8:Math.max(0,5-index)}));
    payload=normalizeDailyOutdoor({status:'unknown',meta:weatherMeta,weather:{status:'unknown',current,hourly,dailyUvMax,meta:weatherMeta},wbgt:{meta:wbgtMeta,observed:{value:null,location:null,distanceKm:null,meta:wbgtMeta},forecast:[]},alert:{status:'unavailable',level:null,area:null,issuedAt:null,validUntil:null,sourceUrl:null,meta:alertMeta}},now);
  }else if(scene==='transit'){
    const common=meta(now,metaId,'operator_status');
    const coverage=PREFECTURES.map((prefectureLabel,index)=>({prefectureCode:String(index+1).padStart(2,'0'),prefectureLabel,routeCount:12+index%9,liveSupported:0,liveFresh:0,status:'out_of_coverage',sourceId:'fixture-static',revision:'synthetic-n02'}));
    const event={canonicalRouteId:'fixture:rail:tokyo-yamanote',routeName:'山手線（合成）',operatorName:'合成鉄道',sourceId:metaId,sourceEventId:'fixture-event-01',summary:'合成データ：運転見合わせ表示の例',providerState:'suspended',kind:'suspended',section:'全線（合成）',direction:null,issuedAt:fetchedAt,updatedAt:fetchedAt,validUntil:null,lastFetchedAt:fetchedAt,revision:'synthetic-event-01',status:'disruption_reported',attribution:'Pixovue 合成データ（画面確認用）',originalSourceUrl:null};
    const route={canonicalRouteId:event.canonicalRouteId,routeName:event.routeName,operatorName:event.operatorName,categoryCode:'fixture',status:'disruption_reported',event,meta:common};
    payload=normalizeDailyTransit({status:'unknown',meta:common,staticRegistry:{registryId:'fixture-n02',version:1,generatedAt:fetchedAt,baseDate:'2025-12-31',boundaryBaseDate:'2025-01-01',crs:'synthetic JGD2011',routeCount:607,crossPrefectureRouteCount:146,license:'CC BY 4.0',attribution:'合成データ（実際の路線情報ではありません）',sourceUrls:['https://example.org/synthetic']},
      nationwide:{events:[event],coverage,meta:common},region:{code:'13',label:'東京都',routes:[route],totalRoutes:1,page:0,pageCount:1,meta:common},favoriteRoutes:[route],favoriteEvents:[event],favoritesMeta:common},now);
  }
  return payload?{source:metaId,observedAt:null,fetchedAt,expiresAt:utc(new Date(now.getTime()+3600_000)),status:'partial',payload}:null;
}

/** Applies device selections to synthetic fixture payloads without changing their source status. */
export function selectDailyLifeFixture(data:Envelope<DailyLifePayload>,scene:DailyLifeScene,params:URLSearchParams):Envelope<DailyLifePayload>|null{
  const payload=data.payload;if(!payload)return data;
  if(scene==='fuel_prices'&&'comparisonProduct'in payload){
    const product=params.get('product');if(product!==null&&['regular','premium','diesel','kerosene'].includes(product))payload.comparisonProduct=product as typeof payload.comparisonProduct;
    const code=params.get('prefecture');if(code!==null&&/^\d{2}$/.test(code)){const index=Number(code)-1,label=PREFECTURES[index];if(index>=0&&label){payload.prefecture.code=code;payload.prefecture.label=label;}}
  }else if(scene==='cost_of_living'&&'selectedSeries'in payload){
    const seriesId=params.get('seriesId');if(seriesId?.startsWith('synthetic-cpi-')){const definition=payload.cpi.series.find(item=>item.seriesId===seriesId);if(!definition)return null;payload.cpi.selectedSeriesId=seriesId;payload.cpi.history=Array.from({length:24},(_,index)=>({periodEnd:new Date(Date.UTC(Number(definition.periodEnd.slice(0,4)),Number(definition.periodEnd.slice(5,7))-23+index,0)).toISOString().slice(0,10),value:100+index*0.2,yearOverYearPct:1+index*0.1}));payload.cpi.history[payload.cpi.history.length-1]!.value=definition.value;payload.cpi.history[payload.cpi.history.length-1]!.yearOverYearPct=definition.yearOverYearPct??null;
    }else if(seriesId){const definition=payload.cards.find(item=>item.seriesId===seriesId);if(!definition)return null;
      if(definition.frequency==='weekly'){
        const base=definition.value??0,latest=definition.periodEnd;
        const history=Array.from({length:52},(_,index)=>({periodEnd:utc(new Date(Date.parse(`${latest}T00:00:00Z`)-(51-index)*7*86400_000)).slice(0,10),value:base*(0.95+0.05*Math.sin(index/5))}));
        history[history.length-1]!.value=base;payload.selectedSeries={definition,history};
      }else payload.selectedSeries={definition,history:[{periodEnd:definition.periodEnd,value:definition.value}]};
    }
  }else if(scene==='transit'&&'region'in payload){
    const region=params.get('region');if(region&&/^(0[1-9]|[1-3][0-9]|4[0-7])$/.test(region)){
      const entry=payload.nationwide.coverage.find(item=>item.prefectureCode===region);payload.region.code=region;payload.region.label=entry?.prefectureLabel??null;
    }
    else if(params.get('auto')==='0'){payload.region.code=null;payload.region.label='全国（地域未指定）';payload.region.routes=[];payload.region.totalRoutes=null;payload.region.page=0;payload.region.pageCount=0;}
  }
  return data;
}
