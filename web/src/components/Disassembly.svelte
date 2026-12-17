<script lang="ts">
  import { createEventDispatcher } from 'svelte';
  import type { Instruction, Patch } from '../types';

  export let instructions: Instruction[] = [];
  export let current = '';
  /** Return address whose call should be marked. */
  export let returnTo = '';
  export let breakpoints: string[] = [];
  export let patches: Patch[] = [];
  export let message = '';
  const dispatch = createEventDispatcher<{
    menu: { instruction: Instruction; x: number; y: number };
    toggle: string;
    follow: string;
  }>();

  /** Lowercase an address and drop leading zeros so values compare equal. */
  const same = (value: string) => (value ? '0x' + BigInt(value).toString(16) : '');
  const target = (instruction: Instruction) =>
    /^(call|j)/.test(instruction.mnemonic) && /^0x[0-9a-f]+$/.test(instruction.operands)
      ? instruction.operands
      : '';

  $: marked = returnTo
    ? instructions[instructions.findIndex((i) => i.address === same(returnTo)) - 1]?.address
    : undefined;

  /** Keep the marked call in view. */
  function reveal(node: HTMLElement, wanted: boolean) {
    if (wanted) node.scrollIntoView({ block: 'center' });
  }

  /** Describe the patch on an instruction. */
  function label(patch: Patch) {
    const args = patch.args.map((a) => `arg${a.index}=${a.value}`);
    return [...args, ...(patch.return === null ? [] : [`returns ${patch.return}`])].join(', ');
  }

  /** Open the context menu for an instruction. */
  function menu(event: MouseEvent, instruction: Instruction) {
    event.preventDefault();
    dispatch('menu', { instruction, x: event.clientX, y: event.clientY });
  }
</script>

<div class="scroll">
  {#if message}
    <p>{message}</p>
  {:else}
    <table>
      <tbody>
        {#each instructions as instruction (instruction.address)}
          {@const patch = patches.find((p) => p.address === instruction.address)}
          <tr
            class:current={instruction.address === same(current)}
            class:call={instruction.mnemonic === 'call'}
            class:marked={instruction.address === marked}
            use:reveal={instruction.address === marked}
            on:contextmenu={(e) => menu(e, instruction)}
          >
            <td class="gutter">
              <button
                aria-label="Toggle breakpoint at {instruction.address}"
                class:set={breakpoints.includes(instruction.address)}
                on:click={() => dispatch('toggle', instruction.address)}
              >
                ●
              </button>
            </td>
            <td class="address">{instruction.address}</td>
            <td class="bytes">{instruction.bytes}</td>
            <td class="mnemonic">{instruction.mnemonic}</td>
            <td
              class:link={target(instruction)}
              on:dblclick={() => target(instruction) && dispatch('follow', target(instruction))}
            >
              {instruction.operands}
              {#if instruction.comment}<span class="comment">; {instruction.comment}</span>{/if}
              {#if patch}<span class="patch">{label(patch)}</span>{/if}
            </td>
          </tr>
        {/each}
      </tbody>
    </table>
  {/if}
</div>

<style>
  .scroll {
    flex: 1;
    overflow: auto;
    min-height: 0;
    font: var(--small) var(--mono);
  }
  p {
    margin: 12px;
    font-family: var(--sans);
    color: var(--muted);
  }
  table {
    border-collapse: collapse;
    width: 100%;
    white-space: nowrap;
  }
  td {
    padding: 1px 8px;
    line-height: 18px;
  }
  tr:hover {
    background: var(--hover);
  }
  tr.current {
    background: var(--wash);
    box-shadow: inset 2px 0 var(--accent);
  }
  tr.marked {
    background: var(--wash);
    box-shadow: inset 2px 0 var(--muted);
  }
  .gutter {
    width: 26px;
    padding: 0 4px 0 8px;
  }
  .gutter button {
    border: 0;
    padding: 0 3px;
    background: none;
    opacity: 0;
    color: var(--text);
  }
  tr:hover .gutter button {
    opacity: 0.3;
  }
  .gutter button.set {
    opacity: 1;
  }
  .address {
    color: var(--muted);
    width: 1%;
  }
  .bytes {
    color: var(--faint);
    max-width: 16ch;
    overflow: hidden;
    text-overflow: ellipsis;
    width: 1%;
  }
  .mnemonic {
    width: 1%;
    color: var(--text-light);
  }
  .call .mnemonic {
    color: var(--text);
    font-weight: bold;
  }
  .link {
    cursor: pointer;
    text-decoration: underline dotted var(--faint);
  }
  .comment {
    margin-left: 24px;
    color: var(--muted);
    display: inline-block;
    text-decoration: none;
  }
  .patch {
    margin-left: 12px;
    padding: 0 6px;
    border: 1px solid var(--line);
    border-radius: 3px;
    color: var(--text);
  }
</style>
