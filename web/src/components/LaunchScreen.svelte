<script lang="ts">
  import { createEventDispatcher } from 'svelte';
  import { post } from '../debugger';
  import { launch, loadProgram } from '../session';
  import { error, vfs } from '../stores';
  import VfsPicker from './VfsPicker.svelte';

  const dispatch = createEventDispatcher<{ loaded: void }>();
  let unpack = false;
  let busy = false;

  /** Apply the options, load the program and open the workspace. */
  async function submit() {
    busy = true;
    try {
      await post('unpack', { enabled: unpack });
      if (await loadProgram()) dispatch('loaded');
    } catch (reason) {
      error.set(String(reason));
    }
    busy = false;
  }
</script>

<main>
  <form class="panel" on:submit|preventDefault={submit}>
    <h1>Analyze a binary</h1>
    <p>A Windows executable, run inside the Torito emulator.</p>
    <label class="drop">
      <input
        type="file"
        aria-label="Binary"
        on:change={(e) => ($launch.file = e.currentTarget.files?.[0] ?? null)}
      />
      <span>{$launch.file ? $launch.file.name : 'Choose a file or drop it here'}</span>
    </label>
    <label>
      Arguments, one per line
      <textarea bind:value={$launch.args} rows="3" placeholder="Optional"></textarea>
    </label>
    <label>
      Dropped into folder
      <input bind:value={$launch.folder} placeholder="%TEMP%" />
    </label>
    <label>
      Dropped file name
      <input bind:value={$launch.name} placeholder="torito-ui-upload.exe" />
    </label>
    <VfsPicker value={$launch.vfs ?? $vfs} on:pick={(e) => ($launch.vfs = e.detail)} />
    <label class="check"><input type="checkbox" bind:checked={unpack} /> Pause on unpack</label>
    <button class="primary" disabled={!$launch.file || busy}>Load binary</button>
    {#if $error}<p class="failure" role="alert">{$error}</p>{/if}
  </form>
</main>

<style>
  main {
    flex: 1;
    min-height: 0;
    overflow: auto;
    display: grid;
    place-items: center;
    padding: 24px;
  }
  form {
    width: min(460px, 100%);
    padding: 22px;
    display: flex;
    flex-direction: column;
    gap: 12px;
  }
  h1 {
    font-size: 18px;
    margin: 0;
  }
  p {
    margin: 0;
    color: var(--muted);
  }
  label {
    display: flex;
    flex-direction: column;
    gap: 4px;
    color: var(--text-light);
    font-size: var(--small);
  }
  .drop {
    position: relative;
    border: 1px dashed var(--line);
    border-radius: var(--radius);
    padding: 26px;
    text-align: center;
    font-size: 12px;
  }
  .drop:hover {
    border-color: var(--muted);
  }
  .drop input {
    position: absolute;
    inset: 0;
    opacity: 0;
    cursor: pointer;
  }
  .check {
    flex-direction: row;
    align-items: center;
    gap: 8px;
  }
  button {
    padding: 8px;
  }
  .failure {
    color: var(--text);
    border: 1px solid var(--muted);
    border-radius: 3px;
    padding: 8px 10px;
  }
</style>
