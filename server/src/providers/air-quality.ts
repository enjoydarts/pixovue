import { isoSeconds, requestJson, SourceError, type Envelope } from '../types.ts';
import { resolveCoarseLocality } from './locality.ts';
import { readAuthorizedLocation, type AuthorizedLocation, type LocationEnv } from './location.ts';

export type AirQualityPayload = {
  version:1;
  status:'ok'|'partial';
  model:'cams_global';
  resolution_km:45;
  model_updated_at:string|null;
  attribution:string;
  source_url:string;
  location:{label:string|null;observed_at:string};
  aqi_us:number|null;
  aqi_category:string|null;
  valid_at:string|null;
  issued_at:string|null;
  pollutants:{pm2_5:number|null;pm10:number|null;ozone:number|null;nitrogen_dioxide:number|null;sulphur_dioxide:number|null;carbon_monoxide:number|null};
  hourly:Array<{time:string;aqi_us:number|null;pm2_5:number|null;pm10:number|null;ozone:number|null;nitrogen_dioxide:number|null;sulphur_dioxide:number|null;carbon_monoxide:number|null}>;
};
export type AirQualityEnv=LocationEnv;
type RecordValue=Record<string,unknown>;
const HOUR=3_600_000;
const object=(value:unknown):RecordValue|null=>value&&typeof value==='object'&&!Array.isArray(value)?value as RecordValue:null;
const number=(value:unknown,min:number,max:number):number|null=>typeof value==='number'&&Number.isFinite(value)&&value>=min&&value<=max?Math.round(value*10)/10:null;
const time=(value:unknown):string|null=>{
  if(typeof value!=='string'||!/^\d{4}-\d{2}-\d{2}T\d{2}:\d{2}$/.test(value))return null;
  const parsed=Date.parse(`${value}:00Z`);
  return Number.isFinite(parsed)&&new Date(parsed).toISOString().slice(0,16)===value?new Date(parsed).toISOString().replace('.000Z','Z'):null;
};
function category(aqi:number|null):string|null {
  if(aqi===null)return null;
  if(aqi<=50)return 'good';if(aqi<=100)return 'moderate';if(aqi<=150)return 'unhealthy_sensitive';
  if(aqi<=200)return 'unhealthy';if(aqi<=300)return 'very_unhealthy';if(aqi<=500)return 'hazardous';
  return null;
}
export function airQualityAt(envelope:Envelope<AirQualityPayload>,now:Date):Envelope<AirQualityPayload>{
  const payload=envelope.payload;
  if(!payload||!Array.isArray(payload.hourly))return envelope;
  const epoch=now.getTime();
  const current=[...payload.hourly].reverse().find(row=>Date.parse(row.time)<=epoch&&epoch-Date.parse(row.time)<HOUR)??null;
  return {...envelope,payload:{...payload,status:current?'ok':'partial',aqi_us:current?.aqi_us??null,
    aqi_category:category(current?.aqi_us??null),valid_at:current?.time??null,
    pollutants:{pm2_5:current?.pm2_5??null,pm10:current?.pm10??null,ozone:current?.ozone??null,
      nitrogen_dioxide:current?.nitrogen_dioxide??null,sulphur_dioxide:current?.sulphur_dioxide??null,carbon_monoxide:current?.carbon_monoxide??null}}};
}
function units(value:unknown):boolean {
  const row=object(value);if(!row||row.time!=='iso8601')return false;
  return row.pm2_5==='μg/m³'&&row.pm10==='μg/m³'&&row.ozone==='μg/m³'&&row.nitrogen_dioxide==='μg/m³'&&
    row.sulphur_dioxide==='μg/m³'&&row.carbon_monoxide==='μg/m³'&&row.us_aqi==='USAQI';
}

export async function fetchAirQuality(env:AirQualityEnv,now:Date,fetcher:typeof fetch=fetch,
  location?:AuthorizedLocation):Promise<Envelope<AirQualityPayload>|null>{
  try{
    const fix=location??await readAuthorizedLocation(env,now,fetcher,24*HOUR);
    if(!fix)return null;
    const latitude=Math.round(fix.latitude*10)/10,longitude=Math.round(fix.longitude*10)/10;
    const url=new URL('https://air-quality-api.open-meteo.com/v1/air-quality');
    url.searchParams.set('latitude',latitude.toFixed(1));url.searchParams.set('longitude',longitude.toFixed(1));
    url.searchParams.set('domains','cams_global');
    url.searchParams.set('hourly','pm2_5,pm10,ozone,nitrogen_dioxide,sulphur_dioxide,carbon_monoxide,us_aqi');
    url.searchParams.set('forecast_days','3');url.searchParams.set('timezone','UTC');
    const root=object(await requestJson(url.href,{headers:{Accept:'application/json'}},fetcher,65_536,8_000));
    const hourly=object(root?.hourly);
    if(!root||!hourly||!units(root.hourly_units)||!Array.isArray(hourly.time)||hourly.time.length!==72)return null;
    const times=hourly.time as unknown[];
    const fields=['us_aqi','pm2_5','pm10','ozone','nitrogen_dioxide','sulphur_dioxide','carbon_monoxide'] as const;
    if(fields.some(field=>!Array.isArray(hourly[field])||hourly[field].length!==times.length))return null;
    const rows:AirQualityPayload['hourly']=[];
    let previous=-Infinity,currentIndex=-1;
    for(let index=0;index<times.length;index++){
      const at=time(times[index]);if(!at)return null;
      const epoch=Date.parse(at);if(epoch<=previous)return null;previous=epoch;
      if(epoch<=now.getTime())currentIndex=index;
      const aqi=number((hourly.us_aqi as unknown[])[index],0,500),pm25=number((hourly.pm2_5 as unknown[])[index],0,10_000),pm10=number((hourly.pm10 as unknown[])[index],0,10_000);
      rows.push({time:at,aqi_us:aqi,pm2_5:pm25,pm10,
        ozone:number((hourly.ozone as unknown[])[index],0,10_000),
        nitrogen_dioxide:number((hourly.nitrogen_dioxide as unknown[])[index],0,10_000),
        sulphur_dioxide:number((hourly.sulphur_dioxide as unknown[])[index],0,10_000),
        carbon_monoxide:number((hourly.carbon_monoxide as unknown[])[index],0,100_000)});
    }
    const current=currentIndex>=0?rows[currentIndex]!:null;
    if(!current||now.getTime()-Date.parse(current.time)>=HOUR)return null;
    const index=currentIndex;
    const pollutants={
      pm2_5:index>=0?number((hourly.pm2_5 as unknown[])[index],0,10_000):null,
      pm10:index>=0?number((hourly.pm10 as unknown[])[index],0,10_000):null,
      ozone:index>=0?number((hourly.ozone as unknown[])[index],0,10_000):null,
      nitrogen_dioxide:index>=0?number((hourly.nitrogen_dioxide as unknown[])[index],0,10_000):null,
      sulphur_dioxide:index>=0?number((hourly.sulphur_dioxide as unknown[])[index],0,10_000):null,
      carbon_monoxide:index>=0?number((hourly.carbon_monoxide as unknown[])[index],0,100_000):null,
    };
    const labelValue=await resolveCoarseLocality(latitude,longitude,fetcher);
    let label:string|null=null;if(labelValue){label='';let bytes=0;for(const char of labelValue){const size=new TextEncoder().encode(char).byteLength;if(bytes+size>96)break;label+=char;bytes+=size;}}
    const validCount=rows.filter(row=>row.aqi_us!==null||row.pm2_5!==null||row.pm10!==null).length;
    if(!validCount)return null;
    const payload:AirQualityPayload={version:1,status:validCount===72?'ok':'partial',model:'cams_global',resolution_km:45,
      attribution:'Open-Meteo and CAMS global',source_url:'https://open-meteo.com/en/docs/air-quality-api',
      model_updated_at:null,location:{label,observed_at:isoSeconds(new Date(Date.parse(fix.observedAt)))},
      aqi_us:current?.aqi_us??null,aqi_category:category(current?.aqi_us??null),valid_at:current?.time??null,issued_at:null,pollutants,hourly:rows};
    return {source:'open-meteo-air-quality',observedAt:null,fetchedAt:isoSeconds(now),expiresAt:isoSeconds(new Date(now.getTime()+3600_000)),
      status:payload.status==='ok'?'ok':'partial',payload};
  }catch(error){if(error instanceof SourceError&&[401,403,429].includes(error.status))throw error;return null;}
}
