export type GeminiTier='all'|'paid'|'free';
export type GeminiComponentState='operational'|'degraded'|'partial_outage'|'major_outage'|'under_maintenance'|'unknown';
export interface GeminiComponent {id:string;name:string;tier:GeminiTier;state:GeminiComponentState}
export interface GeminiStatusResult {status:'ok'|'no-data'|'render-required'|'schema-mismatch';components:GeminiComponent[]}
export interface GeminiRenderedRow {name:string;state:string;tier:string}
const names:Record<string,string>={'API':'gemini-api','Gemini API':'gemini-api','Multimodal Live API':'multimodal-live-api','Google AI Studio':'ai-studio'};
const tiers:Record<string,GeminiTier>={'all tiers':'all','all':'all','billed / paid tier (critical)':'paid','paid tier (critical)':'paid','paid':'paid','free tier (sheddable)':'free','free':'free'};
const states:Record<string,GeminiComponentState>={'all systems operational':'operational','operational':'operational','normal':'operational','degraded performance':'degraded','degraded':'degraded','partial outage':'partial_outage','major outage':'major_outage','full outage':'major_outage','unavailable':'major_outage','under maintenance':'under_maintenance'};
const text=(s:string)=>s.replace(/<[^>]*>/g,' ').replace(/&nbsp;|\s+/gi,' ').trim();
const failure=(status:GeminiStatusResult['status']):GeminiStatusResult=>({status,components:[]});
export function parseGeminiRenderedRows(rows:GeminiRenderedRow[],overviewStatus:string,tierLabel?:string):GeminiStatusResult{
 const components:GeminiComponent[]=[];
 for(const row of rows){const id=names[row.name.trim()],tier=tiers[row.tier.trim().toLowerCase()],state=states[row.state.trim().toLowerCase()];
  if(!id||!tier||!state)continue;
  components.push({id:`${id}:${tier}`,name:row.name==='API'?'Gemini API':row.name,tier,state});
 }
 const tier=tierLabel?tiers[tierLabel.trim().toLowerCase()]:undefined;
 const overview=states[overviewStatus.trim().toLowerCase()];
 // The actual dashboard describes the selected tier overall. Historical bars
 // are not current component states, so preserve overall and component scopes.
 const distinct=new Set(rows.map(r=>names[r.name.trim()]).filter(Boolean));
 if(tier&&overview&&distinct.has('gemini-api')&&distinct.has('multimodal-live-api')&&distinct.has('ai-studio'))components.push({id:`overall:${tier}`,name:'Gemini API / Live / AI Studio',tier,state:overview});
 return components.length?{status:'ok',components}:failure('no-data');
}
/** Accept only current state data from the verified rendered page structure. */
export function parseGeminiRenderedStatus(html:string):GeminiStatusResult{
 if(!/<html\b/i.test(html))return failure('schema-mismatch');
 const rows=[...html.matchAll(/<div\b[^>]*data-testid=["']service-name["'][^>]*>([\s\S]*?)<\/div>\s*<ms-status-dashboard\b/gi)].map(m=>text(m[1]!));
 if(!rows.length)return failure('render-required');
 const selected=/\bdata-testid=["']tier-filter-(?:all|paid|free)["'][^>]*aria-selected=["']true["'][^>]*>([\s\S]*?)<\/button>/i.exec(html);
 const status=/<div\b[^>]*class=["']status(?:\s+status-large)?\s+(?:operational|partial-outage|full-outage|degraded|maintenance)["'][^>]*>[\s\S]*?<div\b[^>]*class=["']status-content["'][^>]*>\s*<span\b[^>]*>([\s\S]*?)<\/span>/i.exec(html);
 if(!selected||!status)return failure('schema-mismatch');
 const tier=text(selected[1]!),overview=text(status[1]!);
 return parseGeminiRenderedRows(rows.map(name=>({name,tier,state:''})),overview,tier);
}

export interface GeminiRenderedCapture {source:string;observedAt:string;observations:Array<{tier:GeminiTier;status:'ok';components:GeminiComponent[]}>}
export function validateGeminiCapture(value:unknown,now:Date):GeminiRenderedCapture|null{
 if(!value||typeof value!=='object')return null;
 const x=value as GeminiRenderedCapture;
 if(Object.keys(x).some(k=>!['source','observedAt','observations'].includes(k)))return null;
 if(x.source!=='https://aistudio.google.com/status'||typeof x.observedAt!=='string'||Math.abs(now.getTime()-Date.parse(x.observedAt))>300000||!Number.isFinite(Date.parse(x.observedAt))||new Date(x.observedAt).toISOString()!==x.observedAt||!Array.isArray(x.observations)||x.observations.length!==3)return null;
 const seen=new Set<string>();
 for(const observation of x.observations){
  if(!observation||typeof observation!=='object'||Object.keys(observation).some(k=>!['tier','status','components'].includes(k)))return null;
  if(!['all','paid','free'].includes(observation.tier)||seen.has(observation.tier)||observation.status!=='ok'||!Array.isArray(observation.components)||observation.components.length!==1)return null;
  const c=observation.components[0];if(!c||typeof c!=='object'||Object.keys(c).some(k=>!['id','name','tier','state'].includes(k))||c.id!==`overall:${observation.tier}`||c.tier!==observation.tier||c.name!=='Gemini API / Live / AI Studio'||!['operational','degraded','partial_outage','major_outage','under_maintenance','unknown'].includes(c.state))return null;
  seen.add(observation.tier);
 }
 return {source:x.source,observedAt:x.observedAt,observations:x.observations.map(o=>({tier:o.tier,status:'ok',components:o.components.map(c=>({id:c.id,name:c.name,tier:c.tier,state:c.state}))}))};
}
export function geminiCaptureState(capture:GeminiRenderedCapture):GeminiComponentState{
 const values=capture.observations.map(o=>o.components[0]!.state);
 for(const state of ['major_outage','partial_outage','degraded','under_maintenance','unknown','operational'] as const)if(values.includes(state))return state;
 return 'unknown';
}
