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
