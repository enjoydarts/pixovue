<script lang="ts">
  import { resolve } from '$app/paths';
  import { enhance } from '$app/forms';
  let { data, form } = $props();
  let name = $state('Living room');
</script>

<svelte:head><title>Pixovue | Devices</title></svelte:head>
<div class="wrap">
  <a class="back" href={resolve('/')}>← Overview</a>
  <header>
    <div>
      <span>PIXOVUE / DEVICES</span>
      <h1>Devices</h1>
      <p>Device tokens are shown once when created.</p>
    </div>
  </header>
  <section>
    <h2>Registered devices</h2>
    {#each data.devices ?? [] as device (device.id)}<article>
        <div>
          <b>{device.name}</b>
          <p>{device.id} · {device.enabled ? 'Enabled' : 'Revoked'}</p>
          <small>Last seen {device.lastSeenAt ?? 'Never'}</small>
        </div>
        <form method="POST" action="?/rotate" use:enhance>
          <input type="hidden" name="id" value={device.id} /><button
            >トークン再発行</button
          >
        </form>
        <form method="POST" action="?/revoke" use:enhance>
          <input type="hidden" name="id" value={device.id} /><button
            >Revoke</button
          >
        </form>
      </article>{/each}
    <form method="POST" action="?/register" use:enhance>
      <label
        >Device name <input
          name="name"
          bind:value={name}
          required
          maxlength="48"
        /></label
      ><button>Register device</button>
    </form>
    {#if form?.rotated?.token}<p>新しい端末トークン</p>
      <code>{form.rotated.token}</code>{/if}
    {#if form?.device?.token}<p>
        Copy this token now. It will not be shown again.
      </p>
      <code>{form.device.token}</code>{/if}{#if form?.message}<p role="alert">
        {form.message}
      </p>{/if}
  </section>
</div>

<style>
  :global(body) {
    margin: 0;
    background: #0c1015;
    color: #eef2f6;
    font:
      15px/1.5 system-ui,
      sans-serif;
  }
  .wrap {
    max-width: 900px;
    margin: auto;
    padding: 38px 26px;
  }
  .back {
    color: #83919d;
  }
  header {
    margin: 25px 0 28px;
  }
  header span,
  small {
    font: 12px ui-monospace;
    color: #8797a5;
  }
  h1 {
    font-size: 32px;
    margin: 8px 0 2px;
  }
  p {
    color: #9aa8b5;
    margin: 6px 0;
  }
  section {
    background: #111820;
    border: 1px solid #26313b;
    border-radius: 12px;
    padding: 22px;
  }
  article {
    display: flex;
    align-items: center;
    gap: 15px;
    justify-content: space-between;
    border-bottom: 1px solid #26313b;
    padding: 15px 0;
  }
  button,
  input {
    background: #151d26;
    color: #eaf0f5;
    border: 1px solid #354451;
    border-radius: 7px;
    padding: 9px 12px;
    font: inherit;
  }
  button {
    cursor: pointer;
  }
  form {
    margin-top: 15px;
  }
  code {
    display: block;
    overflow-wrap: anywhere;
    padding: 12px;
    background: #080a0c;
  }
  @media (max-width: 560px) {
    .wrap {
      padding: 24px 15px;
    }
    article {
      flex-wrap: wrap;
    }
  }
</style>
