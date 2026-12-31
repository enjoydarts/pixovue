import { bindings, defineConfig, triggers } from 'cf/config';
import { sharedCron } from './src/internet-health/contract.ts';
import { nictWdcScheduleAllowed } from './src/nict-public-sources.ts';
const fixtureDb='00000000-0000-4000-8000-000000000001';
export default defineConfig(({mode})=>{
  const live=mode==='live';
  const databaseId=process.env.PIXOVUE_D1_ID;
  if(live&&(!databaseId||!/^[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}$/i.test(databaseId)||databaseId===fixtureDb))throw new Error('A dedicated live database ID is required');
  const providers=new Set((process.env.PIXOVUE_PROVIDERS??'').split(','));
  const enabled=(id:string)=>live&&providers.has(id);
  const airQualityEnabled=enabled('air-quality')&&process.env.AIR_QUALITY_NONCOMMERCIAL_CONFIRMED==='true';
  const satelliteEnabled=enabled('satellite')&&process.env.SATELLITE_USAGE_CONFIRMED==='true';
  const assetBucket=process.env.PIXOVUE_ASSETS_R2_BUCKET;
  const earthBucket=assetBucket??process.env.PIXOVUE_EARTH_R2_BUCKET;
  const logoBucket=assetBucket??process.env.INFRA_R2_BUCKET;
  const galleryEnabled=enabled('gallery')&&Boolean(assetBucket);
  const gallerySoftwareJpeg=galleryEnabled&&process.env.PIXOVUE_GALLERY_SOFTWARE_JPEG==='true';
  const galleryAiBudget=process.env.GALLERY_AI_MONTHLY_CENTS??'0';
  const galleryAi=galleryEnabled&&/^\d{1,4}$/.test(galleryAiBudget)&&Number(galleryAiBudget)>0;
  const dailyMaffEnabled=enabled('maff-vegetable')&&process.env.MAFF_PDL_CONFIRMED==='true';
  const dailyFuelEnabled=enabled('fuel-price-csv')&&process.env.FUEL_PRICE_CSV_CC_BY_CONFIRMED==='true';
  const dailyCpiEnabled=enabled('estat-cpi')&&process.env.ESTAT_CPI_CONFIRMED==='true'&&Boolean(process.env.ESTAT_CPI_APP_ID);
  const dailyOutdoorEnabled=enabled('daily-outdoor')&&process.env.OPEN_METEO_NONCOMMERCIAL_CONFIRMED==='true';
  const dailyTransitAutoEnabled=enabled('daily-transit-auto');
  const spaceWeatherAlertsEnabled=enabled('space-weather-alerts');
  const crashIngestEnabled=enabled('diagnostics')&&process.env.PIXOVUE_CRASH_INGEST_ENABLED==='true';
  const myInfraEnabled=enabled('my-infra');
  const myInfraWorker=process.env.PIXOVUE_MY_INFRA_MONITOR_WORKER;
  const nictWdcPersonalPilot=process.env.PIXOVUE_NICT_WDC_PERSONAL_PILOT==='true';
  const nictWdcArchiveEnabled=nictWdcScheduleAllowed(enabled('space-weather')&&enabled('nict-wdc-archive'),nictWdcPersonalPilot);
  const nictMailEnabled=enabled('space-weather')&&enabled('nict-mail');
  const nictMailEnrollmentEnabled=nictMailEnabled&&process.env.PIXOVUE_NICT_MAIL_ENROLLMENT_ENABLED==='true';
  const nictMailRecipient=process.env.PIXOVUE_NICT_MAIL_RECIPIENT?.trim().toLowerCase();
  if(nictMailEnabled&&(!nictMailRecipient||!/^[a-z0-9][a-z0-9.+_-]*@[a-z0-9.-]+$/.test(nictMailRecipient)))
    throw new Error('NICT mail requires a dedicated recipient address');
  const atlasSourceMode=enabled('atlas')?(process.env.ATLAS_SOURCE_MODE??'rest'):'rest';
  if(!['rest','stream'].includes(atlasSourceMode))throw new Error('Invalid Atlas source mode');
  const scheduledAmbient=enabled('earth')||enabled('space-weather')||satelliteEnabled;
  const schedule=sharedCron(enabled('infra'),enabled('atlas'),enabled('dmdata'),scheduledAmbient,airQualityEnabled||galleryEnabled||enabled('journey')||enabled('cost')||myInfraEnabled,spaceWeatherAlertsEnabled,crashIngestEnabled);
  const locationSource=process.env.PIXOVUE_LOCATION_SOURCE??'geologkit';
  if(!['vistink','geologkit'].includes(locationSource))throw new Error('Invalid location source');
  const needsLocation=enabled('weather')||dailyOutdoorEnabled||dailyTransitAutoEnabled||dailyFuelEnabled||airQualityEnabled||enabled('astronomy')||enabled('traffic')||((enabled('jma-alerts')||enabled('dmdata'))&&process.env.PIXOVUE_JMA_LOCATION_MODE!=='fixed');
  const geologkitNeeded=enabled('journey')||(needsLocation&&locationSource==='geologkit');
  const vistinkNeeded=enabled('indoor')||(needsLocation&&locationSource==='vistink');
  return {worker:{
    name:live?'pixovue-ambient-api':'pixovue-ambient-fixture',
    entrypoint:'./src/index.ts',compatibilityDate:'2026-12-20',workersDev:live,previewUrls:false,
    compatibilityFlags:gallerySoftwareJpeg?['nodejs_compat']:undefined,
    domains:live&&process.env.PIXOVUE_API_DOMAIN?[process.env.PIXOVUE_API_DOMAIN]:undefined,
    triggers:schedule?[triggers.scheduled({schedule})]:[],
    observability:{enabled:true,logs:{enabled:true,invocationLogs:false},traces:{enabled:false}},
    env:{
      DB:bindings.d1({id:live?databaseId!:fixtureDb}),MODE:bindings.text(live?'live':'fixture'),
      PIXOVUE_DEVICE_TOKEN_HASHES:bindings.secret(),
      PIXOVUE_LINUX_OWNER_TOKEN_HASH:live&&process.env.PIXOVUE_LINUX_OWNER_ENABLED==='true'?bindings.secret():undefined,
      MIRUBA_DEVICE_TOKEN:enabled('miruba')?bindings.secret():undefined,
      SIFTO_NEWS_READ_TOKEN:enabled('news')?bindings.secret():undefined,
      SIFTO_COST_READ_TOKEN:enabled('cost')?bindings.secret():undefined,
      SIFTO_COST_API_ORIGIN:enabled('cost')&&process.env.SIFTO_COST_API_ORIGIN?bindings.text(process.env.SIFTO_COST_API_ORIGIN):undefined,
      PIXOVUE_MY_INFRA_ENABLED:myInfraEnabled?bindings.text('true'):undefined,
      PIXOVUE_MY_INFRA_SOURCES:myInfraEnabled?bindings.text(process.env.PIXOVUE_MY_INFRA_SOURCES??''):undefined,
      PIXOVUE_MY_INFRA_CONSENT_GENERATION:myInfraEnabled&&process.env.PIXOVUE_MY_INFRA_CONSENT_GENERATION?
        bindings.text(process.env.PIXOVUE_MY_INFRA_CONSENT_GENERATION):undefined,
      MY_INFRA_MONITOR:myInfraEnabled&&myInfraWorker?bindings.worker({worker:myInfraWorker}):undefined,
      VISTINK_AMBIENT_READ_TOKEN:vistinkNeeded?bindings.secret():undefined,
      VISTINK_LOCATION_ORIGIN:vistinkNeeded?bindings.text(process.env.VISTINK_LOCATION_ORIGIN??'https://api.vistink.com'):undefined,
      PIXOVUE_JMA_ALERTS_ENABLED:bindings.text(String(enabled('jma-alerts'))),
      PIXOVUE_TYPHOONS_ENABLED:bindings.text(String(enabled('typhoons'))),
      PIXOVUE_JMA_LOCATION_MODE:bindings.text(process.env.PIXOVUE_JMA_LOCATION_MODE??'current'),
      PIXOVUE_LOCATION_SOURCE:bindings.text(locationSource),
      PIXOVUE_EARTH_ENABLED:bindings.text(String(enabled('earth'))),
      PIXOVUE_AIR_QUALITY_ENABLED:bindings.text(String(airQualityEnabled)),
      AIR_QUALITY_NONCOMMERCIAL_CONFIRMED:bindings.text(String(airQualityEnabled)),
      PIXOVUE_SPACE_WEATHER_ENABLED:bindings.text(String(enabled('space-weather'))),
      PIXOVUE_SPACE_WEATHER_ALERTS_ENABLED:bindings.text(String(spaceWeatherAlertsEnabled)),
      PIXOVUE_NICT_WDC_ARCHIVE_ENABLED:nictWdcArchiveEnabled?bindings.text('true'):undefined,
      PIXOVUE_NICT_WDC_PERSONAL_PILOT:nictWdcArchiveEnabled&&nictWdcPersonalPilot?bindings.text('true'):undefined,
      PIXOVUE_NICT_MAIL_ENABLED:nictMailEnabled?bindings.text('true'):undefined,
      PIXOVUE_NICT_MAIL_RECIPIENT:nictMailEnabled?bindings.text(nictMailRecipient!):undefined,
      PIXOVUE_NICT_MAIL_ENROLLMENT_ENABLED:nictMailEnabled?bindings.text(String(nictMailEnrollmentEnabled)):undefined,
      PIXOVUE_NICT_MAIL_ENROLLMENT_FORWARD:nictMailEnrollmentEnabled?bindings.secret():undefined,
      PIXOVUE_SATELLITE_ENABLED:bindings.text(String(satelliteEnabled)),
      PIXOVUE_DAILY_MAFF_ENABLED:bindings.text(String(dailyMaffEnabled)),
      PIXOVUE_DAILY_FUEL_ENABLED:bindings.text(String(dailyFuelEnabled)),
      PIXOVUE_DAILY_CPI_ENABLED:bindings.text(String(dailyCpiEnabled)),
      ESTAT_CPI_CONFIRMED:bindings.text(String(dailyCpiEnabled)),
      ESTAT_CPI_APP_ID:dailyCpiEnabled?bindings.secret():undefined,
      PIXOVUE_DAILY_OUTDOOR_ENABLED:bindings.text(String(dailyOutdoorEnabled)),
      PIXOVUE_DAILY_TRANSIT_AUTO_ENABLED:bindings.text(String(dailyTransitAutoEnabled)),
      OPEN_METEO_NONCOMMERCIAL_CONFIRMED:bindings.text(String(dailyOutdoorEnabled)),
      SATELLITE_USAGE_CONFIRMED:bindings.text(String(satelliteEnabled)),
      EARTH_IMAGES:satelliteEnabled&&earthBucket?bindings.r2({name:earthBucket}):undefined,
      PIXOVUE_GALLERY_ENABLED:galleryEnabled?bindings.text('true'):undefined,
      PIXOVUE_GALLERY_MASTERPIECES_ENABLED:galleryEnabled&&process.env.PIXOVUE_GALLERY_MASTERPIECES_ENABLED==='true'?bindings.text('true'):undefined,
      PIXOVUE_GALLERY_WIKIMEDIA_ENABLED:galleryEnabled&&process.env.PIXOVUE_GALLERY_WIKIMEDIA_ENABLED==='true'?bindings.text('true'):undefined,
      PIXOVUE_GALLERY_SOFTWARE_JPEG:gallerySoftwareJpeg?bindings.text('true'):undefined,
      PIXOVUE_GALLERY_NDL_ENABLED:galleryEnabled&&process.env.PIXOVUE_GALLERY_NDL_ENABLED==='true'?bindings.text('true'):undefined,
      GALLERY_IMAGES:galleryEnabled?bindings.r2({name:assetBucket!}):undefined,
      GALLERY_EUROPEANA_API_KEY:galleryEnabled&&process.env.PIXOVUE_GALLERY_EUROPEANA==='true'?bindings.secret():undefined,
      GALLERY_SMITHSONIAN_API_KEY:galleryEnabled&&process.env.PIXOVUE_GALLERY_SMITHSONIAN==='true'?bindings.secret():undefined,
      GALLERY_AI:galleryAi?bindings.ai():undefined,
      GALLERY_AI_MONTHLY_CENTS:galleryAi?bindings.text(galleryAiBudget):undefined,
      PIXOVUE_GALLERY_EXHIBITIONS:galleryEnabled&&process.env.PIXOVUE_GALLERY_EXHIBITIONS?
        bindings.text(process.env.PIXOVUE_GALLERY_EXHIBITIONS):undefined,
      PIXOVUE_DISASTER_LOCATION_CONSENT:bindings.text(process.env.PIXOVUE_DISASTER_LOCATION_CONSENT??'false'),
      PIXOVUE_JMA_FIXED_OFFICE_CODE:bindings.text(process.env.PIXOVUE_JMA_FIXED_OFFICE_CODE??''),
      PIXOVUE_JMA_FIXED_AREA_CODE:bindings.text(process.env.PIXOVUE_JMA_FIXED_AREA_CODE??''),
      DMDATA_ENABLED:bindings.text(String(enabled('dmdata'))),
      DMDATA_CONTRACT_CONFIRMED:bindings.text(process.env.DMDATA_CONTRACT_CONFIRMED??'false'),
      DMDATA_API_KEY:enabled('dmdata')?bindings.secret():undefined,
      INFRA_ENABLED:bindings.text(String(enabled('infra'))),
      ATLAS_ENABLED:bindings.text(String(enabled('atlas'))),
      ATLAS_USAGE_CONFIRMED:bindings.text(String(enabled('atlas')&&process.env.ATLAS_USAGE_CONFIRMED==='true')),
      ATLAS_PERSONAL_NONCOMMERCIAL:bindings.text(String(enabled('atlas')&&process.env.ATLAS_PERSONAL_NONCOMMERCIAL==='true')),
      ATLAS_SOURCE_MODE:bindings.text(atlasSourceMode),
      ATLAS_STREAM_INGEST_TOKEN_HASH:enabled('atlas')&&process.env.ATLAS_STREAM_INGEST_TOKEN_HASH?bindings.secret():undefined,
      PIXOVUE_CRASH_INGEST_ENABLED:bindings.text(String(crashIngestEnabled)),
      PIXOVUE_CRASH_DEVICE_IDS:crashIngestEnabled?bindings.secret():undefined,
      INFRA_POLL_BATCH:enabled('infra')?bindings.text(process.env.INFRA_POLL_BATCH??'8'):undefined,
      INFRA_JQUANTS_CORRECTIONS_ENABLED:bindings.text(String(enabled('infra')&&process.env.INFRA_RECOVERY_ENABLED==='true'&&process.env.INFRA_JQUANTS_CORRECTIONS_ENABLED==='true')),
      INFRA_RECOVERY_ENABLED:bindings.text(String(enabled('infra')&&process.env.INFRA_RECOVERY_ENABLED==='true')),
      INFRA_GEMINI_RENDERED_ENABLED:bindings.text(String(enabled('infra')&&process.env.INFRA_GEMINI_RENDERED_ENABLED==='true')),
      INFRA_GEMINI_RENDERED_KEY:enabled('infra')&&process.env.INFRA_GEMINI_RENDERED_ENABLED==='true'?bindings.secret():undefined,
      INFRA_PIKAPODS_ENABLED:bindings.text(String(enabled('infra')&&process.env.INFRA_PIKAPODS_ENABLED==='true')),
      INFRA_PIKAPODS_TOKEN:enabled('infra')&&process.env.INFRA_PIKAPODS_ENABLED==='true'?bindings.secret():undefined,
      INFRA_PIKAPODS_TARGETS:enabled('infra')&&process.env.INFRA_PIKAPODS_ENABLED==='true'?bindings.secret():undefined,
      INFRA_EVIDENCE_ENABLED:bindings.text(String(enabled('infra')&&process.env.INFRA_EVIDENCE_ENABLED==='true')),
      INFRA_EVIDENCE_SIFTO_KEY:enabled('infra')&&process.env.INFRA_EVIDENCE_ENABLED==='true'&&process.env.INFRA_EVIDENCE_SIFTO_ENABLED==='true'?bindings.secret():undefined,
      INFRA_EVIDENCE_TRENDIVIS_KEY:enabled('infra')&&process.env.INFRA_EVIDENCE_ENABLED==='true'&&process.env.INFRA_EVIDENCE_TRENDIVIS_ENABLED==='true'?bindings.secret():undefined,
      INFRA_EVIDENCE_POD_MONITOR_KEY:enabled('infra')&&process.env.INFRA_EVIDENCE_ENABLED==='true'&&process.env.INFRA_EVIDENCE_POD_MONITOR_ENABLED==='true'?bindings.secret():undefined,
      INFRA_RADAR_TOKEN:enabled('infra')&&process.env.INFRA_RADAR_ENABLED==='true'?bindings.secret():undefined,
      INFRA_ADMIN_TOKEN_HASH:enabled('infra')&&process.env.INFRA_ADMIN_ENABLED==='true'?bindings.secret():undefined,
      INFRA_LOGO_BUDGET:bindings.text(process.env.INFRA_LOGO_BUDGET??'0'),
      INFRA_LOGOS:enabled('infra')&&logoBucket?bindings.r2({name:logoBucket}):undefined,
      LOGO_DEV_SECRET_KEY:enabled('infra')&&process.env.INFRA_LOGO_FETCH_ENABLED==='true'?bindings.secret():undefined,
      DMDATA_DEVICE_TOKEN_HASHES:enabled('dmdata')?bindings.secret():undefined,
      TOMTOM_API_KEY:enabled('traffic')?bindings.secret():undefined,
      TRAFFIC_LICENSE_CONFIRMED:enabled('traffic')?bindings.text(process.env.TRAFFIC_LICENSE_CONFIRMED??'false'):undefined,
      TRAFFIC_ATTRIBUTION:enabled('traffic')?bindings.text(process.env.TRAFFIC_ATTRIBUTION??''):undefined,
      TRAFFIC_KEEP_LAST_DISPLAY:enabled('traffic')?bindings.text(process.env.TRAFFIC_KEEP_LAST_DISPLAY??'false'):undefined,
      TRAFFIC_DISPLAY_MAX_AGE_S:enabled('traffic')?bindings.text(process.env.TRAFFIC_DISPLAY_MAX_AGE_S??'1800'):undefined,
      TRAFFIC_INTERVAL_S:enabled('traffic')?bindings.text(process.env.TRAFFIC_INTERVAL_S??'3600'):undefined,
      TRAFFIC_MONTHLY_LIMIT:enabled('traffic')?bindings.text(process.env.TRAFFIC_MONTHLY_LIMIT??'750'):undefined,
      GEOLOGKIT_CLIENT_ID:geologkitNeeded?bindings.text(process.env.GEOLOGKIT_CLIENT_ID??''):undefined,
      GEOLOGKIT_REFRESH_TOKEN:geologkitNeeded && process.env.PIXOVUE_GEOLOGKIT_BOOTSTRAP!=='false'?bindings.secret():undefined,
      GEOLOGKIT_TOKEN_SEAL_KEY:geologkitNeeded?bindings.secret():undefined,
      GEOLOGKIT_DEVICE_ID:geologkitNeeded?bindings.text(process.env.GEOLOGKIT_DEVICE_ID??''):undefined,
      GEOLOGKIT_LOCATION_CONSENT:bindings.text(process.env.GEOLOGKIT_LOCATION_CONSENT??'false'),
      GEOLOGKIT_CONSENT_GENERATION:geologkitNeeded&&process.env.GEOLOGKIT_CONSENT_GENERATION?
        bindings.text(process.env.GEOLOGKIT_CONSENT_GENERATION):undefined,
      GEOLOGKIT_ENABLED:bindings.text(String(enabled('journey'))),
      GEOLOGKIT_MAP_ENABLED:bindings.text(String(enabled('journey') && process.env.PIXOVUE_JOURNEY_MAP_ENABLED!=='false')),
    }
  }};
});
