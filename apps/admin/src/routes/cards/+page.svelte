<script lang="ts">
  import { onMount, untrack } from 'svelte';
  import { enhance } from '$app/forms';
  import { resolve } from '$app/paths';
  import { cardIds, modes } from '@pixovue/contracts';
  import type { Config } from '@pixovue/contracts';
  import type { ActionData, PageData } from './$types';
  let { data, form }: { data: PageData; form: ActionData } = $props();
  // eslint-disable-next-line svelte/prefer-writable-derived -- the form needs a deeply reactive editable clone
  let config = $state<Config>(untrack(() => structuredClone(data.config)));
  $effect(() => {
    config = structuredClone(data.config);
  });
  let ready = $state(false);
  onMount(() => {
    ready = true;
  });
  let mode = $state<Config['defaultMode']>('standard');
  let cardToAdd = $state<'' | (typeof cardIds)[number]>('');
  const allCards = cardIds;
  let cards = $derived(config.modes[mode] ?? []);
  let choices = $derived(allCards.filter((id) => !cards.includes(id)));
  function setDuration(id: (typeof cardIds)[number], value: string) {
    const entry = config.cards[id] ?? {};
    if (value === '') delete entry.durationSec;
    else entry.durationSec = Number(value) as 3 | 5 | 10 | 15;
    config.cards[id] = entry;
  }
  function setDisplay(id: (typeof cardIds)[number], value: string) {
    const entry = config.cards[id] ?? {};
    if (value === '') delete entry.display;
    else entry.display = value as 'price' | 'change';
    config.cards[id] = entry;
  }
  function move(index: number, direction: number) {
    const next = index + direction;
    if (next < 0 || next >= cards.length) return;
    const item = cards.splice(index, 1)[0];
    cards.splice(next, 0, item);
  }
  function add() {
    if (cardToAdd && cards.length < 16 && !cards.includes(cardToAdd)) {
      cards.push(cardToAdd);
      cardToAdd = '';
    }
  }
</script>

<svelte:head><title>Pixovue | Cards</title></svelte:head>
<div class="wrap">
  <a href={resolve('/')}>← 概要</a>
  <h1>カード設定</h1>
  <p>Revision {data.config.revision} · 60秒ごとの端末更新</p>
  <form
    method="POST"
    action="?/save"
    use:enhance={({ formData }) => {
      formData.set('config', JSON.stringify($state.snapshot(config)));
      formData.set('expectedRevision', String(data.config.revision));
    }}
  >
    <fieldset disabled={!ready}>
      <input
        type="hidden"
        name="expectedRevision"
        value={data.config.revision}
      />
      <input type="hidden" name="config" value={JSON.stringify(config)} />
      <label
        >モード <select bind:value={mode}
          >{#each modes as item (item)}<option value={item}>{item}</option
            >{/each}</select
        ></label
      >
      <label
        >起動時モード <select bind:value={config.defaultMode}
          >{#each modes as item (item)}<option value={item}>{item}</option
            >{/each}</select
        ></label
      >
      <p>{cards.length} / 16</p>
      <div class="cards">
        {#each cards as id, index (id)}
          <div class="card">
            <span>{index + 1}</span><b>{id}</b>
            <select
              aria-label={id + ' 表示時間'}
              value={config.cards[id]?.durationSec ?? ''}
              onchange={(event) => setDuration(id, event.currentTarget.value)}
            >
              <option value="">既定</option
              >{#each [3, 5, 10, 15] as seconds (seconds)}<option
                  value={seconds}>{seconds}秒</option
                >{/each}
            </select>
            {#if id.startsWith('index.') || id.startsWith('fx.')}
              <select
                aria-label={id + ' 表示方式'}
                value={config.cards[id]?.display ?? ''}
                onchange={(event) => setDisplay(id, event.currentTarget.value)}
              >
                <option value="">既定</option><option value="price"
                  >現在値</option
                ><option value="change">変化率</option>
              </select>
            {/if}
            <button
              type="button"
              onclick={() => move(index, -1)}
              disabled={index === 0}
              aria-label={id + ' を上へ'}>↑</button
            >
            <button
              type="button"
              onclick={() => move(index, 1)}
              disabled={index === cards.length - 1}
              aria-label={id + ' を下へ'}>↓</button
            >
            <button type="button" onclick={() => cards.splice(index, 1)}
              >削除</button
            >
          </div>
        {/each}
      </div>
      <div class="card">
        <select bind:value={cardToAdd} aria-label="追加するカード"
          ><option value="">カードを選ぶ</option
          >{#each choices as id (id)}<option value={id}>{id}</option
            >{/each}</select
        ><button
          type="button"
          onclick={add}
          disabled={!cardToAdd || cards.length >= 16}>追加</button
        >
      </div>
      <label
        >表示時間 <select
          aria-label="既定表示時間"
          bind:value={config.display.durationSec}
          >{#each [3, 5, 10, 15] as const as seconds (seconds)}<option
              value={seconds}>{seconds} 秒</option
            >{/each}</select
        ></label
      >
      {#if form?.message}<p role="alert">{form.message}</p>{/if}
      {#if form?.saved}<p>保存しました</p>{/if}
      <button>保存</button>
    </fieldset>
  </form>
</div>

<style>
  :global(body) {
    margin: 0;
    background: #0c1015;
    color: #eef2f6;
    font: 15px system-ui;
  }
  .wrap {
    max-width: 800px;
    margin: auto;
    padding: 38px 24px;
  }
  a {
    color: #8b9aa7;
  }
  h1 {
    margin: 24px 0 2px;
  }
  .wrap > p {
    color: #8996a2;
  }
  form {
    background: #111820;
    border: 1px solid #202b35;
    border-radius: 12px;
    padding: 22px;
    display: grid;
    gap: 18px;
  }
  fieldset {
    display: grid;
    gap: 18px;
    padding: 0;
    border: 0;
    min-width: 0;
  }
  label {
    display: flex;
    justify-content: space-between;
    align-items: center;
    gap: 12px;
  }
  .cards {
    display: grid;
    gap: 7px;
  }
  .card {
    display: flex;
    align-items: center;
    gap: 8px;
    padding: 8px;
    background: #17212a;
    border-radius: 8px;
    flex-wrap: wrap;
  }
  .card b {
    flex: 1;
    overflow-wrap: anywhere;
  }
  button,
  select {
    background: #1a2530;
    border: 1px solid #354451;
    color: inherit;
    border-radius: 6px;
    padding: 8px 10px;
  }
  button:disabled {
    opacity: 0.45;
  }
  button:focus-visible {
    outline: 2px solid #26b9d1;
  }
</style>
