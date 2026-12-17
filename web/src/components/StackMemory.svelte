<script lang="ts">
  import { memoryOrigin, show, view } from '../debugger';
  import MemoryView from './MemoryView.svelte';
</script>

<section class="panel">
  <div class="panelhead">
    <h2>Stack / Memory</h2>
    <small>click a stack value to read it, right-click to see its call</small>
  </div>
  <div class="body">
    <div class="stack">
      {#each $view?.stack ?? [] as line, index}
        {@const [at, stored] = line.split(': ')}
        {#if stored}
          <button
            class:top={index === 0}
            on:click={() => memoryOrigin.set(stored)}
            on:contextmenu|preventDefault={() => show('caller:' + stored)}
          >
            <i>{at}</i>
            <span>{stored}</span>
          </button>
        {/if}
      {:else}
        <p>Shown while paused.</p>
      {/each}
    </div>
    <div class="memory"><MemoryView origin={$memoryOrigin} /></div>
  </div>
</section>

<style>
  section {
    height: 100%;
    display: flex;
    flex-direction: column;
    min-height: 0;
  }
  small {
    color: var(--faint);
    font-size: 10px;
  }
  .body {
    flex: 1;
    display: flex;
    min-height: 0;
  }
  .stack {
    width: 270px;
    flex: none;
    overflow: auto;
    border-right: 1px solid var(--line);
  }
  .memory {
    flex: 1;
    min-width: 0;
    min-height: 0;
  }
  .stack button {
    display: flex;
    gap: 10px;
    width: 100%;
    border: 0;
    border-radius: 0;
    padding: 1px 10px;
    font: var(--small) var(--mono);
    line-height: 18px;
    text-align: left;
  }
  .stack button.top {
    background: var(--wash);
  }
  i {
    font-style: normal;
    color: var(--faint);
  }
  p {
    margin: 10px;
    color: var(--muted);
  }
</style>
