import {readPublicText} from './public-data.ts';
import {ATOM,parseXml,reportParts,children,child,text,descendants,type XmlNode} from './jma-xml.ts';
import {isoSeconds,makeEnvelope,type Envelope} from '../types.ts';

const feedBase='https://www.data.jma.go.jp/developer/xml/feed/';
const currentUrl='https://www.jma.go.jp/bosai/typhoon/data/targetTc.json';
export type TyphoonPoint={at:string;label:string;center:string|null;latitude?:number|null;longitude?:number|null;pressureHpa:number|null;windMps:number|null;gustMps:number|null;direction:string|null;speedKmh:number|null;radiusKm:number|null;stormRadiusKm:number|null;warningRadiusKm:number|null};
export type Typhoon={id:string;number:string|null;name:string|null;classification:string|null;strength:string|null;size:string|null;reportedAt:string;points:TyphoonPoint[]};
export type TyphoonPayload={version:1;coverage:'complete'|'partial';storms:Typhoon[];activeCount:number;checkedAt:string;reason?:string};
function number(n:XmlNode|undefined):number|null {const t=text(n),v=t===null?NaN:Number(t);return Number.isFinite(v)&&v>=0?v:null;}
function typed(n:XmlNode|undefined,local:string,type:string,unit?:string):XmlNode|undefined{return descendants(n,local).find(x=>x.attrs.type===type&&(!unit||x.attrs.unit===unit));}
function radius(n:XmlNode|undefined,type:string):number|null {
 const circle=descendants(n,'Circle').find(c=>c.attrs.type===type)??descendants(descendants(n,'WarningAreaPart').find(c=>c.attrs.type===type),'Circle')[0];
 const axes=descendants(circle,'Axis');
 // Directional radii describe an asymmetric wind field. Only an explicit
 // all-direction radius can be rendered as a circle around its center.
 if(axes.length!==1||child(axes[0],'Direction')?.attrs.condition!=='全域')return null;
 return number(descendants(axes[0],'Radius').find(x=>x.attrs.unit==='km'));
}
export function parseTyphoon(xml:string):{storm:Typhoon;cancel:boolean}|null {
 const report=reportParts(xml,'meteorology1');if(!report||!/^TC\d{4}$/.test(report.eventId))return null;
 if(report.kind==='取消')return {storm:{id:report.eventId,number:null,name:null,classification:null,strength:null,size:null,reportedAt:report.at,points:[]},cancel:true};
 const infos=descendants(report.body,'MeteorologicalInfo');const points:TyphoonPoint[]=[];let name:string|null=null,numberText:string|null=null,classification:string|null=null,strength:string|null=null,size:string|null=null;
 for(const info of infos.slice(0,16)){
  const time=child(info,'DateTime'),at=text(time);if(!at||!Number.isFinite(Date.parse(at)))continue;
  const label=time?.attrs.type??'';if(!label)continue;
  const center=descendants(info,'CenterPart')[0],wind=descendants(info,'WindPart')[0];
  const current=label==='実況';if(current){const call=descendants(info,'TyphoonNamePart')[0],classes=descendants(info,'ClassPart')[0];name=text(call,'NameKana')??text(call,'Name');numberText=text(call,'Number');classification=text(classes,'TyphoonClass');strength=text(classes,'IntensityClass');size=text(classes,'AreaClass');}
  const coordinate=typed(center,'Coordinate','中心位置（度）')??descendants(info,'BasePoint').find(x=>x.attrs.type==='中心位置（度）');
  const match=coordinate?.text.match(/^([+-]\d+(?:\.\d+)?)([+-]\d+(?:\.\d+)?)\/$/);const lat=match?Number(match[1]):NaN,lon=match?Number(match[2]):NaN;
  points.push({at:isoSeconds(new Date(at)),label,center:coordinate?.attrs.description??text(coordinate),latitude:Number.isFinite(lat)&&Math.abs(lat)<=90?lat:null,longitude:Number.isFinite(lon)&&Math.abs(lon)<=180?lon:null,pressureHpa:number(typed(center,'Pressure','中心気圧','hPa')),
    windMps:number(typed(wind,'WindSpeed','最大風速','m/s')),gustMps:number(typed(wind,'WindSpeed','最大瞬間風速','m/s')),direction:text(typed(center,'Direction','移動方向')),
    speedKmh:number(typed(center,'Speed','移動速度','km/h')),radiusKm:radius(info,'予報円'),stormRadiusKm:radius(info,'暴風域'),warningRadiusKm:radius(info,'暴風警戒域')});
 }
 if(!points.length)return null;return {storm:{id:report.eventId,number:numberText,name,classification,strength,size,reportedAt:report.at,points},cancel:false};
}
export function feedLinks(xml:string):string[]{
 const root=parseXml(xml,100000);if(root.uri!==ATOM||root.local!=='feed')throw Error('invalid Atom');
 const links=new Set<string>();for(const entry of children(root,'entry')){
  const value=child(entry,'link')?.attrs.href;if(!value||!/^https:\/\/www\.data\.jma\.go\.jp\/developer\/xml\/data\/\d{14}_\d+_VPTW(?:60|61|62)_\d+\.xml$/.test(value))continue;
  if(text(entry,'id')!==value)continue;links.add(value);
 }return [...links];
}
export async function fetchTyphoons(now:Date,fetcher:typeof fetch=fetch):Promise<Envelope<TyphoonPayload>|null>{
 const current=JSON.parse(await readPublicText(new URL(currentUrl),'json',128*1024,fetcher));
 if(!Array.isArray(current)||current.length>16)return null;
 const checkedAt=isoSeconds(now);
 if(!current.length)return makeEnvelope('jma',checkedAt,now,900,{version:1,coverage:'complete',storms:[],activeCount:0,checkedAt});
 const ids=new Set<string>();for(const item of current){const id=item?.tropicalCyclone;if(typeof id!=='string'||!/^TC\d{4}$/.test(id))return makeEnvelope('jma',checkedAt,now,300,{version:1,coverage:'partial',storms:[],activeCount:current.length,checkedAt,reason:'unsupported_current_list'},'partial');ids.add(id);}
 let links:string[]=[];let partial=false;
 try{links=feedLinks(await readPublicText(new URL(feedBase+'extra.xml'),'xml',1024*1024,fetcher));}catch{partial=true;}
 try{links.push(...feedLinks(await readPublicText(new URL(feedBase+'extra_l.xml'),'xml',6*1024*1024,fetcher)));}catch{partial=true;}
 const storms=new Map<string,{storm:Typhoon;cancel:boolean}>();
 for(const url of [...new Set(links)].sort().reverse().slice(0,16)){
  try{const result=parseTyphoon(await readPublicText(new URL(url),'xml',512*1024,fetcher));if(!result||!ids.has(result.storm.id)||Date.parse(result.storm.reportedAt)>now.getTime())continue;const previous=storms.get(result.storm.id);if(!previous||previous.storm.reportedAt<result.storm.reportedAt)storms.set(result.storm.id,result);}catch{partial=true;}
 }
 const active=[...storms.values()].filter(x=>!x.cancel).map(x=>x.storm);partial||=active.length!==ids.size;
 const observed=active.reduce((latest,s)=>s.reportedAt>latest?s.reportedAt:latest,'')||checkedAt;
 return makeEnvelope('jma',observed,now,900,{version:1,coverage:partial?'partial':'complete',storms:active,activeCount:ids.size,checkedAt},partial?'partial':'ok');
}
