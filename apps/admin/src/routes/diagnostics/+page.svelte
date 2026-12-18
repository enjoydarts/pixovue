<script lang="ts">
  import { resolve } from '$app/paths';
  let { data } = $props();
</script>

<svelte:head><title>Pixovue | Diagnostics</title></svelte:head>
<div class="wrap">
  <a href={resolve('/')}>← Overview</a>
  <h1>Source diagnostics</h1>
  <p>Recent provider runs and stored metric snapshots.</p>
  <section>
    <h2>Provider runs</h2>
    {#each data.runs as run (run.id)}<article>
        <b>{run.providerId}</b><span>{run.outcome}</span><small
          >{run.startedAt} · calls {run.calls} · rows read {run.rowsRead}</small
        >{#if run.errorCode}<em>{run.errorCode}</em>{/if}
      </article>{:else}<p>No provider runs recorded.</p>{/each}
  </section>
  <section>
    <h2>Latest metrics</h2>
    {#each data.metrics as metric (metric.id)}<article>
        <b>{metric.id}</b><small>{metric.fetchedAt}</small>
        <pre>{metric.json}</pre>
      </article>{:else}<p>No metrics stored.</p>{/each}
  </section>
</div>

<style>
  :global(body) {
    margin: 0;
    background: #0c1015;
    color: #eef2f6;
    font: 15px system-ui;
  }
  .wrap {
    max-width: 900px;
    margin: auto;
    padding: 36px 24px;
  }
  a {
    color: #9aa8b5;
  }
  h1 {
    margin: 24px 0 4px;
  }
  p,
  small {
    color: #8e9aa5;
  }
  section {
    background: #111820;
    border: 1px solid #26313b;
    border-radius: 10px;
    padding: 20px;
    margin: 15px 0;
  }
  article {
    display: grid;
    grid-template-columns: 1fr auto;
    gap: 6px;
    padding: 13px 0;
    border-top: 1px solid #28323b;
  }
  small,
  pre,
  em {
    grid-column: 1/-1;
    color: #8795a1;
    font-size: 12px;
    overflow-wrap: anywhere;
  }
  pre {
    white-space: pre-wrap;
    margin: 5px 0;
  }
</style>
