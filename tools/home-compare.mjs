// Compare the home observation renders with ten local design reference PNGs.
import { createRequire } from 'node:module';
import { mkdir, writeFile } from 'node:fs/promises';
import path from 'node:path';

const [mockFolder, ...extra] = process.argv.slice(2);
if (!mockFolder || extra.length) {
  console.error('Usage: node tools/home-compare.mjs <local-mock-folder>');
  process.exit(2);
}

const require = createRequire(import.meta.url);
const sharp = require(process.env.SHARP_MODULE ?? '../server/node_modules/sharp');
const root = path.resolve(import.meta.dirname, '../build/home-check');
const output = path.join(root, 'comparisons');
const widths = [1280, 640, 320];
const cases = [
  ['Clock', '時計'],
  ['Weather', '天気'],
  ['Forecast', '週間予報'],
  ['OutdoorConditions', '屋外環境'],
  ['AirQuality', '大気質'],
  ['Indoor', '室内環境'],
  ['OutdoorSummer', '屋外環境（夏）'],
  ['Weather-Stale', '天気（古い位置）'],
  ['AirQuality-Partial', '大気質（一部欠測）'],
  ['Indoor-Partial', '室内環境（一部欠測）'],
].map(([name, title], index) => {
  const render = `${name}-light-rgb888.png`;
  return {
    name,
    title,
    normal: index < 6,
    before: path.join(root, 'before', render),
    after: path.join(root, 'after', render),
    mock: path.resolve(mockFolder, `${name}.png`),
  };
});

async function validateInputs() {
  const issues = [];
  for (const entry of cases) {
    for (const source of ['before', 'after', 'mock']) {
      const filename = path.basename(entry[source]);
      try {
        const { format, width, height } = await sharp(entry[source]).metadata();
        if (format !== 'png' || width * 5 !== height * 8 ||
            (source !== 'mock' && (width !== 1280 || height !== 800))) {
          issues.push(`${source}/${filename} has unexpected format or dimensions (${format} ${width}×${height})`);
        }
      } catch {
        issues.push(`${source}/${filename} is missing or unreadable`);
      }
    }
  }
  if (issues.length) {
    console.error('Could not compare all ten cases. Existing outputs were preserved.');
    for (const issue of issues) console.error(`- ${issue}`);
    process.exit(1);
  }
}

function resized(source, width, height) {
  return sharp(source).resize(width, height).png().toBuffer();
}

async function composite(file, width, height, items) {
  await sharp({ create: { width, height, channels: 3, background: '#000000' } })
    .composite(items)
    .removeAlpha()
    .png()
    .toFile(file);
}

await validateInputs();
await mkdir(output, { recursive: true });
const manifest = { comparison: ['before-after', 'mock-after'], overview: '../overview.png',
  mode: 'light-rgb888', cases: [] };

for (const { name, title, before, mock, after } of cases) {
  const pairs = [];
  for (const width of widths) {
    const height = width * 5 / 8;
    const [previous, reference, current] = await Promise.all(
      [before, mock, after].map(source => resized(source, width, height)));
    const beforeAfter = `${name}-before-after-${width}.png`;
    const mockAfter = `${name}-mock-after-${width}.png`;
    await Promise.all([[beforeAfter, previous], [mockAfter, reference]].map(([filename, left]) =>
      composite(path.join(output, filename), width * 2, height, [
        { input: left, left: 0, top: 0 },
        { input: current, left: width, top: 0 },
      ])));
    pairs.push({ width, height, beforeAfter, mockAfter });
  }
  manifest.cases.push({ name, title, mock: `${name}.png`, render: path.basename(after), pairs });
}

const tiles = await Promise.all(cases.filter(entry => entry.normal).map(async ({ after }, index) => ({
  input: await resized(after, 640, 400),
  left: index % 2 * 640,
  top: Math.floor(index / 2) * 400,
})));
await composite(path.join(root, 'overview.png'), 1280, 1200, tiles);
await writeFile(path.join(output, 'manifest.json'), JSON.stringify(manifest, null, 2) + '\n');

const cards = manifest.cases.map(entry => {
  const full = entry.pairs.find(pair => pair.width === 1280);
  const initial = entry.pairs.find(pair => pair.width === 640);
  const links = (field, label) => `<figure>
  <figcaption>${label}</figcaption>
  <a href="${full[field]}"><img src="${initial[field]}" width="1280" height="400"
    data-field="${field}" alt="${entry.title}の比較" loading="lazy"></a>
</figure>`;
  return `<section data-case="${entry.name}"><h2>${entry.title}</h2>
${links('beforeAfter', '変更前 ／ 変更後')}
${links('mockAfter', 'モック ／ 変更後')}
</section>`;
}).join('\n');

await writeFile(path.join(output, 'index.html'), `<!doctype html>
<html lang="ja">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Pixovue ホーム画面比較</title>
<style>
  :root { color-scheme: dark; }
  body { margin: 2rem auto; padding: 0 1rem; max-width: 160rem; font: 1rem system-ui, sans-serif; }
  header { display: flex; justify-content: space-between; align-items: baseline; gap: 1rem; flex-wrap: wrap; }
  h1, h2 { line-height: 1.3; }
  h2 { margin-bottom: 0; }
  figure { margin: 1rem 0 2rem; }
  figcaption { margin-bottom: .4rem; }
  img { display: block; max-width: 100%; height: auto; }
  select { font: inherit; }
</style>
</head>
<body>
<header>
  <h1>Pixovue ホーム画面比較</h1>
  <label>1画面の幅 <select id="width">
    <option value="1280">1280 px</option>
    <option value="640" selected>640 px</option>
    <option value="320">320 px</option>
  </select></label>
</header>
<nav><a href="../overview.png">通常6画面</a> · <a href="manifest.json">比較一覧</a></nav>
${cards}
<script>
  const cases = ${JSON.stringify(manifest.cases)};
  const width = document.getElementById('width');
  width.addEventListener('change', () => {
    for (const entry of cases) {
      const pair = entry.pairs.find(item => item.width === Number(width.value));
      const section = document.querySelector('[data-case="' + entry.name + '"]');
      for (const img of section.querySelectorAll('img[data-field]')) {
        img.src = pair[img.dataset.field];
        img.width = pair.width * 2;
        img.height = pair.height;
      }
    }
  });
</script>
</body>
</html>
`);

console.log('Created 60 comparison images, an overview, and a gallery in build/home-check.');
