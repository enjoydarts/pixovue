import {test} from 'node:test';
import assert from 'node:assert/strict';
import {parseRecoveryAu,parseRecoveryUqList,parseRecoveryUqDetail,parseRecoveryConoha,parseRecoveryConohaDetail} from '../src/infra-recovery-public.ts';
test('au dynamic list heading does not establish clear status',()=>{
 const x=parseRecoveryAu('<html><h1>障害・長期工事などによるサービス停止に関するお知らせ一覧</h1><div class="dynamic"></div></html>');assert.equal(x.complete,false);assert.equal(x.notices.length,0);
});
test('UQ official listing structure and scoped explicit detail recovery',()=>{
 const x=parseRecoveryUqList('<h2>UQ WiMAXの復旧状況</h2><div class="uq-newsArea__list"><a href="/information/maintenance/post-123.html" class="uq-newsBlock"><div class="uq-newsBlock__date"><date>2026.12.21</date></div><div class="uq-newsBlock__text">合成通信障害</div></a></div><div class="uqv2-parts-flex3clm">','https://www.uqwimax.jp/information/maintenance/restore/area/kanto/');
 assert.equal(x.complete,true);assert.equal(x.notices[0]?.phase,'reported');assert.equal(x.notices[0]?.id,'post-123');
 const recovered=parseRecoveryUqDetail('<h2 class="uqv2-parts-title--md typeBdr">合成通信障害</h2><p>以下の対象エリアでは現在は復旧しております。</p><strong>対象エリア</strong><br>東京都合成地域<br><em>対象サービス</em><br>WiMAX+5G<br><strong>復旧日時</strong><br>2026年12月21日 12時00分頃</p><div class="uqv2-parts-flex3clm">',x.notices[0]!);
 assert.equal(recovered.phase,'resolved');assert.equal(recovered.updatedAt,null);assert.match(recovered.providerTimeLabel!,/12時00分/);assert(recovered.scope.includes('東京都合成地域'));
});
test('UQ invalid empty shell remains incomplete',()=>{assert.equal(parseRecoveryUqList('<h2>UQ WiMAXの障害状況</h2><div/>','https://www.uqwimax.jp/information/maintenance/failure/area/kanto/').complete,false)});
test('ConoHa preserves article query and takes newest explicit recovery block',()=>{
 const x=parseRecoveryConoha('<ul class="listNews"><li><a href="/wing/news/?btn_id=track&amp;ap=123456789" class="listNewsUnit"><div>2026-12-21</div><span class="textLink">【重要】サービスの停止と再開</span></a></li></ul>','https://www.conoha.jp/wing/news/');
 assert.equal(x.notices[0]?.sourceUrl,'https://www.conoha.jp/wing/news/?ap=123456789');assert.equal(x.notices[0]?.phase,'reported');
 const n=parseRecoveryConohaDetail('<div class="articleContents">【2026年12月21日 18:00時点】すべてのサーバーの再開が完了しました。【2026年12月21日 13:00時点】現在の進捗率は95％です。</div>',x.notices[0]!);
 assert.equal(n.phase,'resolved');assert.equal(n.providerTimeLabel,'2026年12月21日 18:00');assert.equal(n.updatedAt,null);
});

test('J-Quants correction history is publication evidence, never API normal',async()=>{
 const {parseRecoveryJquants}=await import('../src/infra-recovery-public.ts');
 const r=parseRecoveryJquants('<table><tr><th>Correction Date</th><th>Target API</th><th>Affected Period</th><th>Description</th></tr><tr><td>December 14, 2026</td><td>Example API</td><td>Past period</td><td>Corrected sample</td></tr></table>');
 assert.equal(r.notices.length,1);assert.equal(r.notices[0]?.kind,'notice');assert.equal(r.notices[0]?.publishedDate,'2026-12-14');assert.equal(r.notices[0]?.severity,'unknown');assert.equal(r.complete,false);
});
test('EODHD fixed demonstration validates schema but not account service state',async()=>{
 const {validateEodhdDemo}=await import('../src/infra-probe-validation.ts');
 assert.equal(validateEodhdDemo({error:'quota'},'2026-12-01','2026-12-04').valid,false);
 const r=validateEodhdDemo([{date:'2026-12-01',open:1,high:2,low:0.5,close:1.5}],'2026-12-01','2026-12-04');assert.equal(r.valid,true);assert.match(r.scope,/demonstration/);
 assert.equal(validateEodhdDemo([{date:'2026-12-07',open:1,high:2,low:1,close:1}],'2026-12-01','2026-12-04').valid,false);
});
