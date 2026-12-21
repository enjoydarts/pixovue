import {makeEnvelope, isoSeconds, type Envelope} from './types.ts';
export function fixture(scene:string,now:Date):Envelope<unknown>|null {
  const at=isoSeconds(now),date=new Date(now.getTime()+9*3600000).toISOString().slice(0,10);
  switch(scene){
    case 'indoor':return makeEnvelope('vistink',at,now,300,{temperatureC:22.4,humidityPct:53,history:[{at,temperatureC:22.4}]});
    case 'news':return makeEnvelope('sifto',at,now,900,{items:[{id:'fixture-1',title:'合成データのニュース',summary:'開発用サンプルです。',publisher:'Pixovue fixture',publishedAt:at}]});
    case 'cost':return makeEnvelope('sifto',at,now,300,{date,month:date.slice(0,7),todayUsd:0.042,monthUsd:1.27,todayCalls:18,monthCalls:643});
    case 'journey':return makeEnvelope('geologkit',at,now,900,{date,distanceKm:12.4,locality:'松戸市',points:[{x:100,y:700},{x:240,y:550},null,{x:700,y:330},{x:900,y:200}]});
    case 'astronomy':return makeEnvelope('astronomy',at,now,3600,{date,sunrise:`${date}T00:00:00Z`,sunset:`${date}T08:00:00Z`,moonAge:10.2});
    case 'weather':return makeEnvelope('open-meteo',at,now,1800,{
      version:1,status:'ok',location:{label:'開発用の合成データ',observed_at:at},
      current:{temperature_c:18,weather_code:2,humidity_pct:56},
      hourly:Array.from({length:8},(_,i)=>({time:new Date(now.getTime()+9*3600000+i*3600000).toISOString().slice(0,13)+':00',temperature_c:18,precipitation_pct:10,weather_code:2})),
      daily:Array.from({length:5},(_,i)=>({date:new Date(now.getTime()+9*3600000+i*86400000).toISOString().slice(0,10),min_c:10,max_c:19,weather_code:2,precipitation_pct:10})),
      jma:null,
    });
    default:return null;
  }
}
