<script lang="ts">
  import { onMount } from 'svelte';
  import { signedIn, signOut } from './api';
  import Login from './components/Login.svelte';
  import { control, problem } from './debugger';
  import { run } from './session';
  import { connect, entries, error, state, versions } from './stores';
  import Dock from './components/Dock.svelte';
  import EventConsole from './components/EventConsole.svelte';
  import ExecutionWindow from './components/ExecutionWindow.svelte';
  import HooksPanel from './components/HooksPanel.svelte';
  import LaunchScreen from './components/LaunchScreen.svelte';
  import RegisterPanel from './components/RegisterPanel.svelte';
  import Splitter from './components/Splitter.svelte';
  import StackMemory from './components/StackMemory.svelte';
  import TopBar from './components/TopBar.svelte';

  /** Read a saved panel size. */
  const saved = (key: string, fallback: number) => Number(localStorage.getItem(key)) || fallback;
  let left = saved('left', 250);
  let right = saved('right', 400);
  let lower = saved('lower', 280);
  let events = saved('events', 190);
  let collapsed = false;
  let page: 'workspace' | 'hooks' | 'launch' = 'workspace';
  let light = localStorage.getItem('theme') === 'light';
  let lastState = '';

  $: document.documentElement.dataset.theme = light ? 'light' : 'dark';
  $: localStorage.setItem('theme', light ? 'light' : 'dark');
  $: Object.entries({ left, right, lower, events }).forEach(([key, size]) =>
    localStorage.setItem(key, String(size)),
  );
  $: if ($state !== lastState) {
    if ($state === 'paused') page = 'workspace';
    lastState = $state;
  }
  $: shown = $state === 'empty' && page === 'workspace' ? 'launch' : page;

  /** Debugger keys, the same as in the Torito web debugger. */
  function keyboard(event: KeyboardEvent) {
    if (shown !== 'workspace' || !['F5', 'F6', 'F8', 'F9'].includes(event.key)) return;
    event.preventDefault();
    if (event.key === 'F5' && event.shiftKey) void control('stop');
    else if (event.key === 'F5' && $state === 'loaded') void run();
    else if (event.key === 'F5' && $state === 'paused') void control('resume');
    else if (event.key === 'F6' && $state === 'running') void control('pause');
    else if (event.key === 'F8' && $state === 'paused') void control('step');
    else if (event.key === 'F9' && $state === 'paused') void control('step-api');
  }

  const known = signedIn();
  onMount(() => (known ? connect() : undefined));
</script>

<svelte:window on:keydown={keyboard} />
{#if !known}
  <Login />
{:else}
  <TopBar page={shown} bind:light on:page={(e) => (page = e.detail)} />

  {#if shown === 'hooks'}
    <div class="full"><HooksPanel /></div>
  {:else if shown === 'launch'}
    <LaunchScreen on:loaded={() => (page = 'workspace')} />
  {:else}
    <main>
      <div class="columns">
        <div style:width="{left}px"><RegisterPanel /></div>
        <Splitter axis="x" bind:value={left} min={180} max={420} />
        <div class="center">
          <div class="grow"><ExecutionWindow /></div>
          <Splitter axis="y" bind:value={lower} min={100} max={700} invert />
          <div style:height="{lower}px"><StackMemory /></div>
        </div>
        <Splitter axis="x" bind:value={right} min={240} max={700} invert />
        <div style:width="{right}px"><Dock /></div>
      </div>
      <Splitter axis="y" bind:value={events} min={64} max={600} invert />
      <div style:height="{collapsed ? 34 : events}px"><EventConsole bind:collapsed /></div>
    </main>
  {/if}

  <footer>
    <span>ToritoUI{$versions.ui ? ` v${$versions.ui}` : ''}</span>
    <span>© 2026 Christian Leone</span>
    <span>{$entries.length.toLocaleString()} events</span>
    {#if $problem || $error}<span class="problem" role="alert">{$problem || $error}</span>{/if}
    <button class="signout" on:click={signOut}>Sign out</button>
    <span class="engine">Torito{$versions.engine ? ` v${$versions.engine}` : ''}</span>
  </footer>
{/if}

<style>
  main,
  .full {
    flex: 1;
    min-height: 0;
    padding: 5px;
  }
  main {
    display: flex;
    flex-direction: column;
  }
  main > div,
  .columns > div {
    flex: none;
    min-height: 0;
    min-width: 0;
  }
  main > .columns {
    flex: 1;
    display: flex;
  }
  .columns > .center {
    flex: 1;
    display: flex;
    flex-direction: column;
  }
  .center > div {
    flex: none;
    min-height: 0;
  }
  .center > .grow {
    flex: 1;
  }
  .signout {
    margin-left: auto;
    border: 0;
    padding: 0;
    background: none;
    font: inherit;
    color: inherit;
  }
  footer {
    flex: none;
    display: flex;
    gap: 16px;
    padding: 2px 10px;
    font: 10px var(--mono);
    color: var(--faint);
    border-top: 1px solid var(--line);
    background: var(--raised);
  }
  .problem {
    color: var(--text);
  }
</style>
