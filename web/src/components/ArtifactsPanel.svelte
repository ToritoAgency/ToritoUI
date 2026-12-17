<script lang="ts">
  import { onMount } from 'svelte';
  import { api, downloadArtifact } from '../api';
  interface Artifact {
    id: string;
    name: string;
    source: string;
    size: number;
    sha256: string;
  }
  let artifacts: Artifact[] = [];
  let error = '';
  async function refresh() {
    try {
      artifacts = (await api<{ artifacts: Artifact[] }>('artifacts')).artifacts;
      error = '';
    } catch (reason) {
      error = String(reason);
    }
  }
  async function download(item: Artifact) {
    try {
      await downloadArtifact(item.id, item.name);
    } catch (reason) {
      error = String(reason);
    }
  }
  onMount(() => {
    void refresh();
    const timer = setInterval(refresh, 2000);
    return () => clearInterval(timer);
  });
</script>

{#if error}<p role="alert">{error}</p>{/if}
{#each artifacts as item (item.id)}
  <div class="resource">
    <div class="head">
      <strong>{item.name}</strong>
      <button on:click={() => download(item)}>Download</button>
    </div>
    <span>{item.source}</span>
    <span>{item.size.toLocaleString()} bytes</span>
    <span>{item.sha256}</span>
  </div>
{:else}
  <p>Written files and memory dumps appear here.</p>
{/each}

<style>
  .head {
    display: flex;
    justify-content: space-between;
    align-items: center;
    gap: 8px;
  }
  button {
    padding: 1px 8px;
  }
  p {
    margin: 10px;
    color: var(--muted);
  }
</style>
