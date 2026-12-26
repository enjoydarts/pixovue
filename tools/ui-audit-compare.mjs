// Combine matching synthetic renders at the native resolution and half scale.
import { createRequire } from 'node:module';
import { existsSync } from 'node:fs';
import { mkdir, readdir, writeFile } from 'node:fs/promises';
import path from 'node:path';

const require = createRequire(import.meta.url);
const root = path.resolve(process.argv[2] ?? 'build/ui-audit');
const localSharp = path.resolve('build/screenshot-tools/node_modules/sharp');
const sharp = require(process.env.SHARP_MODULE ??
  (existsSync(localSharp) ? localSharp : path.resolve('server/node_modules/sharp')));

async function images(directory, prefix = '') {
  const entries = await readdir(path.join(directory, prefix), { withFileTypes: true });
  const results = [];
  for (const entry of entries) {
    const name = path.join(prefix, entry.name);
    if (entry.isDirectory()) results.push(...await images(directory, name));
    else if (entry.name.endsWith('.png')) results.push(name);
  }
  return results.sort();
}

const before = new Set(await images(path.join(root, 'before')));
const after = new Set(await images(path.join(root, 'after')));
const rows = ['file,status'];
for (const name of [...new Set([...before, ...after])].sort()) {
  // Before the split, the detailed view was the only entry point.
  // Journey and Sifto acquired new drill-downs after the original split.
  // A legacy home screen cannot serve as a baseline for these new pages.
  const newDetail = /^audit-classic\/(journey|api-cost).*?-detail-/.test(name);
  const original = before.has(name) || newDetail ? name : name.replace(/-detail-(light|dark|ipv4|ipv6)-/, '-$1-');
  if (!before.has(original) || !after.has(name)) {
    rows.push(`${name},${before.has(name) ? 'before-only' : 'after-only'}`);
    continue;
  }
  const base = path.join(root, 'comparisons', name.replace(/\.png$/, ''));
  await mkdir(path.dirname(base), { recursive: true });
  const inputs = [path.join(root, 'before', original), path.join(root, 'after', name)];
  await compare(inputs, base);
  rows.push(`${name},before-and-after`);
}
await writeFile(path.join(root, 'comparisons', 'index.csv'), rows.join('\n') + '\n');
console.log(`Compared ${rows.length - 1} image paths; see ${path.join(root, 'comparisons', 'index.csv')}`);

async function compare(inputs, base) {
  for (const width of [1280, 640]) {
    const height = width * 5 / 8;
    const buffers = await Promise.all(inputs.map(file => sharp(file).resize(width, height).png().toBuffer()));
    await sharp({ create: { width: width * 2, height, channels: 3, background: '#152a39' } })
      .composite(buffers.map((input, index) => ({ input, left: index * width, top: 0 })))
      .png().toFile(`${base}-${width}.png`);
  }
}

// Optional local design references stay separate from public screenshots.
if (process.argv[3]) {
  const output = path.join(root, 'references');
  await mkdir(output, { recursive: true });
  const files = {
    Weather: 'classic/weather', Transit: 'daily/transit-light-rgb888',
    FuelPrices: 'daily/fuel-prices-light-rgb888',
    InternetHealth: 'audit-health/internet-health-ipv4-rgb888',
    Clock: 'classic/clock', Indoor: 'classic/indoor', Markets: 'classic/markets',
    AirQuality: 'earth/air-quality-light-rgb888',
  };
  for (const [name, file] of Object.entries(files)) {
    await compare([path.join(process.argv[3], name + '.png'),
      path.join(root, 'after', file + '.png')], path.join(output, name));
  }
}

const entries = [
  'classic/weather', 'daily/transit-light-rgb888', 'daily/fuel-prices-light-rgb888',
  'audit-health/internet-health-ipv4-rgb888', 'classic/clock', 'classic/indoor',
  'classic/markets', 'earth/air-quality-light-rgb888', 'classic/forecast',
  ...['news','journey','traffic','astronomy','api-cost','night'].map(name => 'audit-classic/'+name+'-light-rgb888'),
  'classic/services', 'classic/world', 'earth/earth-events-light-rgb888',
  'earth/earth-satellite-fixture-light-rgb888','earth/earth-day-night-light-rgb888',
  'earth/space-weather-light-rgb888', 'daily/cost-of-living-light-rgb888', 'daily/outdoor-conditions-light-rgb888',
  'artwork/gallery',
];
const details = [
  ...['traffic'].map(name => 'audit-classic/'+name+'-detail-light-rgb888'),
  'infra/services-rgb888','infra/world-rgb888','audit-health/internet-health-detail-ipv4-rgb888',
  ...['earth-events','air-quality','space-weather'].map(name => 'earth/'+name+'-detail-light-rgb888'),
  ...['transit','fuel-prices','cost-of-living','outdoor-conditions'].map(name => 'daily/'+name+'-detail-light-rgb888'),
  'artwork/gallery-detail',
];
const alerts = ['weather-alert','earthquake-warning','tsunami-warning','typhoon-map'].map(name => 'gallery/'+name);
const settingsPages = [12,0,11,1,2,8,9,10,3,4,5,6,13,7];
const sheets = [['home', 2, 8, 640], ['all-scenes', 3, entries.length, 480]];
if (existsSync(path.join(root,'after',details[0]+'.png'))) sheets.push(['details',3,details.length,480]);
if (existsSync(path.join(root,'after',alerts[0]+'.png'))) sheets.push(['alerts',2,4,640]);
if (existsSync(path.join(root, 'settings', '12.png'))) sheets.push(['settings', 3, settingsPages.length, 480]);
for (const [filename, columns, count, width] of sheets) {
  const sources = filename === 'settings'
    ? settingsPages.map(page => path.join(root,'settings',page+'.png'))
    : (filename === 'details' ? details : filename === 'alerts' ? alerts : entries.slice(0,count)).map(entry => path.join(root,'after',entry+'.png'));
  const gap = 12;
  const height = width * 5 / 8;
  const items = await Promise.all(sources.map(async (entry, i) => ({
    input: await sharp(entry).resize(width, height).png().toBuffer(),
    left: gap + i % columns * (width + gap),
    top: gap + Math.floor(i / columns) * (height + gap),
  })));
  await sharp({ create: { width: columns * (width + gap) + gap, height: Math.ceil(count / columns) * (height + gap) + gap,
    channels: 3, background: '#070e17' } }).composite(items).png().toFile(path.join(root, filename + '.png'));
}
