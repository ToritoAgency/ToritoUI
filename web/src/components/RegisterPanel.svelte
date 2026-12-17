<script lang="ts">
  import { changed, inspect, view } from '../debugger';
  import { state } from '../stores';
  import RegisterValue from './RegisterValue.svelte';

  const general = [
    ['RAX', 'EAX'],
    ['RBX', 'EBX'],
    ['RCX', 'ECX'],
    ['RDX', 'EDX'],
    ['RSI', 'ESI'],
    ['RDI', 'EDI'],
    ['RBP', 'EBP'],
    ['RSP', 'ESP'],
    ['R8'],
    ['R9'],
    ['R10'],
    ['R11'],
    ['R12'],
    ['R13'],
    ['R14'],
    ['R15'],
    ['RIP', 'EIP'],
    ['RFLAGS', 'EFLAGS'],
  ];
  const flags = [
    ['CF', 0],
    ['PF', 2],
    ['AF', 4],
    ['ZF', 6],
    ['SF', 7],
    ['DF', 10],
    ['OF', 11],
  ] as const;

  $: registers = $view?.registers ?? {};
  $: wide = 'RIP' in registers;
  // A 32-bit program has no R8 to R15, whatever the engine reports for them.
  $: names = general
    .map((pair) => pair.find((n) => n in registers && (wide || !/^R\d/.test(n))))
    .filter(Boolean) as string[];
  $: rest = Object.keys(registers).filter((n) => !names.includes(n) && !/^R\d/.test(n));
  $: groups = [
    rest.filter((n) => n.startsWith('CR')),
    rest.filter((n) => n.startsWith('DR')),
    rest.filter((n) => !/^[CD]R/.test(n)),
  ];
  $: flagName = names.find((n) => n.endsWith('FLAGS'));
  $: word = flagName ? BigInt(registers[flagName]) : 0n;

  /** Flip one bit of the flags register. */
  async function flip(bit: number) {
    const next = word ^ (1n << BigInt(bit));
    await inspect('write-register', { name: flagName, value: next.toString(16) });
    // The write's reply holds no registers, so read them again.
    await inspect();
  }
</script>

<section class="panel">
  <div class="panelhead">
    <h2>Registers</h2>
    <small>double-click to patch</small>
  </div>
  <div class="scroll">
    {#if names.length}
      {#each names as name (name)}
        <RegisterValue
          {name}
          value={registers[name]}
          changed={$changed.includes(name)}
          refresh={() => inspect()}
        />
      {/each}
      <br />
      <div class="flags">
        {#each flags as [flag, bit]}
          <button
            class:on={(word >> BigInt(bit)) & 1n}
            disabled={$state !== 'paused'}
            title="Toggle {flag}"
            on:click={() => flip(bit)}
          >
            {flag}
          </button>
        {/each}
      </div>
      {#each groups as group}
        <br />
        {#each group as name (name)}
          <RegisterValue
            {name}
            value={registers[name]}
            changed={$changed.includes(name)}
            refresh={() => inspect()}
          />
        {/each}
      {/each}
    {:else}
      <p>Shown while the program is paused.</p>
    {/if}
  </div>
</section>

<style>
  section {
    height: 100%;
    display: flex;
    flex-direction: column;
  }
  small {
    color: var(--faint);
    font-size: 10px;
  }
  .scroll {
    flex: 1;
    overflow: auto;
    padding: 4px 10px 10px;
    font: var(--small) var(--mono);
  }
  .flags {
    display: flex;
    flex-wrap: wrap;
    gap: 3px;
  }
  .flags button {
    font: 10px var(--mono);
    padding: 1px 5px;
    color: var(--faint);
  }
  .flags button.on {
    background: var(--accent);
    border-color: var(--accent);
    color: var(--accent-text);
  }
  .flags button:disabled {
    opacity: 1;
  }
  p {
    color: var(--muted);
    font-family: var(--sans);
  }
</style>
