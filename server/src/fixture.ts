import {makeEnvelope, isoSeconds, type Envelope} from './types.ts';
import { nictPublicSnapshot } from './nict-public-sources.ts';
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
    case 'earth':return makeEnvelope('nasa-eonet',at,now,1800,{
      version:1,status:'ok',attribution:'NASA EONET',source_url:'https://eonet.gsfc.nasa.gov/docs/v3',total:7,truncated:false,
      category_counts:[{category:'wildfires',count:2},{category:'severeStorms',count:2},{category:'volcanoes',count:2},{category:'floods',count:1}],
      events:[
        {id:'fixture-earth-01',title:'合成データ：山火事の観測例',category:'wildfires',observed_at:at,url:null,latitude:36.2,longitude:139.8},
        {id:'fixture-earth-02',title:'合成データ：熱帯低気圧の観測例',category:'severeStorms',observed_at:at,url:null,latitude:18.4,longitude:132.1},
        {id:'fixture-earth-03',title:'合成データ：火山活動の観測例',category:'volcanoes',observed_at:at,url:null,latitude:-2.1,longitude:121.4},
        {id:'fixture-earth-04',title:'合成データ：森林火災の観測例',category:'wildfires',observed_at:at,url:null,latitude:39.7,longitude:-104.9},
        {id:'fixture-earth-05',title:'合成データ：火山活動の観測例',category:'volcanoes',observed_at:at,url:null,latitude:37.8,longitude:15.0},
        {id:'fixture-earth-06',title:'合成データ：強風域の観測例',category:'severeStorms',observed_at:at,url:null,latitude:-24.6,longitude:151.3},
        {id:'fixture-earth-07',title:'合成データ：洪水の観測例',category:'floods',observed_at:at,url:null,latitude:-18.7,longitude:35.5},
      ],satellite:{status:'disabled',observed_at:null,fetched_at:null,expires_at:null,asset_id:null,layer_id:null,attribution:null},
    });
    case 'air_quality':return {source:'open-meteo-air-quality',observedAt:null,fetchedAt:at,expiresAt:isoSeconds(new Date(now.getTime()+3600_000)),status:'ok',payload:{
      version:1,status:'ok',model:'cams_global',resolution_km:45,model_updated_at:null,attribution:'Open-Meteo and CAMS global',source_url:'https://open-meteo.com/en/docs/air-quality-api',
      location:{label:'合成データの地点',observed_at:at},aqi_us:42,aqi_category:'good',valid_at:at,issued_at:null,
      pollutants:{pm2_5:7.1,pm10:12.4,ozone:48,nitrogen_dioxide:8.1,sulphur_dioxide:1.3,carbon_monoxide:214},
      hourly:Array.from({length:72},(_,i)=>({time:new Date(now.getTime()+i*3600000).toISOString().replace('.000Z','Z'),aqi_us:38+Math.round(18*Math.max(0,Math.sin(i/9))),pm2_5:6.4+Math.round(25*Math.max(0,Math.sin(i/11)))/10,pm10:10.2+Math.round(32*Math.max(0,Math.sin(i/11)))/10})),
    }};
    case 'space_weather':return makeEnvelope('noaa-swpc',at,now,900,{
      version:1,status:'ok',attribution:'NOAA Space Weather Prediction Center',source_url:'https://www.swpc.noaa.gov/',
      nict:nictPublicSnapshot(true,Math.floor(now.getTime()/1000)),
      proton:{observedAt:Math.floor(now.getTime()/1000),pfu:3.4,history:Array.from({length:48},(_,i)=>({
        at:Math.floor(now.getTime()/1000)-(47-i)*1800,pfu:Math.round((2.2+1.5*Math.abs(Math.sin(i/5)))*10)/10,
      }))},
      kp:{status:'fresh',value:2.3,kind:'observed',observed_at:at,history:Array.from({length:24},(_,i)=>({time:new Date(now.getTime()-(23-i)*3600000).toISOString().replace('.000Z','Z'),value:Math.round((1.2+1.4*Math.abs(Math.sin(i/4)))*10)/10,kind:'observed'})),forecast:Array.from({length:24},(_,i)=>({time:new Date(now.getTime()+(i+1)*3600000).toISOString().replace('.000Z','Z'),value:Math.round((1.8+1.2*Math.abs(Math.sin(i/5)))*10)/10,kind:'forecast'}))},
      xray:{status:'fresh',flux_w_m2:2.1e-6,class:'C2.1',observed_at:at,history:Array.from({length:24},(_,i)=>({time:new Date(now.getTime()-(23-i)*3600000).toISOString().replace('.000Z','Z'),flux_w_m2:(1.2+Math.abs(Math.sin(i/3))*2.2)*1e-6,class:`C${(1.2+Math.abs(Math.sin(i/3))*2.2).toFixed(1)}`}))},
      solar_wind:{status:'fresh',speed_km_s:402,observed_at:at},
      magnetic_field:{status:'fresh',bt_nt:5.2,bz_nt:-1.1,observed_at:at},
      aurora:{status:'fresh',model_at:at,forecast_at:at,grid:{south:-90,north:90,west:-180,east:180,rows:18,columns:36,row_order:'north_to_south',values:Array.from({length:648},(_,i)=>{const row=Math.floor(i/36),col=i%36;return (row<=2||row>=15)?Math.max(0,Math.round(20+35*Math.sin((col+row)/4))):null})}},
    });
    default:return null;
  }
}
