import { bindings, defineConfig } from 'cf/config';
const fixtureDb='00000000-0000-4000-8000-000000000001';
export default defineConfig(({mode})=>{
  const live=mode==='live';
  const databaseId=process.env.PIXOVUE_D1_ID;
  if(live&&(!databaseId||!/^[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}$/i.test(databaseId)||databaseId===fixtureDb))throw new Error('A dedicated live database ID is required');
  const providers=new Set((process.env.PIXOVUE_PROVIDERS??'').split(','));
  const enabled=(id:string)=>live&&providers.has(id);
  return {worker:{
    name:live?'pixovue-ambient-api':'pixovue-ambient-fixture',
    entrypoint:'./src/index.ts',compatibilityDate:'2026-12-20',workersDev:live,previewUrls:false,
    observability:{enabled:true,logs:{enabled:true,invocationLogs:false},traces:{enabled:false}},
    env:{
      DB:bindings.d1({id:live?databaseId!:fixtureDb}),MODE:bindings.text(live?'live':'fixture'),
      PIXOVUE_DEVICE_TOKEN_HASHES:bindings.secret(),
      MIRUBA_DEVICE_TOKEN:enabled('miruba')?bindings.secret():undefined,
      SIFTO_NEWS_READ_TOKEN:enabled('news')?bindings.secret():undefined,
      SIFTO_COST_READ_TOKEN:enabled('cost')?bindings.secret():undefined,
      VISTINK_AMBIENT_READ_TOKEN:enabled('astronomy')||enabled('indoor')||enabled('weather')||enabled('traffic')?bindings.secret():undefined,
      VISTINK_LOCATION_ORIGIN:enabled('astronomy')||enabled('indoor')||enabled('weather')||enabled('traffic')?bindings.text(process.env.VISTINK_LOCATION_ORIGIN??'https://api.vistink.com'):undefined,
      TOMTOM_API_KEY:enabled('traffic')?bindings.secret():undefined,
      TRAFFIC_LICENSE_CONFIRMED:enabled('traffic')?bindings.text(process.env.TRAFFIC_LICENSE_CONFIRMED??'false'):undefined,
      TRAFFIC_ATTRIBUTION:enabled('traffic')?bindings.text(process.env.TRAFFIC_ATTRIBUTION??''):undefined,
      TRAFFIC_KEEP_LAST_DISPLAY:enabled('traffic')?bindings.text(process.env.TRAFFIC_KEEP_LAST_DISPLAY??'false'):undefined,
      TRAFFIC_DISPLAY_MAX_AGE_S:enabled('traffic')?bindings.text(process.env.TRAFFIC_DISPLAY_MAX_AGE_S??'1800'):undefined,
      TRAFFIC_INTERVAL_S:enabled('traffic')?bindings.text(process.env.TRAFFIC_INTERVAL_S??'3600'):undefined,
      TRAFFIC_MONTHLY_LIMIT:enabled('traffic')?bindings.text(process.env.TRAFFIC_MONTHLY_LIMIT??'750'):undefined,
      GEOLOGKIT_CLIENT_ID:enabled('journey')?bindings.text(process.env.GEOLOGKIT_CLIENT_ID??''):undefined,
      GEOLOGKIT_REFRESH_TOKEN:enabled('journey') && process.env.PIXOVUE_GEOLOGKIT_BOOTSTRAP!=='false'?bindings.secret():undefined,
      GEOLOGKIT_TOKEN_SEAL_KEY:enabled('journey')?bindings.secret():undefined,
      GEOLOGKIT_DEVICE_ID:enabled('journey')?bindings.text(process.env.GEOLOGKIT_DEVICE_ID??''):undefined,
      GEOLOGKIT_LOCATION_CONSENT:bindings.text(process.env.GEOLOGKIT_LOCATION_CONSENT??'false'),
      GEOLOGKIT_ENABLED:bindings.text(String(enabled('journey'))),
      GEOLOGKIT_MAP_ENABLED:bindings.text(String(enabled('journey') && process.env.PIXOVUE_JOURNEY_MAP_ENABLED!=='false')),
    }
  }};
});
