<script lang="ts">
  import { api } from '../api';
  import { state } from '../stores';
  export let name: string;
  export let value: string;
  export let changed = false;
  export let refresh: () => void;
  /** Writes a new value; by default the register called `name`. */
  export let apply: (text: string) => Promise<unknown> = (text) =>
    api('debugger', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ action: 'write-register', name, value: text.replace(/^0x/i, '') }),
    });
  let editing = false;
  let input = '';
  let error = '';

  /** Show the field with the current value selected. */
  function edit() {
    input = value;
    error = '';
    editing = true;
  }

  /** Focus a freshly shown field. */
  function select(node: HTMLInputElement) {
    node.focus();
    node.select();
  }

  /** Apply the typed value; the field stays open if it is refused. */
  async function save() {
    try {
      await apply(input.trim());
      editing = false;
      refresh();
    } catch (reason) {
      error = String(reason);
    }
  }
</script>

<div class:changed>
  <span>{name}</span>
  {#if editing}
    <form on:submit|preventDefault={save}>
      <input
        aria-label="Value for {name}"
        class:bad={error}
        title={error}
        bind:value={input}
        use:select
        on:blur={() => (editing = false)}
        on:keydown={(e) => e.key === 'Escape' && (editing = false)}
      />
    </form>
  {:else}
    <button class="value" disabled={$state !== 'paused'} on:dblclick={edit}>{value}</button>
  {/if}
</div>

<style>
  div {
    display: flex;
    justify-content: space-between;
    align-items: center;
    gap: 8px;
    height: 18px;
  }
  span {
    color: var(--muted);
  }
  .changed {
    background: var(--wash);
  }
  .changed span {
    color: var(--text);
  }
  .value {
    border: 0;
    padding: 0;
    background: none;
    color: var(--text);
    font: inherit;
  }
  .value:disabled {
    opacity: 1;
  }
  input {
    width: 20ch;
    height: 18px;
    padding: 0;
    border: 0;
    border-bottom: 1px solid var(--accent);
    border-radius: 0;
    background: none;
    font: inherit;
    text-align: right;
  }
  input.bad {
    border-bottom-color: #ff5c5c;
  }
</style>
