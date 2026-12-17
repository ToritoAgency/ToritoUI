<script lang="ts">
  import { createEventDispatcher } from 'svelte';
  import type { Patch } from '../types';

  export let address: string;
  export let patch: Patch | undefined;
  export let focus: 'return' | 'args';
  export let wide: boolean;
  /** Parameter names of the called API, when known. */
  export let names: string[] = [];
  const dispatch = createEventDispatcher<{
    save: { address: string; return: string | null; args: { index: number; value: string }[] };
    close: void;
  }>();
  const registers = ['RCX', 'RDX', 'R8', 'R9'];
  let result = patch?.return ?? '';
  let args = patch?.args.map((a) => ({ ...a })) ?? [];
  if (focus === 'args' && !args.length) args = [{ index: 0, value: '' }];

  const where = (index: number) => (wide && index < 4 ? registers[index] : 'stack');

  /** Send the filled fields to the server. */
  function save() {
    dispatch('save', {
      address,
      return: result.trim() || null,
      args: args.filter((a) => a.value.trim()),
    });
  }
</script>

<svelte:window on:keydown={(e) => e.key === 'Escape' && dispatch('close')} />
<div class="backdrop">
  <form class="panel" on:submit|preventDefault={save}>
    <div class="panelhead">
      <h2>Patch call at {address}</h2>
    </div>
    <div class="body">
      <p>Values are hexadecimal and apply every time this call runs.</p>
      {#each args as argument, row}
        <div class="row">
          <span>{names[argument.index] ?? 'Argument'}</span>
          <input type="number" min="0" max="15" bind:value={argument.index} aria-label="Index" />
          <span class="where">{where(argument.index)}</span>
          <!-- svelte-ignore a11y_autofocus -->
          <input
            autofocus={focus === 'args' && row === 0}
            bind:value={argument.value}
            placeholder="Value"
            aria-label="Argument value"
          />
          <button type="button" on:click={() => (args = args.filter((_, i) => i !== row))}>
            ✕
          </button>
        </div>
      {/each}
      <button
        type="button"
        class="add"
        on:click={() => (args = [...args, { index: args.length, value: '' }])}
      >
        + Argument
      </button>
      <div class="row">
        <span>Return value</span>
        <!-- svelte-ignore a11y_autofocus -->
        <input
          autofocus={focus === 'return'}
          bind:value={result}
          placeholder="Leave empty to keep the real one"
          aria-label="Return value"
        />
      </div>
    </div>
    <div class="actions">
      <button type="button" on:click={() => dispatch('close')}>Cancel</button>
      <button class="primary">Apply</button>
    </div>
  </form>
</div>

<style>
  .backdrop {
    position: fixed;
    inset: 0;
    background: #0008;
    display: grid;
    place-items: center;
    z-index: 20;
  }
  form {
    width: 420px;
    border-color: var(--line);
  }
  .body {
    padding: 4px 14px 10px;
  }
  p {
    color: var(--muted);
  }
  .row {
    display: flex;
    align-items: center;
    gap: 8px;
    margin: 8px 0;
  }
  .row > span:first-child {
    min-width: 12ch;
    color: var(--muted);
  }
  input[type='number'] {
    width: 7ch;
  }
  .where {
    min-width: 5ch;
    color: var(--faint);
    font: var(--small) var(--mono);
  }
  .add {
    margin-bottom: 8px;
  }
  .actions {
    display: flex;
    justify-content: flex-end;
    gap: 6px;
    padding: 10px 14px;
    border-top: 1px solid var(--line-soft);
  }
</style>
