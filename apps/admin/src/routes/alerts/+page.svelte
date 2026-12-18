<script lang="ts">
  import { onMount, untrack } from 'svelte';
  import { resolve } from '$app/paths';
  import { enhance } from '$app/forms';
  let { data, form } = $props();
  let config = $state(untrack(() => structuredClone(data.config)));
  let ready = $state(false);
  onMount(() => {
    ready = true;
  });
  let dailyUsd = $state(
    untrack(() => (data.config.budgets.siftoDailyMicros ?? 0) / 1_000_000),
  );
  let monthlyUsd = $state(
    untrack(() => (data.config.budgets.siftoMonthlyMicros ?? 0) / 1_000_000),
  );
  let cfUsd = $state(
    untrack(
      () => (data.config.budgets.cloudflareMonthlyMicros ?? 0) / 1_000_000,
    ),
  );
  $effect(() => {
    config = structuredClone(data.config);
    dailyUsd = (data.config.budgets.siftoDailyMicros ?? 0) / 1_000_000;
    monthlyUsd = (data.config.budgets.siftoMonthlyMicros ?? 0) / 1_000_000;
    cfUsd = (data.config.budgets.cloudflareMonthlyMicros ?? 0) / 1_000_000;
  });
  let serialized = $derived(
    (() => {
      const next = $state.snapshot(config);
      next.budgets = {
        ...next.budgets,
        cloudflareMonthlyMicros: cfUsd ? Math.round(cfUsd * 1_000_000) : null,
        siftoDailyMicros: dailyUsd ? Math.round(dailyUsd * 1_000_000) : null,
        siftoMonthlyMicros: monthlyUsd
          ? Math.round(monthlyUsd * 1_000_000)
          : null,
      };
      return JSON.stringify(next);
    })(),
  );
</script>

<svelte:head><title>Pixovue | Alerts</title></svelte:head>
<div class="wrap">
  <a href={resolve('/')}>← 概要</a>
  <h1>通知設定</h1>
  <p>初期状態では通知音は無効です。端末向けテスト通知には TEST が付きます。</p>
  <section>
    <form
      method="POST"
      action="?/save"
      use:enhance={({ formData }) => {
        formData.set('config', serialized);
        formData.set('expectedRevision', String(data.config.revision));
      }}
    >
      <fieldset disabled={!ready}>
        <input
          type="hidden"
          name="expectedRevision"
          value={config.revision}
        /><input type="hidden" name="config" value={serialized} /><label
          ><input type="checkbox" bind:checked={config.alerts.enabled} /> 通知を有効にする</label
        ><label
          ><input type="checkbox" bind:checked={config.alerts.marketEnabled} /> 市場急変を通知</label
        ><label
          ><input type="checkbox" bind:checked={config.alerts.macroEnabled} /> 経済指標を通知</label
        ><label
          ><input type="checkbox" bind:checked={config.alerts.warningEnabled} /> 気象警報を通知</label
        ><label
          >CO₂ 注意値 <input
            type="number"
            bind:value={config.alerts.co2WarnPpm}
          /> ppm</label
        ><label
          >CO₂ 強調値 <input
            type="number"
            bind:value={config.alerts.co2CriticalPpm}
          /> ppm</label
        ><label
          >日次 Sifto 予算 <input
            type="number"
            min="0"
            step="0.01"
            bind:value={dailyUsd}
          /> USD</label
        ><label
          >月次 Sifto 予算 <input
            type="number"
            min="0"
            step="0.01"
            bind:value={monthlyUsd}
          /> USD</label
        ><label
          >月次 Cloudflare 予算 <input
            type="number"
            min="0"
            step="0.01"
            bind:value={cfUsd}
          /> USD</label
        ><button>設定を保存</button>
      </fieldset>
    </form>
    <form method="POST" action="?/test" use:enhance>
      <button>TEST 通知を送信</button>
    </form>
    {#if form?.saved}<p>保存しました</p>{/if}{#if form?.message}<p role="alert">
        {form.message}
      </p>{/if}{#if form?.test}<p>テスト通知を作成しました</p>{/if}
    <h2>通知履歴</h2>
    {#each data.alerts as alert (alert.id)}<article>
        {alert.severity} · {alert.metricId} · {alert.createdAt}
      </article>{:else}<p>通知履歴はありません</p>{/each}
  </section>
</div>

<style>
  :global(body) {
    background: #0c1015;
    color: #eef2f6;
    font: 15px system-ui;
  }
  .wrap {
    max-width: 850px;
    margin: auto;
    padding: 36px 24px;
  }
  a {
    color: #9aa8b5;
  }
  h1 {
    margin: 25px 0 3px;
  }
  p {
    color: #8e9aa5;
  }
  section {
    background: #111820;
    border: 1px solid #26313b;
    border-radius: 10px;
    padding: 22px;
  }
  fieldset {
    border: 0;
    padding: 0;
    min-width: 0;
  }
  label {
    display: flex;
    gap: 12px;
    align-items: center;
    margin: 18px 0;
  }
  button,
  input {
    background: #19232c;
    color: #eef2f6;
    border: 1px solid #34414c;
    border-radius: 7px;
    padding: 9px 12px;
  }
  form {
    display: inline-block;
    margin: 8px 10px 8px 0;
  }
  article {
    padding: 12px;
    border-top: 1px solid #28323b;
  }
</style>
