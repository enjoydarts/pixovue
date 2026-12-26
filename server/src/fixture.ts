import {makeEnvelope, isoSeconds, type Envelope} from './types.ts';
import { nictPublicSnapshot } from './nict-public-sources.ts';
import type { AirQualityPayload } from './providers/air-quality.ts';
import type { WeatherPayloadV2 } from './providers/weather.ts';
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
    case 'weather_v2': {
      const hour = 3600_000;
      const next = Math.floor(now.getTime() / hour) * hour + hour;
      const hourly = Array.from({length:12}, (_, i) => {
        const time = new Date(next + (9 + i) * hour).toISOString().slice(0, 16);
        const localHour = Number(time.slice(11, 13));
        return { time, temperature_c: 14 - Math.floor(i / 3), precipitation_pct: i === 6 ? 80 : i * 5,
          weather_code: i >= 5 && i <= 7 ? 61 : 0, is_day: localHour >= 6 && localHour < 18 };
      });
      const daily = Array.from({length:7}, (_, i) => ({ date: new Date(now.getTime() + (9 + i * 24) * hour).toISOString().slice(0, 10),
        min_c: 4 + i, max_c: 15 + i, weather_code: 2, precipitation_pct: 15 + i * 10 }));
      const payload: WeatherPayloadV2 = {
        version: 2, status: 'ok', location: { label: '開発用の合成データ', observed_at: at },
        current: { temperature_c: 14, humidity_pct: 58, weather_code: 0 }, hourly, daily, jma: null,
        metrics: { current: { wind_mps_x10: 24, gust_mps_x10: 49, wind_direction_deg: 270, feels_like_c: 11, pressure_hpa: 1013, precipitation_mm_x10: 0 },
          hourly: hourly.map(({ time }) => ({ time, humidity_pct: 58, wind_mps_x10: 24 })),
          daily: daily.map(({ date }) => ({ date, max_wind_mps_x10: 45 })) },
      };
      const modelAt = isoSeconds(new Date(Math.floor(now.getTime() / (hour / 4)) * (hour / 4)));
      return makeEnvelope('open-meteo', modelAt, now, 1800, payload);
    }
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
    case 'air_quality': {
      const hour = 3600_000;
      const start = Math.floor(now.getTime() / hour) * hour;
      const pollutants = { pm2_5: 7.1, pm10: 12.4, ozone: 48, nitrogen_dioxide: 8.1, sulphur_dioxide: 1.3, carbon_monoxide: 214 };
      const aqi = 42;
      const hourly = Array.from({ length: 72 }, (_, i) => ({
        ...pollutants, time: isoSeconds(new Date(start + i * hour)),
        aqi_us: aqi + Math.round(18 * Math.max(0, Math.sin(i / 9))),
        pm2_5: Math.round((pollutants.pm2_5 + 2.5 * Math.max(0, Math.sin(i / 11))) * 10) / 10,
        pm10: Math.round((pollutants.pm10 + 3.2 * Math.max(0, Math.sin(i / 11))) * 10) / 10,
      }));
      const payload: AirQualityPayload = {
        version: 1, status: 'ok', model: 'cams_global', resolution_km: 45, model_updated_at: null,
        attribution: 'Open-Meteo and CAMS global', source_url: 'https://open-meteo.com/en/docs/air-quality-api',
        location: { label: '合成データの地点', observed_at: at }, aqi_us: aqi, aqi_category: 'good',
        valid_at: isoSeconds(new Date(start)), issued_at: null, pollutants, hourly,
      };
      return { source: 'open-meteo-air-quality', observedAt: null, fetchedAt: at,
        expiresAt: isoSeconds(new Date(now.getTime() + hour)), status: 'ok', payload };
    }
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
