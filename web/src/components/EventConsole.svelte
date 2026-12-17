<script lang="ts">
  import { command, dropped, entries, filter, filtered, state } from '../stores';

  export let collapsed = false;
  const categories = [
    'General',
    'File',
    'Process',
    'Thread',
    'Module',
    'Memory',
    'Handle',
    'Registry',
    'Network',
    'Sync',
    'Analysis',
    'Service',
    'Window',
  ];
  const rowHeight = 18;
  let view: 'all' | 'api' | 'output' = 'all';
  let input = '';
  let pane: HTMLElement;
  let category = -1;
  let scrollTop = 0;
  let height = 200;
  let list: HTMLElement;
  let follow = true;

  const isOutput = (level: string) => level === 'Stdout' || level === 'Stderr';
  $: rows = $filtered.filter((e) =>
    view === 'output'
      ? isOutput(e.level)
      : (view === 'all' || e.level === 'CodeHook') && (category < 0 || e.category === category),
  );
  $: start = Math.max(0, Math.floor(scrollTop / rowHeight) - 5);
  $: visible = rows.slice(start, start + Math.ceil(height / rowHeight) + 10);
  // Stay at the newest event unless the user scrolled up to read.
  $: if (follow && list && rows.length) {
    requestAnimationFrame(() => list && (list.scrollTop = list.scrollHeight));
  }

  $: if (pane && rows.length) {
    requestAnimationFrame(() => pane && (pane.scrollTop = pane.scrollHeight));
  }

  /** Send console input to the guest. */
  function send() {
    void command('stdin', { input });
    input = '';
  }

  /** Remember the position and whether the view is at the end. */
  function scrolled() {
    scrollTop = list.scrollTop;
    follow = list.scrollHeight - list.scrollTop - list.clientHeight < rowHeight * 2;
  }
</script>

<section class="panel">
  <div class="panelhead">
    <h2>Event console <span>{rows.length.toLocaleString()} events</span></h2>
    <div class="tools">
      <button class:on={view === 'all'} on:click={() => (view = 'all')}>All</button>
      <button class:on={view === 'api'} on:click={() => (view = 'api')}>API only</button>
      <button class:on={view === 'output'} on:click={() => (view = 'output')}>Output</button>
      {#if view !== 'output'}
        <select bind:value={category} aria-label="Category">
          <option value={-1}>all categories</option>
          {#each categories as name, index}<option value={index}>
              {name.toLowerCase()}
            </option>{/each}
        </select>
      {/if}
      <input bind:value={$filter} placeholder="Filter events" aria-label="Filter events" />
      <button aria-label="Collapse events" on:click={() => (collapsed = !collapsed)}>
        {collapsed ? '▴' : '▾'}
      </button>
    </div>
  </div>
  {#if !collapsed}
    {#if view === 'output'}
      <pre bind:this={pane}>{#each rows as entry (entry.id)}<span
            class:stderr={entry.level === 'Stderr'}>{entry.text}</span
          >{:else}<em>No console output yet.</em>{/each}</pre>
    {:else}
      <div class="list" bind:this={list} bind:clientHeight={height} on:scroll={scrolled}>
        <div style:height="{rows.length * rowHeight}px">
          <div style:transform="translateY({start * rowHeight}px)">
            {#each visible as entry (entry.id)}
              <div class="line" class:stderr={entry.level === 'Stderr'} title={entry.detail}>
                <span class="seq">{entry.id}</span>
                <span class="kind">{categories[entry.category] ?? entry.category}</span>
                <span class="level">{entry.level}</span>
                <span>{entry.text}</span>
              </div>
            {/each}
          </div>
        </div>
        {#if !rows.length}
          <p>{$entries.length ? 'No events match.' : 'Events appear here as the program runs.'}</p>
        {/if}
      </div>
    {/if}
    {#if $dropped}<div class="foot">{$dropped.toLocaleString()} older entries dropped</div>{/if}
    <form on:submit|preventDefault={send}>
      <input
        class="stdin"
        bind:value={input}
        placeholder="stdin"
        aria-label="Guest input"
        disabled={$state !== 'running' && $state !== 'paused' && $state !== 'loaded'}
      />
      <button>Send</button>
    </form>
  {/if}
</section>

<style>
  section {
    height: 100%;
    display: flex;
    flex-direction: column;
    min-height: 0;
  }
  h2 span {
    color: var(--faint);
    font: 10px var(--mono);
    margin-left: 6px;
  }
  .tools {
    display: flex;
    align-items: center;
    gap: 3px;
  }
  .tools button {
    border: 0;
    padding: 2px 8px;
  }
  .tools button.on {
    background: var(--wash);
    color: var(--text);
  }
  select,
  input {
    width: auto;
    padding: 2px 6px;
  }
  input {
    width: 22ch;
  }
  .list {
    flex: 1;
    overflow: auto;
    min-height: 0;
    font: var(--small) var(--mono);
  }
  .line {
    display: grid;
    grid-template-columns: 6ch 10ch 12ch minmax(0, 1fr);
    gap: 10px;
    height: 18px;
    line-height: 18px;
    padding: 0 10px;
    white-space: nowrap;
  }
  .line:hover {
    background: var(--hover);
  }
  .line span {
    overflow: hidden;
    text-overflow: ellipsis;
  }
  .seq {
    color: var(--faint);
    text-align: right;
  }
  .kind,
  .level {
    color: var(--muted);
    text-transform: uppercase;
    font-size: 10px;
  }
  pre {
    flex: 1;
    min-height: 0;
    overflow: auto;
    margin: 0;
    padding: 6px 10px;
    white-space: pre-wrap;
    font: var(--small) / 1.6 var(--mono);
  }
  pre em {
    color: var(--muted);
  }
  .stderr {
    color: #ff5c5c;
  }
  form {
    display: flex;
    gap: 4px;
    padding: 4px 6px;
    border-top: 1px solid var(--line-soft);
  }
  input.stdin {
    flex: 1;
    width: auto;
  }
  p {
    margin: 10px;
    font-family: var(--sans);
    color: var(--muted);
  }
</style>
