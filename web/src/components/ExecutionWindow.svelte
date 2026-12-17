<script lang="ts">
  import {
    back,
    breakpoints,
    force,
    listing,
    patch,
    patches,
    returnTo,
    show,
    toggleBreakpoint,
    trail,
    view,
  } from '../debugger';
  import { ending, state } from '../stores';
  import type { Instruction } from '../types';
  import Disassembly from './Disassembly.svelte';
  import PatchDialog from './PatchDialog.svelte';

  let goto = '';
  let menu: { instruction: Instruction; x: number; y: number } | null = null;
  let dialog: { address: string; focus: 'return' | 'args' } | null = null;

  $: registers = $view?.registers ?? {};
  $: current = $state === 'paused' ? (registers.RIP ?? registers.EIP ?? '') : '';
  $: here = current ? '0x' + BigInt(current).toString(16) : '';
  $: message =
    $state === 'finished'
      ? 'The program has finished. Restart to load it again.'
      : $state === 'running'
        ? 'Running. Pause to inspect.'
        : $listing.length
          ? ''
          : 'No disassembly yet.';

  /** Run a context menu entry, which reads the open menu, then close it. */
  function choose(action: () => unknown) {
    action();
    menu = null;
  }
</script>

<svelte:window on:click={() => (menu = null)} />
<section class="panel">
  <div class="panelhead">
    <h2>Execution window</h2>
    <form
      on:submit|preventDefault={() => goto && show(goto.trim())}
      title="An address, entry, or +offset into the program"
    >
      <button type="button" disabled={!$trail.length} on:click={back}>Back</button>
      <button type="button" disabled={$state !== 'loaded'} on:click={() => show('entry')}>
        Entry
      </button>
      <input bind:value={goto} placeholder="Go to address" aria-label="Go to address" />
    </form>
  </div>
  <div class="columns">
    <span>Address</span><span>Bytes</span><span>Instruction</span>
    {#if $state === 'paused' && $ending}
      <em class="exiting">
        The program is {$ending === 'crashing' ? 'crashing here' : 'about to exit'}. Restore a
        snapshot, or resume to end it.
      </em>
    {:else}
      <em>right-click a call or jump to override it</em>
    {/if}
  </div>
  <Disassembly
    instructions={$listing}
    {current}
    returnTo={$returnTo}
    {message}
    patches={$patches}
    breakpoints={$breakpoints.code}
    on:menu={(e) => (menu = e.detail)}
    on:toggle={(e) => toggleBreakpoint(e.detail)}
    on:follow={(e) => show(e.detail)}
  />
</section>

{#if menu}
  {@const at = menu.instruction.address}
  <div class="menu panel" role="menu" style:left="{menu.x}px" style:top="{menu.y}px">
    {#if menu.instruction.patchable}
      <button
        role="menuitem"
        on:click={() => choose(() => (dialog = { address: at, focus: 'return' }))}
      >
        Override return value…
      </button>
      <button
        role="menuitem"
        on:click={() => choose(() => (dialog = { address: at, focus: 'args' }))}
      >
        Patch arguments…
      </button>
      {#if $patches.some((p) => p.address === at)}
        <button
          role="menuitem"
          on:click={() => choose(() => patch({ action: 'remove', address: at }))}
        >
          Remove patch
        </button>
      {/if}
      <hr />
    {/if}
    {#if /^j(?!mp)/.test(menu.instruction.mnemonic) && at === here}
      <button role="menuitem" on:click={() => choose(() => force(true))}>Force jump</button>
      <button role="menuitem" on:click={() => choose(() => force(false))}>Do not jump</button>
      <hr />
    {/if}
    <button role="menuitem" on:click={() => choose(() => toggleBreakpoint(at))}>
      {$breakpoints.code.includes(at) ? 'Remove breakpoint' : 'Add breakpoint'}
    </button>
    <button role="menuitem" on:click={() => choose(() => navigator.clipboard.writeText(at))}>
      Copy address
    </button>
  </div>
{/if}
{#if dialog}
  <PatchDialog
    address={dialog.address}
    focus={dialog.focus}
    patch={$patches.find((p) => p.address === dialog?.address)}
    wide={!('EIP' in registers)}
    names={$listing.find((i) => i.address === dialog?.address)?.params ?? []}
    on:close={() => (dialog = null)}
    on:save={async (e) => {
      await patch({ action: 'add', ...e.detail });
      dialog = null;
    }}
  />
{/if}

<style>
  .exiting {
    color: var(--text);
  }
  section {
    height: 100%;
    display: flex;
    flex-direction: column;
    min-height: 0;
  }
  form {
    display: flex;
    gap: 4px;
  }
  form input {
    width: 18ch;
    padding: 2px 6px;
  }
  form button {
    padding: 1px 8px;
  }
  .columns {
    display: flex;
    gap: 16px;
    padding: 2px 8px 2px 34px;
    font-size: 10px;
    letter-spacing: 0.08em;
    text-transform: uppercase;
    color: var(--faint);
    border-bottom: 1px solid var(--line-soft);
  }
  .columns span:first-child {
    width: 14ch;
  }
  .columns span:nth-child(2) {
    width: 12ch;
  }
  em {
    margin-left: auto;
    font-style: normal;
    text-transform: none;
    letter-spacing: normal;
  }
  .menu {
    position: fixed;
    z-index: 30;
    display: flex;
    flex-direction: column;
    padding: 4px;
    min-width: 210px;
    background: var(--raised);
    border-color: var(--line);
    box-shadow: 0 12px 32px #0008;
  }
  .menu button {
    border: 0;
    text-align: left;
    padding: 6px 10px;
    font-size: 12px;
  }
  hr {
    width: 100%;
    border: 0;
    border-top: 1px solid var(--line);
    margin: 3px 0;
  }
</style>
