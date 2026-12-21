import { test } from 'node:test';
import assert from 'node:assert/strict';
import { normalizeJmaAlerts, acceptsJmaUpdate, type JmaArea } from '../src/providers/jma-alerts.ts';

const area: JmaArea = { officeCode: '120000', code: '120010', name: '千葉市', mode: 'fixed', locationObservedAt: null, revision: 'r1' };
const now = new Date('2026-12-21T00:00:00Z');
function report(type: string, kinds: unknown[], code = area.code, at = '2026-12-20T23:59:00Z') {
  return { dataTypeCode:type, reportDatetime:at, controlDatetime:at, publishingOffice:'気象庁', infoType:'発表', warning:{class20Items:[{areaCode:code,kinds}]} };
}
const none = [{status:'発表警報・注意報はなし'}];
const full = () => ['VPWW55','VPWW56','VPWW57','VPWW58','VPWW59','VPWW60','VPWW61'].map(type=>report(type,none));

test('normalizes R8 class20Items by exact area and reports complete coverage',()=>{
  const raw=full();raw[0]=report('VPWW55',[{code:'03',status:'発表'},{code:'43',status:'継続'}]);raw[0]!.warning.class20Items.unshift({areaCode:'120020',kinds:[{code:'33',status:'発表'}]});
  const result=normalizeJmaAlerts(raw,area,now);assert.equal(result?.status,'ok');assert.equal(result?.payload?.coverage,'complete');assert.deepEqual(result?.payload?.alerts.map(a=>a.code),['43','03']);assert.equal(result?.payload?.alerts[0]?.level,4);
});
test('marks a missing required report partial and rejects malformed shape',()=>{assert.equal(normalizeJmaAlerts(full().slice(1),area,now)?.payload?.coverage,'partial');assert.equal(normalizeJmaAlerts({},area,now),null)});
test('uses latest correction, excludes cleared and rejects out-of-family codes',()=>{const raw=full();raw.push({...report('VPWW55',[{code:'10',status:'解除'},{code:'43',status:'継続'}]),controlDatetime:'2026-12-21T00:00:00Z'});const result=normalizeJmaAlerts(raw,area,now);assert.equal(result?.payload?.alerts.length,1);assert.equal(result?.payload?.alerts[0]?.code,'43');assert.equal(result?.payload?.reports.VPWW55,'2026-12-21T00:00:00Z')});
test('accepts only monotonic reports in the same area revision',()=>{const envelope=normalizeJmaAlerts(full(),area,now);assert.ok(envelope);const a=envelope.payload!;assert.equal(acceptsJmaUpdate(a,a),true);assert.equal(acceptsJmaUpdate({...a,areaRevision:'r2'},a),false);assert.equal(acceptsJmaUpdate({...a,reports:{...a.reports,VPWW55:'2026-12-20T00:00:00Z'}},a),false)});
