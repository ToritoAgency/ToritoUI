<script lang="ts">
  import { createEventDispatcher } from 'svelte';
  import Icon from './Icon.svelte';
  import { control, showCaller } from '../debugger';
  import { launch, loadProgram, run } from '../session';
  import { ending, state } from '../stores';

  export let page: 'workspace' | 'hooks' | 'launch';
  export let light: boolean;
  const dispatch = createEventDispatcher<{ page: 'workspace' | 'hooks' | 'launch' }>();

  $: active = $state === 'running' || $state === 'paused';
</script>

<header>
  <div class="side">
    <img src="/icon.svg" alt="" />
    <strong>Torito</strong>
    {#if $launch.file && $state !== 'empty'}
      <span class="file" title={$launch.file.name}>{$launch.file.name}</span>
    {/if}
    <span class="chip"><i class:live={$state === 'running'}></i>{$ending || $state}</span>
  </div>

  <div class="transport">
    <button
      title={$state === 'loaded' ? 'Run (F5)' : 'Resume (F5)'}
      aria-label={$state === 'loaded' ? 'Run' : 'Resume'}
      disabled={$state !== 'loaded' && $state !== 'paused'}
      on:click={() => ($state === 'loaded' ? run() : control('resume'))}
    >
      <Icon name="play" />
    </button>
    <button
      title="Pause (F6)"
      aria-label="Pause"
      disabled={$state !== 'running'}
      on:click={() => control('pause')}
    >
      <Icon name="pause" />
    </button>
    <button
      title="Step one instruction (F8)"
      aria-label="Step"
      disabled={$state !== 'paused'}
      on:click={() => control('step')}
    >
      <Icon name="step" />
    </button>
    <button
      title="Step to the next API call (F9)"
      aria-label="Next API"
      disabled={$state !== 'paused'}
      on:click={() => control('step-api')}
    >
      <Icon name="step-api" />
    </button>
    <button
      title="Show the call that led here"
      aria-label="Caller"
      disabled={$state !== 'paused'}
      on:click={showCaller}
    >
      <Icon name="caller" />
    </button>
    <button
      title="Load the same program again"
      aria-label="Restart"
      disabled={!$launch.file || active || $state === 'empty'}
      on:click={loadProgram}
    >
      <Icon name="restart" />
    </button>
    <button
      title="Stop (Shift+F5)"
      aria-label="Stop"
      disabled={!active}
      on:click={() => control('stop')}
    >
      <Icon name="stop" />
    </button>
  </div>

  <div class="side end">
    <button
      class:on={page === 'workspace'}
      disabled={$state === 'empty'}
      on:click={() => dispatch('page', 'workspace')}
    >
      Analysis
    </button>
    <button class:on={page === 'hooks'} on:click={() => dispatch('page', 'hooks')}>
      Lua hooks
    </button>
    <button
      class:on={page === 'launch'}
      disabled={active}
      on:click={() => dispatch('page', 'launch')}
    >
      New binary
    </button>
    <button title="Switch colour theme" aria-label="Theme" on:click={() => (light = !light)}>
      {light ? '☾' : '☼'}
    </button>
  </div>
</header>

<style>
  header {
    height: 46px;
    flex: none;
    display: flex;
    align-items: center;
    gap: 12px;
    padding: 0 12px;
    background: var(--raised);
    border-bottom: 1px solid var(--line);
  }
  .side {
    flex: 1;
    display: flex;
    align-items: center;
    gap: 10px;
    min-width: 0;
  }
  .end {
    justify-content: flex-end;
    gap: 2px;
  }
  img {
    width: 20px;
    height: 20px;
  }
  strong {
    font-size: 13px;
  }
  .file {
    margin-left: 6px;
    padding-left: 16px;
    border-left: 1px solid var(--line);
    font: var(--small) var(--mono);
    color: var(--muted);
    overflow: hidden;
    text-overflow: ellipsis;
    white-space: nowrap;
  }
  .chip {
    font: 10px var(--mono);
    text-transform: uppercase;
    letter-spacing: 0.08em;
    margin-left: 14px;
    color: var(--text-light);
    white-space: nowrap;
  }
  i {
    display: inline-block;
    width: 6px;
    height: 6px;
    border-radius: 50%;
    background: var(--faint);
    margin-right: 5px;
  }
  i.live {
    background: var(--accent);
  }
  .transport {
    display: flex;
    gap: 2px;
  }
  button {
    border: 0;
    height: 28px;
    min-width: 32px;
  }
  .transport button {
    display: inline-flex;
    align-items: center;
    justify-content: center;
    gap: 4px;
    font: 10px var(--mono);
  }
  button.on {
    background: var(--wash);
    color: var(--text);
  }
</style>
