<script lang="ts">
  import { breakpoint, breakpoints, inspect, patch, patches, show, view } from '../debugger';
  import { inventory, state } from '../stores';
  import ArtifactsPanel from './ArtifactsPanel.svelte';

  const tabs = ['breaks', 'patches', 'artifacts', 'handles', 'modules', 'snapshots'];
  let tab = 'breaks';
  let kind = 'api';
  let value = '';

  /** Add the breakpoint typed in the form. */
  async function add() {
    await breakpoint('add', kind, value);
    value = '';
  }

  $: modules = $view?.modules ?? $inventory.modules;
</script>

<section class="panel">
  <nav class="tabs">
    {#each tabs as name}
      <button class:selected={tab === name} on:click={() => (tab = name)}>{name}</button>
    {/each}
  </nav>
  <div class="body">
    {#if tab === 'artifacts'}
      <ArtifactsPanel />
    {:else if tab === 'breaks'}
      <form on:submit|preventDefault={add}>
        <select bind:value={kind} aria-label="Breakpoint type">
          <option value="api">API</option>
          <option value="code">Address</option>
          <option value="tls">TLS callback</option>
          <option value="any-api">Any API call</option>
        </select>
        {#if kind === 'api' || kind === 'code'}
          <input
            bind:value
            aria-label="Breakpoint value"
            placeholder={kind === 'api' ? 'module!function' : 'Address'}
          />
        {/if}
        <button>Add</button>
      </form>
      {#each [...$breakpoints.api, ...$breakpoints.code] as entry}
        <div class="resource row">
          <span>{entry}</span>
          <button
            aria-label="Remove {entry}"
            on:click={() => breakpoint('remove', entry.includes('!') ? 'api' : 'code', entry)}
          >
            ✕
          </button>
        </div>
      {/each}
      {#if $breakpoints.tls}
        <div class="resource row">
          <span>TLS callbacks</span>
          <button aria-label="Remove" on:click={() => breakpoint('remove', 'tls')}>✕</button>
        </div>
      {/if}
      {#if $breakpoints.anyApi}
        <div class="resource row">
          <span>Any API call</span>
          <button aria-label="Remove" on:click={() => breakpoint('remove', 'any-api')}>✕</button>
        </div>
      {/if}
    {:else if tab === 'patches'}
      {#each $patches as entry}
        <div class="resource row">
          <button on:click={() => show(entry.address)}>{entry.address}</button>
          <span>
            {entry.args.map((a) => `arg${a.index}=${a.value}`).join(' ')}
            {entry.return === null ? '' : `returns ${entry.return}`}
          </span>
          <button
            aria-label="Remove patch"
            on:click={() => patch({ action: 'remove', address: entry.address })}
          >
            ✕
          </button>
        </div>
      {:else}
        <p>No patches. Right-click a call in the execution window.</p>
      {/each}
    {:else if tab === 'handles'}
      {#each $inventory.handles as handle}
        <div class="resource">
          {handle.name || '(unnamed)'}
          <span>{handle.type} · 0x{handle.handle.toString(16)}</span>
        </div>
      {:else}
        <p>Handles are listed when the program finishes.</p>
      {/each}
      {#each $inventory.files as file}
        <div class="resource">{file}<span>loaded file</span></div>
      {/each}
    {:else if tab === 'modules'}
      {#each modules as module}
        <button class="resource link" on:click={() => show('0x' + module.base.toString(16))}>
          {module.name}
          <span>0x{module.base.toString(16)} · {module.size.toLocaleString()} bytes</span>
        </button>
      {:else}
        <p>No modules yet.</p>
      {/each}
    {:else}
      <form>
        <button type="button" disabled={$state !== 'paused'} on:click={() => inspect('capture')}>
          Capture snapshot
        </button>
      </form>
      {#each $view?.snapshots ?? [] as id}
        <div class="resource row">
          <span>Snapshot {id}</span>
          <button on:click={() => inspect('restore', { id })}>Restore</button>
          <button on:click={() => inspect('delete', { id })}>Delete</button>
        </div>
      {:else}
        <p>Pause the program to take a snapshot.</p>
      {/each}
    {/if}
  </div>
</section>

<style>
  section {
    height: 100%;
    display: flex;
    flex-direction: column;
    min-height: 0;
  }
  .body {
    flex: 1;
    min-height: 0;
    overflow: auto;
  }
  form {
    display: flex;
    flex-wrap: wrap;
    gap: 4px;
    padding: 8px 10px;
  }
  .row {
    display: flex;
    align-items: center;
    gap: 8px;
  }
  .row span {
    display: inline;
    flex: 1;
    color: var(--text);
  }
  .row button {
    padding: 1px 7px;
  }
  .link {
    display: block;
    width: 100%;
    border: 0;
    border-bottom: 1px solid var(--line-soft);
    border-radius: 0;
    text-align: left;
    color: var(--text);
  }
  p {
    margin: 10px;
    color: var(--muted);
  }
</style>
