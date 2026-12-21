/** Validate the public fixed-interval EODHD demonstration response without retaining prices. */
export function validateEodhdDemo(value:unknown,from:string,to:string):{valid:boolean;count:number;scope:string}{
 const scope='public AAPL.US historical EOD demonstration';
 if(!Array.isArray(value)||!value.length||value.length>30)return {valid:false,count:0,scope};
 const seen=new Set<string>();for(const r of value){
  if(!r||typeof r.date!=='string'||!/^\d{4}-\d{2}-\d{2}$/.test(r.date)||r.date<from||r.date>to||seen.has(r.date)||!['open','high','low','close'].every(k=>typeof r[k]==='number'&&Number.isFinite(r[k])))return {valid:false,count:0,scope};
  seen.add(r.date);
 }
 return {valid:true,count:seen.size,scope};
}
