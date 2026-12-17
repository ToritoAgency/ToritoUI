<script lang="ts">
  import { onMount, tick } from 'svelte';
  import { EditorState } from '@codemirror/state';
  import { EditorView, keymap, lineNumbers } from '@codemirror/view';
  import { defaultKeymap, history, historyKeymap } from '@codemirror/commands';
  import { StreamLanguage, syntaxHighlighting, HighlightStyle } from '@codemirror/language';
  import { tags } from '@lezer/highlight';
  import { lua } from '@codemirror/legacy-modes/mode/lua';
  import { api } from '../api';
  const colors = HighlightStyle.define([
    { tag: tags.keyword, color: 'var(--text)', fontWeight: 'bold' },
    { tag: tags.string, color: 'var(--muted)' },
    { tag: tags.number, color: 'var(--text-light)' },
    { tag: tags.comment, color: 'var(--faint)', fontStyle: 'italic' },
    { tag: tags.function(tags.variableName), color: 'var(--text)' },
  ]);
  type Hook = { name: string; api: string; dll: string; kind: string; modified: boolean };
  type Detail = { name: string; kind: string; builtin: string; source: string; modified: boolean };
  let hooks: Hook[] = [],
    selected: Detail | undefined,
    search = '',
    filter = 'All',
    error = '';
  let editing = false,
    editorHost: HTMLElement,
    editor: EditorView | undefined;
  $: visible = hooks.filter(
    (hook) =>
      hook.name.toLowerCase().includes(search.toLowerCase()) &&
      (filter === 'All' || (filter === 'Modified' ? hook.modified : hook.kind === filter)),
  );
  async function refresh() {
    hooks = await api<Hook[]>('hooks');
  }
  async function open(name: string) {
    try {
      selected = await api<Detail>('hooks?name=' + encodeURIComponent(name));
      editing = selected.modified;
      error = '';
      await showEditor(selected.modified ? selected.source : selected.builtin);
    } catch (e) {
      error = String(e);
    }
  }
  async function showEditor(source: string) {
    editor?.destroy();
    await tick();
    editor = new EditorView({
      parent: editorHost,
      state: EditorState.create({
        doc: source,
        extensions: [
          lineNumbers(),
          history(),
          keymap.of([...defaultKeymap, ...historyKeymap]),
          StreamLanguage.define(lua),
          syntaxHighlighting(colors),
          EditorState.readOnly.of(!editing),
          EditorView.editable.of(editing),
          EditorView.theme({
            '&': { height: '100%', backgroundColor: 'var(--input)', color: 'var(--text)' },
            '.cm-content': { caretColor: 'var(--text)' },
            '.cm-cursor': { borderLeft: '2px solid var(--text)' },
            '&.cm-focused': { outline: 'none' },
            '.cm-scroller': { overflow: 'auto', fontFamily: 'var(--mono)', fontSize: '12px' },
            '.cm-gutters': {
              backgroundColor: 'var(--panel)',
              color: 'var(--muted)',
              border: 'none',
            },
          }),
        ],
      }),
    });
    if (selected && !editing && selected.kind === 'Lua') {
      const apiName = selected.name.split('!')[1];
      const escapedName = apiName.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
      const registration = new RegExp(`["'](?:[^"']*!)*${escapedName}["']`);
      const position = source.search(registration);
      if (position >= 0)
        editor.dispatch({
          selection: { anchor: position },
          effects: EditorView.scrollIntoView(position, { y: 'center' }),
        });
    }
  }
  async function startEdit() {
    if (selected) {
      editing = true;
      await showEditor(selected.kind === 'Lua' ? selected.builtin : selected.source);
      if (editor) {
        // Put the cursor on the line the user is most likely to change.
        const line = editor.state.doc.line(Math.min(2, editor.state.doc.lines));
        if (selected.kind !== 'Lua') editor.dispatch({ selection: { anchor: line.to } });
        editor.focus();
      }
    }
  }
  async function save(source: string | null) {
    if (!selected || (source === null && !confirm('Revert this override?'))) return;
    try {
      await api('hooks', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ name: selected.name, source }),
      });
      await refresh();
      await open(selected.name);
    } catch (e) {
      error = e instanceof Error ? e.message : String(e);
    }
  }
  onMount(() => {
    void refresh().catch((e) => (error = String(e)));
    return () => editor?.destroy();
  });
</script>

<div class="hooks">
  <aside>
    <div class="list-head">
      <h2>Hooks</h2>
      <span>{visible.length} {visible.length === 1 ? 'API' : 'APIs'}</span>
    </div>
    <input aria-label="Search hooks" placeholder="Search API or DLL" bind:value={search} />
    <div class="filters">
      {#each ['All', 'Lua', 'C++', 'Modified'] as item}<button
          class:active={filter === item}
          on:click={() => (filter = item)}
        >
          {item}
        </button>{/each}
    </div>
    <div class="list">
      {#each visible as hook}<button
          class:selected={selected?.name === hook.name}
          on:click={() => open(hook.name)}
        >
          <strong>{hook.api}</strong><span>
            {hook.dll} · {hook.kind}{hook.modified ? ' · Modified' : ''}
          </span>
        </button>{/each}
    </div>
  </aside>
  <section>
    {#if selected}<div class="heading">
        <div>
          <small>{selected.kind} HOOK</small>
          <h2>{selected.name}</h2>
          <p>Takes effect on the next load</p>
        </div>
        <div class="actions">
          {#if !editing}<button on:click={startEdit}>
              {selected.kind === 'Lua' ? 'Edit a copy' : 'Wrap in Lua'}
            </button>{:else}<button on:click={() => save(editor?.state.doc.toString() ?? '')}>
              Save override
            </button>{/if}{#if selected.modified}<button on:click={() => save(null)}>
              Revert
            </button>{/if}
        </div>
      </div>
      {#if selected.kind !== 'Lua' && !editing}<div class="notice">
          This hook is written in C++ inside the emulator, so there is no Lua source to show. “Wrap
          in Lua” runs your code around it.
        </div>{/if}{#if selected.kind === 'Lua' && !editing}<div class="notice">
          Built-in source · read-only
        </div>{/if}{#if error}<div class="error" role="alert">{error}</div>{/if}
      <div class="editor" bind:this={editorHost}></div>
    {:else}<div class="empty">Select an API to view its hook.</div>
      {#if error}<div class="error">{error}</div>{/if}{/if}
  </section>
</div>

<style>
  .hooks {
    display: grid;
    grid-template-columns: 280px minmax(0, 1fr);
    height: 100%;
    min-height: 0;
    border: 1px solid var(--line);
    border-radius: var(--radius);
    overflow: hidden;
    background: var(--panel);
  }
  aside {
    display: flex;
    flex-direction: column;
    min-height: 0;
    border-right: 1px solid var(--line);
    padding: 10px;
    gap: 12px;
  }
  .list-head,
  .heading {
    display: flex;
    align-items: center;
    justify-content: space-between;
    gap: 16px;
  }
  h2 {
    margin: 0;
    font-size: 13px;
  }
  .list-head span,
  small,
  p {
    color: var(--muted);
    font-size: 12px;
  }
  .filters {
    display: flex;
    gap: 4px;
  }
  .filters button {
    padding: 6px 8px;
    font-size: 12px;
  }
  .active {
    border-color: var(--accent);
    color: var(--accent);
  }
  .list {
    overflow: auto;
    min-height: 0;
  }
  .list button {
    display: block;
    text-align: left;
    width: 100%;
    border: 0;
    background: transparent;
    padding: 10px;
    border-radius: 4px;
  }
  .list button.selected {
    background: var(--wash);
  }
  .list strong,
  .list span {
    display: block;
    overflow: hidden;
    text-overflow: ellipsis;
  }
  .list span {
    color: var(--muted);
    font-size: 12px;
    margin-top: 3px;
  }
  section {
    display: flex;
    flex-direction: column;
    min-height: 0;
    min-width: 0;
  }
  .heading {
    padding: 10px 14px;
  }
  .heading h2 {
    margin-top: 5px;
  }
  .heading p {
    margin: 7px 0 0;
  }
  .actions {
    display: flex;
    gap: 8px;
  }
  .notice {
    padding: 8px 24px;
    color: var(--muted);
    border-top: 1px solid var(--line);
    font-size: 12px;
  }
  .editor {
    flex: 1;
    min-height: 0;
    border-top: 1px solid var(--line);
  }
  .empty {
    margin: auto;
    color: var(--muted);
  }
  .error {
    padding: 10px 24px;
    background: var(--raised);
    color: var(--text);
  }
</style>
