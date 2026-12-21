import {test} from 'node:test';
import assert from 'node:assert/strict';
import {parseOfficialPage} from '../src/infra-status-pages.ts';

test('Docomo extracts explicit regional alt statuses and does not read legend text as a component',()=>{
 const html=`<p>正常</p><table><tr><th headers="cell-name1">全国</th><td headers="cell-status1"><img alt="正常"></td><td></td></tr><tr><th>見出し</th><td>現在の状況</td></tr><tr><th headers="cell-name2">東京都</th><td headers="cell-status2"><img alt="ご利用しづらい状況"></td><td></td></tr><tr><th headers="cell-name2">神奈川県</th><td headers="cell-status2"><img alt="正常"></td><td></td></tr></table>`;
 const r=parseOfficialPage('docomo',html,new Date('2026-12-21T00:00:00Z'));
 assert.equal(r.quality,'partial');assert.deepEqual(r.components,[{id:'national',name:'全国',state:'operational'},{id:'prefecture-東京都',name:'東京都',state:'degraded'},{id:'prefecture-神奈川県',name:'神奈川県',state:'operational'}]);
 assert.equal(r.incidents.length,1);assert.match(r.incidents[0]!.title,/東京都/);assert.equal(r.incidents[0]!.phase,'active');assert.equal(r.incidents[0]!.severity,'degraded');
});

test('IIJ listing records are announcements and do not assert active status',()=>{
 const html=`<table class="list_announce"><tr><td class="list_announce">2026/12/14</td><td class="list_announce"><a href="/info/trouble/123.html">障害発生報告(2026/12/14)</a></td></tr></table>`;
 const r=parseOfficialPage('iij',html,new Date('2026-12-21T00:00:00Z'));
 assert.equal(r.components.length,0);assert.equal(r.incidents.length,1);assert.equal(r.incidents[0]!.phase,'reported');assert.equal(r.incidents[0]!.startedAt,null);assert.equal(r.incidents[0]!.updatedAt,'2026-12-14T00:00:00.000Z');
});

test('Rakuten marks only explicit recovery titles as resolved; empty/current page is not normal',()=>{
 const html=`<custom-information-list><div><dt>2026年12月14日</dt><dd><a href="/information/failure/4045/">【復旧】楽天モバイルの一部手続き</a><a href="/information/failure/4046/">通信サービスがご利用しづらい状況</a></dd></div></custom-information-list>`;
 const r=parseOfficialPage('rakuten',html,new Date('2026-12-21T00:00:00Z'));
 assert.equal(r.incidents.length,2);assert.equal(r.incidents[0]!.phase,'resolved');assert.equal(r.incidents[1]!.phase,'reported');assert.equal(r.components.length,0);
});

test('ConoHa public news list yields dated provider notices without claiming live incident state',()=>{
 const html=`<div><a href="/wing/news/?ap=1">WING 2026-12-14 【障害復旧】[ConoHa] メール利用不可の事象について NEW</a><a href="/vps/news/?ap=2">VPS 2026-12-15 【障害発生】[ConoHa] API利用不可</a><a href="/vps/news/?ap=3">VPS 2026-12-16 【リリース】OSテンプレート</a></div>`;
 const r=parseOfficialPage('conoha',html,new Date('2026-12-21T00:00:00Z'));
 assert.equal(r.incidents.length,2);assert.equal(r.incidents[0]!.phase,'resolved');assert.equal(r.incidents[1]!.phase,'reported');assert.equal(r.incidents[0]!.updatedAt,'2026-12-14T00:00:00.000Z');assert.equal(r.components.length,0);
});

test('Unsupported dynamic carrier markup stays partial and unknown',()=>{
 for(const id of ['softbank','au','uq','jquants']){
  const r=parseOfficialPage(id,'<h1>障害情報</h1><div id="empty-data"></div>',new Date());
  assert.equal(r.quality,'partial');assert.deepEqual(r.components,[]);assert.deepEqual(r.incidents,[]);
 }
});
