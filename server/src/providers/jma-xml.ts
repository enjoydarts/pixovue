import { SaxesParser, type SaxesTagNS } from 'saxes';

export const JMA='http://xml.kishou.go.jp/jmaxml1/';
export const ATOM='http://www.w3.org/2005/Atom';
const allowedNs=new Set([ATOM,JMA,JMA+'informationBasis1/',JMA+'elementBasis1/',JMA+'body/meteorology1/',JMA+'body/seismology1/']);
export interface XmlNode {local:string;uri:string;attrs:Record<string,string>;text:string;children:XmlNode[]}
export function parseXml(xml:string,maxNodes=70000):XmlNode {
  const stack:XmlNode[]=[];let root:XmlNode|null=null,nodes=0;
  const parser=new SaxesParser({xmlns:true});
  parser.on('doctype',()=>{throw Error('DTD prohibited');});
  parser.on('error',()=>{throw Error('invalid XML');});
  parser.on('opentag',(tag:SaxesTagNS)=>{
    if(++nodes>maxNodes||stack.length>=48)throw Error('XML limit');
    const attrs:Record<string,string>={};for(const a of Object.values(tag.attributes))if(a.uri===''&&a.value.length<=4096)attrs[a.local]=a.value;
    const node:XmlNode={local:tag.local,uri:tag.uri,attrs,text:'',children:[]};
    if(stack.length)stack.at(-1)!.children.push(node);else{if(root)throw Error('multiple roots');root=node;}
    stack.push(node);
  });
  const addText=(text:string)=>{const node=stack.at(-1);if(node){if(node.text.length+text.length>16384)throw Error('XML text limit');node.text+=text;}};
  parser.on('text',addText);parser.on('cdata',addText);parser.on('closetag',()=>{stack.pop();});
  parser.write(xml).close();if(!root||stack.length)throw Error('missing XML root');return root;
}
export function children(node:XmlNode|undefined|null,local:string):XmlNode[]{return node?.children.filter(x=>x.local===local&&allowedNs.has(x.uri))??[];}
export function child(node:XmlNode|undefined|null,local:string):XmlNode|undefined{return children(node,local)[0];}
export function text(node:XmlNode|undefined|null,local?:string):string|null {const value=(local?child(node,local):node)?.text.trim();return value||null;}
export function descendants(node:XmlNode|undefined|null,local:string):XmlNode[]{
 const found:XmlNode[]=[];if(!node)return found;const walk=(x:XmlNode)=>{for(const c of x.children){if(c.local===local&&allowedNs.has(c.uri))found.push(c);walk(c);}};walk(node);return found;
}
export function reportParts(xml:string,bodyType:'meteorology1'|'seismology1'){
 const root=parseXml(xml);if(root.local!=='Report'||root.uri!==JMA)throw Error('invalid JMA report');
 const control=child(root,'Control'),head=child(root,'Head'),body=child(root,'Body');
 if(control?.uri!==JMA||head?.uri!==JMA+'informationBasis1/'||body?.uri!==JMA+`body/${bodyType}/`)throw Error('invalid report namespaces');
 const status=text(control,'Status'),kind=text(head,'InfoType'),eventId=text(head,'EventID'),at=text(head,'ReportDateTime');
 if(status!=='通常'||!kind||!['発表','訂正','取消'].includes(kind)||!eventId||eventId.length>40||!at||!Number.isFinite(Date.parse(at)))return null;
 return {control,head,body,status,kind,eventId,at:new Date(at).toISOString().replace(/\.000Z$/,'Z'),serial:text(head,'Serial')};
}
