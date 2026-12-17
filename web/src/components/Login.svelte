<script lang="ts">
  import { signIn } from '../api';

  let password = '';
  let error = '';
  let busy = false;

  /** Try the password. */
  async function submit() {
    busy = true;
    try {
      await signIn(password);
    } catch (reason) {
      error = String(reason);
    }
    busy = false;
  }
</script>

<main>
  <form class="panel" on:submit|preventDefault={submit}>
    <h1>Torito</h1>
    <label>
      Password
      <!-- svelte-ignore a11y_autofocus -->
      <input type="password" autocomplete="current-password" autofocus bind:value={password} />
    </label>
    <button class="primary" disabled={!password || busy}>Sign in</button>
    {#if error}<p role="alert">{error}</p>{/if}
  </form>
</main>

<style>
  main {
    flex: 1;
    display: grid;
    place-items: center;
    padding: 24px;
  }
  form {
    width: min(320px, 100%);
    padding: 22px;
    display: flex;
    flex-direction: column;
    gap: 12px;
  }
  h1 {
    font-size: 18px;
    margin: 0;
  }
  label {
    display: flex;
    flex-direction: column;
    gap: 4px;
    font-size: var(--small);
    color: var(--text-light);
  }
  button {
    padding: 8px;
  }
  p {
    margin: 0;
    color: var(--muted);
  }
</style>
