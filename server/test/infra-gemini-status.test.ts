import {test} from 'node:test';
import assert from 'node:assert/strict';
import {parseGeminiRenderedStatus,parseGeminiRenderedRows} from '../src/infra-gemini-status.ts';
const rows=['API','Multimodal Live API','Google AI Studio'].map(x=>`<div data-testid="service-name">${x}</div><ms-status-dashboard></ms-status-dashboard>`).join('');
test('raw client-rendered Gemini page remains unknown',()=>assert.equal(parseGeminiRenderedStatus('<html><title>Google AI Studio</title><script src="app.js"></script></html>').status,'render-required'));
test('actual rendered DOM structure yields scoped aggregate, not inferred per-component state',()=>{
 const r=parseGeminiRenderedStatus(`<html><button data-testid="tier-filter-all" aria-selected="true">All Tiers</button><div class="status operational"><div class="status-content"><span>All Systems Operational</span></div></div>${rows}</html>`);
 assert.deepEqual(r.components,[{id:'overall:all',name:'Gemini API / Live / AI Studio',tier:'all',state:'operational'}]);
});
test('historical normal prose cannot override missing live status, and explicit API tier rows remain independent',()=>{
 assert.equal(parseGeminiRenderedStatus(`<html>${rows}<article>All Systems Operational</article></html>`).status,'schema-mismatch');
 const r=parseGeminiRenderedRows([{name:'API',tier:'Paid Tier (CRITICAL)',state:'major outage'},{name:'Multimodal Live API',tier:'Free Tier (SHEDDABLE)',state:'degraded performance'}],'');
 assert.deepEqual(r.components.map(x=>[x.id,x.state]),[['gemini-api:paid','major_outage'],['multimodal-live-api:free','degraded']]);
});
