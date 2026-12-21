import { SourceError } from '../types.ts';

/** Strict streaming input for public JMA XML and JSON. Callers construct URLs
 * from fixed hosts and validated identifiers. No credentials are forwarded. */
export async function readPublicText(url: URL, media: 'json' | 'xml', maxBytes: number, fetcher: typeof fetch, timeoutMs = 8000): Promise<string> {
  if (url.protocol !== 'https:' || url.username || url.password || url.port || url.hash || url.search ||
      !['www.jma.go.jp','www.data.jma.go.jp'].includes(url.hostname)) throw new Error('invalid public URL');
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(),timeoutMs);
  try {
    const response = await fetcher(url.href,{method:'GET',redirect:'manual',signal:controller.signal,headers:{Accept:media==='json'?'application/json':'application/atom+xml, application/xml, text/xml'}});
    if (!response.ok) { await response.body?.cancel().catch(()=>undefined); throw new SourceError(response.status, Number(response.headers.get('Retry-After'))||0); }
    const type = (response.headers.get('Content-Type')??'').split(';')[0]!.trim().toLowerCase();
    if ((media==='json' ? type!=='application/json' : !['application/atom+xml','application/xml','text/xml'].includes(type)) || !response.body) {
      await response.body?.cancel().catch(()=>undefined); throw new Error('unexpected media type');
    }
    const length=Number(response.headers.get('Content-Length')??0);
    if (length>maxBytes) {await response.body.cancel();throw new Error('body too large');}
    const reader=response.body.getReader();let size=0;const chunks:Uint8Array[]=[];
    try { for (;;) {const result=await reader.read();if(result.done)break;size+=result.value.byteLength;if(size>maxBytes)throw new Error('body too large');chunks.push(result.value);} }
    finally { await reader.cancel().catch(()=>undefined); }
    const bytes=new Uint8Array(size);let offset=0;for(const chunk of chunks){bytes.set(chunk,offset);offset+=chunk.byteLength;}
    return new TextDecoder('utf-8',{fatal:true}).decode(bytes);
  } finally {clearTimeout(timeout);}
}
