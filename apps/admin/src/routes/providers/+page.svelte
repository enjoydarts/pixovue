<script lang="ts">
  import { resolve } from '$app/paths';
  import { enhance } from '$app/forms';
  let { data, form } = $props();
</script>

<svelte:head><title>Pixovue | Providers</title></svelte:head>
<div class="wrap">
  <a href={resolve('/')}>← Overview</a>
  <h1>Data providers</h1>
  <p>Only configured fixture sources are active by default.</p>
  <section class="location">
    <h2>位置情報</h2>
    <p>Vistink は接続待ちです。座標を手動設定して端末に使えます。</p>
    <form method="POST" action="?/saveLocation" use:enhance>
      <input
        type="hidden"
        name="expectedRevision"
        value={data.config.revision}
      /><label
        >緯度 <input
          name="lat"
          type="number"
          min="-90"
          max="90"
          step="any"
          value={data.config.location.fallback?.lat ?? 35.6762}
          required
        /></label
      ><label
        >経度 <input
          name="lon"
          type="number"
          min="-180"
          max="180"
          step="any"
          value={data.config.location.fallback?.lon ?? 139.6503}
          required
        /></label
      ><label
        >場所名 <input
          name="label"
          maxlength="80"
          value={data.config.location.fallback?.label ?? 'Tokyo'}
          required
        /></label
      ><label
        ><input
          type="checkbox"
          name="override"
          checked={data.config.location.override}
        /> 手動位置を優先する</label
      ><button>位置を保存</button>
    </form>
    {#if form?.locationSaved}<p role="status">位置を保存しました</p>{/if}
  </section>
  {#each data.providers ?? [] as provider (provider.id)}<article>
      <div>
        <b>{provider.id}</b>
        <p>
          Interval {provider.intervalSec ?? '—'} seconds · Failures {provider.failCount ??
            0}
        </p>
      </div>
      <form method="POST" action="?/save" use:enhance>
        <input type="hidden" name="id" value={provider.id} /><label
          ><input type="checkbox" name="enabled" checked={provider.enabled} /> 有効</label
        ><label
          >間隔 秒 <input
            type="number"
            name="intervalSec"
            min="60"
            value={provider.intervalSec ?? 60}
          /></label
        ><label
          >日次上限 <input
            type="number"
            name="dailyQuota"
            min="1"
            value={provider.dailyQuota ?? 100}
          /></label
        ><button>保存</button>
      </form>
      <form method="POST" action="?/test" use:enhance>
        <input type="hidden" name="id" value={provider.id} /><button
          >Test</button
        >
      </form>
      <form method="POST" action="?/refresh" use:enhance>
        <input type="hidden" name="id" value={provider.id} /><button
          >Refresh</button
        >
      </form>
    </article>{/each}{#if form?.message}<p role="alert">
      {form.message}
    </p>{/if}{#if form?.result}<p>
      Test result: {form.result.ok ? 'passed' : 'not available'}
      {form.result.fixture ? '(fixture)' : ''}
    </p>{/if}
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
  article {
    display: flex;
    align-items: center;
    gap: 18px;
    padding: 17px;
    margin: 8px 0;
    background: #111820;
    border: 1px solid #26313b;
    border-radius: 9px;
  }
  label {
    display: flex;
    align-items: center;
    gap: 5px;
    font-size: 12px;
  }
  label input[type='number'] {
    width: 72px;
    background: #0c1015;
    color: #eef2f6;
    border: 1px solid #34414c;
    border-radius: 6px;
    padding: 6px;
  }
  .location {
    margin: 20px 0;
    padding: 18px;
    background: #111820;
    border: 1px solid #26313b;
    border-radius: 9px;
  }
  .location form {
    display: flex;
    flex-wrap: wrap;
    gap: 12px;
    align-items: end;
  }
  .location label {
    display: grid;
    gap: 5px;
    font-size: 12px;
  }
  .location input {
    background: #0c1015;
    color: #eef2f6;
    border: 1px solid #34414c;
    border-radius: 6px;
    padding: 7px;
  }
  article div {
    flex: 1;
  }
  button {
    background: #19232c;
    color: #eef2f6;
    border: 1px solid #34414c;
    border-radius: 7px;
    padding: 8px 13px;
  }
</style>
