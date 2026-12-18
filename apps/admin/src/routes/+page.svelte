<script lang="ts">
  import { onMount } from 'svelte';
  import { resolve } from '$app/paths';
  import type { PageData } from './$types';
  import type { FeedPage, Feed } from '@pixovue/contracts';
  import { modes } from '@pixovue/contracts';

  let { data }: { data: PageData } = $props();
  let selected = $state(0);
  let playing = $state(true);
  let mode = $state<Feed['mode']>('standard');
  const nav = [
    { href: '/' as const, label: '概要' },
    { href: '/devices' as const, label: '端末' },
    { href: '/cards' as const, label: 'カード' },
    { href: '/providers' as const, label: 'データソース' },
    { href: '/alerts' as const, label: '通知' },
    { href: '/diagnostics' as const, label: '診断' },
  ];
  const modeNames = {
    standard: '標準',
    market: '市場',
    environment: '環境',
    developer: '開発',
    night: '夜間',
  };
  const glyphs: Record<string, string> = {
    A: '010101111101101',
    B: '110101110101110',
    C: '011100100100011',
    D: '110101101101110',
    E: '111100110100111',
    F: '111100110100100',
    G: '011100101101011',
    H: '101101111101101',
    I: '111010010010111',
    J: '001001001101010',
    K: '101101110101101',
    L: '100100100100111',
    M: '101111111101101',
    N: '101111111111101',
    O: '010101101101010',
    P: '110101110100100',
    Q: '010101101111011',
    R: '110101110101101',
    S: '011100010001110',
    T: '111010010010010',
    U: '101101101101111',
    V: '101101101101010',
    W: '101101111111101',
    X: '101101010101101',
    Y: '101101010010010',
    Z: '111001010100111',
    '0': '111101101101111',
    '1': '010110010010111',
    '2': '110001010100111',
    '3': '110001010001110',
    '4': '101101111001001',
    '5': '111100110001110',
    '6': '011100111101111',
    '7': '111001010010010',
    '8': '111101111101111',
    '9': '111101111001110',
    '.': '000000000000010',
    '-': '000000111000000',
    '+': '000010111010000',
    ':': '000010000010000',
    '/': '001001010100100',
    '%': '101001010100101',
    $: '010111110011010',
    '!': '010010010000010',
    '~': '000000011110000',
    ' ': '000000000000000',
  };
  let pages = $derived((data.pages[mode] ?? []) as FeedPage[]);
  let page = $derived(pages[selected] ?? pages[0]);
  let metric = $derived(
    data.metrics.find((item: { id: string }) => item.id === page?.id),
  );
  let raster = $derived(render(page));
  function render(current: FeedPage | undefined) {
    const grid = Array.from({ length: 832 }, () => '#101419');
    function line(value: string, y: number, color: string) {
      const chars = value.toUpperCase().slice(0, 12);
      const start = Math.max(1, Math.floor((52 - (chars.length * 4 - 1)) / 2));
      for (let i = 0; i < chars.length; i++) {
        const glyph = glyphs[chars[i]] ?? glyphs['-'];
        for (let n = 0; n < 15; n++)
          if (glyph[n] === '1')
            grid[(y + Math.floor(n / 3)) * 52 + start + i * 4 + (n % 3)] =
              color;
      }
    }
    let label = current?.label ?? 'PIXOVUE';
    if (current?.quality === 'stale') label = '! ' + label;
    if (current?.quality === 'delayed') label = 'D ' + label;
    if (current?.quality === 'closed') label = 'CL ' + label;
    line(label, 1, '#AAB6C5');
    line(
      (current?.estimate ? '~' : '') + (current?.value ?? '--'),
      9,
      current?.color ?? '#777777',
    );
    return grid;
  }
  function move(step: number) {
    selected = pages.length
      ? (selected + step + pages.length) % pages.length
      : 0;
  }
  onMount(() => {
    mode = data.config.defaultMode;
    let elapsed = 0;
    const timer = setInterval(() => {
      if (!playing) return;
      elapsed++;
      if (elapsed >= (page?.durationSec ?? 5)) {
        move(1);
        elapsed = 0;
      }
    }, 1000);
    return () => clearInterval(timer);
  });
</script>

<svelte:head><title>Pixovue | 概要</title></svelte:head>
<div class="shell">
  <aside>
    <img src="/logo-dark.svg" alt="Pixovue" />
    <nav>
      {#each nav as item (item.href)}<a
          href={resolve(item.href)}
          class:active={item.href === '/'}>{item.label}</a
        >{/each}
    </nav>
    <span class="muted"
      >{data.fixture ? 'ローカル · ダミーデータ' : 'Pixovue'}</span
    >
  </aside>
  <main>
    <header>
      <div>
        <h1>ダッシュボード</h1>
        <p>52 × 16 ピクセルの表示プレビュー</p>
      </div>
      <span class="badge">{data.fixture ? 'FIXTURE' : 'LIVE'}</span>
    </header>
    <section class="preview">
      <div class="row">
        <h2>端末プレビュー</h2>
        <label
          >モード <select bind:value={mode} onchange={() => (selected = 0)}
            >{#each modes as item (item)}<option value={item}
                >{modeNames[item]}</option
              >{/each}</select
          ></label
        >
      </div>
      <div
        class="pixel"
        role="img"
        aria-label={(page?.label ?? 'No data') + ' ' + (page?.value ?? '--')}
      >
        {#each raster as color, i (i)}<span style:background={color}
          ></span>{/each}
      </div>
      <div class="controls">
        <button onclick={() => move(-1)} aria-label="前のカード">←</button>
        <button onclick={() => (playing = !playing)}
          >{playing ? '一時停止' : '再生'}</button
        >
        <button onclick={() => move(1)} aria-label="次のカード">→</button>
        <span>{pages.length ? selected + 1 : 0} / {pages.length}</span>
      </div>
      {#if page}<dl>
          <div>
            <dt>状態</dt>
            <dd>{page.quality}</dd>
          </div>
          <div>
            <dt>ソース</dt>
            <dd>{metric?.source ?? '—'}</dd>
          </div>
          <div>
            <dt>観測時刻</dt>
            <dd>
              {metric?.observedAt
                ? new Date(metric.observedAt).toLocaleString('ja-JP', {
                    timeZone: 'Asia/Tokyo',
                  })
                : '—'}
            </dd>
          </div>
        </dl>{/if}
    </section>
    <div class="grid">
      <article>
        <h2>端末</h2>
        <p>{data.devices.length} 台登録済み</p>
        <a href={resolve('/devices')}>端末管理 →</a>
      </article>
      <article>
        <h2>データソース</h2>
        <p>{data.providers.length} 件の取得元</p>
        <a href={resolve('/providers')}>取得状況 →</a>
      </article>
    </div>
  </main>
</div>

<style>
  :global(*) {
    box-sizing: border-box;
  }
  :global(body) {
    margin: 0;
    background: #0c1015;
    color: #eef2f6;
    font:
      15px/1.5 system-ui,
      sans-serif;
  }
  .shell {
    min-height: 100vh;
    display: grid;
    grid-template-columns: 220px 1fr;
  }
  aside {
    background: #10161d;
    border-right: 1px solid #202a35;
    padding: 26px 17px;
    display: flex;
    flex-direction: column;
    gap: 30px;
  }
  aside img {
    width: 150px;
  }
  nav {
    display: grid;
    gap: 5px;
  }
  nav a {
    padding: 10px 12px;
    border-radius: 8px;
    color: #9aa8b5;
    text-decoration: none;
  }
  nav a:hover,
  nav a.active {
    background: #19232c;
    color: white;
  }
  .muted {
    color: #7d8b99;
    font-size: 12px;
    margin-top: auto;
  }
  main {
    padding: 40px clamp(20px, 5vw, 72px);
    max-width: 1200px;
    width: 100%;
    margin: auto;
  }
  header,
  .row {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 20px;
  }
  h1 {
    font-size: 30px;
    margin: 0;
  }
  p {
    color: #9aa8b5;
    margin: 6px 0;
  }
  .badge {
    background: #26313b;
    border-radius: 5px;
    padding: 5px 9px;
    font-size: 12px;
  }
  .preview,
  article {
    background: #111820;
    border: 1px solid #26313b;
    border-radius: 12px;
    padding: 22px;
  }
  .preview {
    margin-top: 26px;
  }
  h2 {
    font-size: 17px;
    margin: 0;
  }
  .pixel {
    display: grid;
    grid-template-columns: repeat(52, 1fr);
    grid-template-rows: repeat(16, 1fr);
    gap: 1px;
    aspect-ratio: 52/16;
    background: #080a0c;
    border: 10px solid #080a0c;
    border-radius: 7px;
    margin: 22px auto;
    max-width: 660px;
  }
  .pixel span {
    border-radius: 20%;
  }
  .controls {
    display: flex;
    justify-content: center;
    align-items: center;
    gap: 12px;
  }
  button,
  select {
    color: inherit;
    background: #17212a;
    border: 1px solid #354451;
    border-radius: 6px;
    padding: 8px 12px;
    font: inherit;
  }
  button:focus-visible,
  a:focus-visible,
  select:focus-visible {
    outline: 2px solid #26b9d1;
    outline-offset: 2px;
  }
  dl {
    display: flex;
    flex-wrap: wrap;
    gap: 22px;
    margin: 20px 0 0;
  }
  dt {
    color: #8c9ba9;
    font-size: 12px;
  }
  dd {
    margin: 2px 0 0;
  }
  .grid {
    display: grid;
    grid-template-columns: 1fr 1fr;
    gap: 15px;
    margin-top: 15px;
  }
  article a {
    color: #26b9d1;
  }
  @media (max-width: 760px) {
    .shell {
      grid-template-columns: 1fr;
    }
    aside {
      padding: 14px;
      gap: 12px;
    }
    aside img {
      width: 125px;
    }
    nav {
      display: flex;
      overflow: auto;
    }
    nav a {
      white-space: nowrap;
    }
    .muted {
      display: none;
    }
    main {
      padding: 25px 15px;
    }
    .grid {
      grid-template-columns: 1fr;
    }
  }
</style>
