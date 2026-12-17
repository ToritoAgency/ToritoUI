<script lang="ts">
  import { api } from '../api';
  import { state } from '../stores';

  /** Address to show first; a new value scrolls the view there. */
  export let origin = '';
  const columns = Array.from({ length: 16 }, (_, i) => i);
  let address = '';
  let start = 0n;
  let bytes: string[] = [];
  let editing = -1;
  let input = '';
  let error = '';
  let shown = '';

  const hex = (value: bigint) => '0x' + value.toString(16).toUpperCase().padStart(12, '0');
  const ascii = (byte: string) => {
    const code = parseInt(byte, 16);
    return code >= 32 && code <= 126 ? String.fromCharCode(code) : '.';
  };

  /** Send a debugger request. */
  function send(body: object) {
    return api<{ memory?: string }>('debugger', { method: 'POST', body: JSON.stringify(body) });
  }

  /** Read a page starting at an address, or as much of it as is mapped. */
  async function read(from: bigint) {
    start = from;
    address = '0x' + from.toString(16);
    for (let size = 256; size >= 16; size /= 2) {
      try {
        const result = await send({ action: 'memory', address: from.toString(16), size });
        bytes = result.memory?.match(/.{1,2}/g) ?? [];
        if (bytes.length) {
          error = '';
          return;
        }
      } catch (reason) {
        error = String(reason);
        return;
      }
    }
    error = 'Nothing is mapped there.';
  }

  /** Read the address typed by the user. */
  function go() {
    try {
      void read(BigInt('0x' + address.replace(/^0x/i, '')));
    } catch {
      error = 'Enter a hexadecimal address.';
    }
  }

  /** Store the edited byte and read the page again. */
  async function save() {
    const value = input.padStart(2, '0');
    const at = start + BigInt(editing);
    editing = -1;
    if (!/^[0-9a-f]{2}$/i.test(value)) return;
    try {
      await send({ action: 'write-memory', address: at.toString(16), bytes: value });
      await read(start);
    } catch (reason) {
      error = String(reason);
    }
  }

  $: if (origin && origin !== shown) {
    shown = origin;
    void read(BigInt(origin) & ~0xfn);
  }
  // A new program leaves nothing from the previous one on screen.
  $: if (!origin) {
    shown = '';
    bytes = [];
    error = '';
    address = '';
  }
</script>

<div class="memory">
  <form class="bar" on:submit|preventDefault={go}>
    <input bind:value={address} placeholder="Address" aria-label="Memory address" />
    <button>Go</button>
    <button
      type="button"
      title="Previous page"
      disabled={!bytes.length}
      on:click={() => read(start - 256n)}
    >
      ▲
    </button>
    <button
      type="button"
      title="Next page"
      disabled={!bytes.length}
      on:click={() => read(start + 256n)}
    >
      ▼
    </button>
  </form>
  {#if error}<p role="alert">{error}</p>{/if}
  {#if bytes.length}
    <div class="scroll">
      <table>
        <thead>
          <tr>
            <th class="address">Address</th>
            {#each columns as column}<th class:gap={column === 8}>
                {column.toString(16).toUpperCase()}
              </th>{/each}
            <th class="text">ASCII</th>
          </tr>
        </thead>
        <tbody>
          {#each Array.from({ length: Math.ceil(bytes.length / 16) }, (_, i) => i) as row}
            <tr>
              <td class="address">{hex(start + BigInt(row * 16))}</td>
              {#each columns as column}
                {@const index = row * 16 + column}
                <td
                  class:gap={column === 8}
                  class:zero={bytes[index] === '00'}
                  title={$state === 'paused' ? 'Double-click to edit' : ''}
                  on:dblclick={() => {
                    if ($state !== 'paused') return;
                    editing = index;
                    input = bytes[index];
                  }}
                >
                  {#if editing === index}
                    <!-- svelte-ignore a11y_autofocus -->
                    <input
                      class="byte"
                      aria-label="Byte value"
                      maxlength="2"
                      autofocus
                      bind:value={input}
                      on:blur={() => (editing = -1)}
                      on:keydown={(e) => {
                        if (e.key === 'Enter') void save();
                        if (e.key === 'Escape') editing = -1;
                      }}
                    />
                  {:else}{bytes[index]?.toUpperCase() ?? ''}{/if}
                </td>
              {/each}
              <td class="text">
                {bytes
                  .slice(row * 16, row * 16 + 16)
                  .map(ascii)
                  .join('')}
              </td>
            </tr>
          {/each}
        </tbody>
      </table>
    </div>
  {:else}
    <p>Load a program, then enter an address.</p>
  {/if}
</div>

<style>
  .memory {
    height: 100%;
    display: flex;
    flex-direction: column;
    min-height: 0;
  }
  .bar {
    display: flex;
    gap: 4px;
    padding: 6px 8px;
  }
  .bar input {
    width: 20ch;
  }
  p {
    margin: 6px 10px;
    color: var(--muted);
  }
  .scroll {
    flex: 1;
    overflow: auto;
  }
  table {
    border-collapse: collapse;
    font: var(--small) var(--mono);
    white-space: nowrap;
  }
  th {
    color: var(--faint);
    font-weight: normal;
    position: sticky;
    top: 0;
    background: var(--panel);
  }
  th,
  td {
    padding: 2px 4px;
    text-align: center;
    min-width: 3ch;
    border: 0;
  }
  .address {
    color: var(--muted);
    text-align: left;
    padding: 2px 14px 2px 10px;
  }
  .gap {
    padding-left: 14px;
  }
  .zero {
    color: var(--faint);
  }
  .text {
    padding-left: 16px;
    text-align: left;
    white-space: pre;
  }
  tbody tr:hover {
    background: var(--hover);
  }
  .byte {
    width: 3ch;
    padding: 0;
    text-align: center;
  }
</style>
