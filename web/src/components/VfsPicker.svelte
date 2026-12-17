<script lang="ts">
  import { createEventDispatcher } from 'svelte';
  import { api } from '../api';

  /** Chosen host folder; empty for a temporary file system. */
  export let value = '';
  const dispatch = createEventDispatcher<{ pick: string }>();
  let open = false;
  let path = '';
  let parent = '';
  let folders: string[] = [];
  let usable = false;
  let error = '';

  type Listing = { path: string; parent: string; folders: string[]; usable: boolean };

  /** Show the folders inside a host folder; an empty path means the home folder. */
  async function browse(target: string) {
    try {
      const listing = await api<Listing>('folders?path=' + encodeURIComponent(target));
      ({ path, parent, folders, usable } = listing);
      error = '';
      open = true;
    } catch (reason) {
      error = String(reason);
    }
  }

  /** Take the folder being shown. */
  function choose() {
    dispatch('pick', path);
    open = false;
  }
</script>

<div class="vfs">
  <span>Virtual file system</span>
  <div class="row">
    <span class="chosen" title={value}>{value || 'Temporary, empty on every load'}</span>
    <button type="button" on:click={() => (open ? (open = false) : browse(value))}>
      {open ? 'Close' : 'Choose folder'}
    </button>
    {#if value}<button type="button" on:click={() => dispatch('pick', '')}>
        Use temporary
      </button>{/if}
  </div>
  {#if open}
    <div class="browser">
      <div class="row">
        <button type="button" disabled={parent === path} on:click={() => browse(parent)}>Up</button>
        <span class="chosen" title={path}>{path}</span>
        <button type="button" disabled={!usable} on:click={choose}>Use this folder</button>
      </div>
      <ul>
        {#each folders as folder (folder)}
          <li>
            <button type="button" on:click={() => browse(path.replace(/\/$/, '') + '/' + folder)}>
              {folder}
            </button>
          </li>
        {:else}
          <li class="hint">No folders here.</li>
        {/each}
      </ul>
      {#if !usable}<p class="hint">A file system folder has a <code>C</code> folder inside.</p>{/if}
    </div>
  {/if}
  {#if error}<p class="hint" role="alert">{error}</p>{/if}
</div>

<style>
  .vfs {
    display: flex;
    flex-direction: column;
    gap: 4px;
    color: var(--text-light);
    font-size: var(--small);
  }
  .row {
    display: flex;
    align-items: center;
    gap: 6px;
  }
  .chosen {
    flex: 1;
    min-width: 0;
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
    font-family: var(--mono);
  }
  .row button {
    padding: 3px 8px;
    white-space: nowrap;
  }
  .browser {
    border: 1px solid var(--line);
    border-radius: var(--radius);
    padding: 6px;
  }
  ul {
    list-style: none;
    margin: 6px 0 0;
    padding: 0;
    max-height: 180px;
    overflow: auto;
    font-family: var(--mono);
  }
  li button {
    width: 100%;
    text-align: left;
    border: 0;
    background: none;
    padding: 2px 6px;
  }
  li button:hover {
    background: var(--hover);
  }
  .hint {
    color: var(--muted);
    margin: 4px 0 0;
  }
</style>
