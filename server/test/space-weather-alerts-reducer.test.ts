import test from 'node:test';
import assert from 'node:assert/strict';
import { reduceSpaceWeatherAlerts, snapshotForResponse, type AlertFeed, type SpaceWeatherAlertSnapshot, type StoredFeed } from '../src/space-weather-alerts.ts';
import type { Bulletin } from '../src/providers/space-weather-alerts.ts';
import type { Observation } from '../src/providers/space-weather-observations.ts';

const BASE=1_800_000_000;
function feed(feed:AlertFeed,now:number,rows:Array<Bulletin|Observation>=[],observedAt:number|null=now,reason:string|null=null):StoredFeed{
  return {feed,rows:rows as Bulletin[]|Observation[],fetchedAt:now,observedAt,issuedAt:null,nextDue:now+60,failures:0,circuitUntil:0,etag:null,lastModified:null,reason};
}
function feeds(now:number,xray:Observation[]=[],protons:Observation[]=[],alerts:Bulletin[]=[]):StoredFeed[]{
  return [feed('alerts',now,alerts,alerts.at(-1)?.issuedAt??null),feed('xray',now,xray,xray.at(-1)?.at??null),
    feed('scales',now,[],null),feed('protons',now,protons,protons.at(-1)?.at??null),feed('kp',now,[],null)];
}
function xray(at:number,level:number):Observation{return {at,family:'flare',kind:'observed',level,value:level>=1?1e-5:1e-6,unit:'W/m²'};}
function proton(at:number,level:number):Observation{return {at,family:'radiation',kind:'observed',level,value:level>=1?12:1,unit:'pfu'};}
function active(snapshot:SpaceWeatherAlertSnapshot,family:'flare'|'radiation'){
  return snapshot.active.find(event=>event.family===family&&event.origin==='derived');
}

test('flare episode keeps one ID, gates sound on two samples, and preserves ended history through the next rolling window',()=>{
  let now=BASE;
  let x=[xray(now,1)];
  let first=reduceSpaceWeatherAlerts({revision:1,now,feeds:feeds(now,x)});
  const firstEvent=active(first,'flare');
  assert.ok(firstEvent);
  assert.equal(firstEvent.notificationEligibleUntil,undefined);

  now+=60;x=[...x,xray(now,1)];
  let second=reduceSpaceWeatherAlerts({revision:2,now,feeds:feeds(now,x),previous:first});
  const secondEvent=active(second,'flare');
  assert.ok(secondEvent);
  assert.equal(secondEvent.id,firstEvent.id);
  assert.equal(secondEvent.notificationEligibleUntil,now+600);

  now+=60;x=[...x,xray(now,2)];
  const third=reduceSpaceWeatherAlerts({revision:3,now,feeds:feeds(now,x),previous:second});
  const thirdEvent=active(third,'flare');
  assert.ok(thirdEvent);
  assert.equal(thirdEvent.id,secondEvent.id);
  assert.equal(thirdEvent.notificationEligibleUntil,secondEvent.notificationEligibleUntil,'an active episode cannot renew its sound window');

  const releaseAt=now;
  const low=xray(releaseAt+60,0);
  x=[...x,low];
  for(let index=2;index<=5;index++)x=[...x,xray(releaseAt+index*60,0)];
  now=releaseAt+300;
  const ended=reduceSpaceWeatherAlerts({revision:4,now,feeds:feeds(now,x),previous:third});
  assert.equal(active(ended,'flare'),undefined);
  assert.ok(ended.recent.some(event=>event.id===thirdEvent.id&&event.lifecycle==='ended'));

  now+=60;x=[...x,xray(now,1),xray(now+60,1)];now+=60;
  const restarted=reduceSpaceWeatherAlerts({revision:5,now,feeds:feeds(now,x),previous:ended});
  const newEvent=active(restarted,'flare');
  assert.ok(newEvent);
  assert.notEqual(newEvent.id,thirdEvent.id,'a confirmed release permits a new episode ID');
  assert.ok(restarted.recent.some(event=>event.id===thirdEvent.id&&event.lifecycle==='ended'));
});

test('partial or replayed flare evidence keeps the episode ID and cannot renew notification eligibility',()=>{
  let now=BASE;
  const rows=[xray(now,1),xray(now+60,1)];now+=60;
  const first=reduceSpaceWeatherAlerts({revision:1,now,feeds:feeds(now,rows)});
  const event=active(first,'flare');
  assert.ok(event?.notificationEligibleUntil);

  now+=60;
  const replay=reduceSpaceWeatherAlerts({revision:2,now,feeds:feeds(now,rows),previous:first});
  const replayed=active(replay,'flare');
  assert.ok(replayed);
  assert.equal(replayed.id,event.id);
  assert.equal(replayed.notificationEligibleUntil,event.notificationEligibleUntil);
  assert.equal(replay.coverage,'partial','missing independent source feeds suppress audible alerts');

  const response=snapshotForResponse(replay,Number(event.notificationEligibleUntil)+1);
  assert.equal(active(response,'flare')?.notificationEligibleUntil,undefined,'expired evidence is stripped at read time');
});

test('proton bins use the last observed sample in each bin and retain one ID for a long event',()=>{
  const t0=BASE;
  const p=[proton(t0+30,1),proton(t0+240,0),proton(t0+330,1),proton(t0+630,1)];
  let now=t0+630;
  let current=reduceSpaceWeatherAlerts({revision:1,now,feeds:feeds(now,[],p)});
  assert.equal(active(current,'radiation'),undefined,'the first bin ends below S1, so two following highs are insufficient');

  p.push(proton(t0+930,1));now=t0+930;
  current=reduceSpaceWeatherAlerts({revision:2,now,feeds:feeds(now,[],p),previous:current});
  const first=active(current,'radiation');
  assert.ok(first);
  assert.ok(first.notificationEligibleUntil);

  p.push(proton(t0+1230,1),proton(t0+1530,2));now=t0+1530;
  const continued=reduceSpaceWeatherAlerts({revision:3,now,feeds:feeds(now,[],p),previous:current});
  const next=active(continued,'radiation');
  assert.ok(next);
  assert.equal(next.id,first.id);
  assert.equal(next.notificationEligibleUntil,first.notificationEligibleUntil);
});

test('explicit cancellation remains in bounded recent history after the bulletin rolls out',()=>{
  const issued=BASE;
  const target:Bulletin={id:`noaa:ALTXMF:1:${issued}`,code:'ALTXMF',serial:'1',issuedAt:issued,family:'radio',kind:'alert',level:2,summary:'official alert'};
  let now=issued;
  const before=reduceSpaceWeatherAlerts({revision:1,now,feeds:feeds(now,[],[],[target])});
  assert.ok(before.active.some(event=>event.id===`noaa:${target.id}`));
  const cancel:Bulletin={id:`noaa:ALTXMF:2:${issued+60}`,code:'ALTXMF',serial:'2',issuedAt:issued+60,family:'radio',kind:'cancel',level:2,reference:'1',summary:'official cancellation'};
  now+=60;
  const canceled=reduceSpaceWeatherAlerts({revision:2,now,feeds:feeds(now,[],[],[target,cancel]),previous:before});
  assert.ok(canceled.recent.some(event=>event.lifecycle==='canceled'));
  now+=60;
  const rolled=reduceSpaceWeatherAlerts({revision:3,now,feeds:feeds(now),previous:canceled});
  assert.ok(rolled.recent.some(event=>event.lifecycle==='canceled'));
});

test('NOAA forecast bulletins remain official and display-only', () => {
  const watch: Bulletin = {
    id: 'noaa:WATA50:9:1800000000', code: 'WATA50', serial: '9', issuedAt: BASE,
    family: 'geomagnetic', kind: 'watch', level: 5, summary: 'Synthetic geomagnetic watch',
  };
  const snapshot = reduceSpaceWeatherAlerts({revision: 1, now: BASE, feeds: feeds(BASE, [], [], [watch])});
  assert.equal(snapshot.active.length, 0);
  const event = snapshot.recent.find((item) => item.lifecycle === 'watch');
  assert.equal(event?.origin, 'official');
  assert.equal(event?.kind, 'forecast');
  assert.equal(event?.notificationEligibleUntil, undefined);
});
