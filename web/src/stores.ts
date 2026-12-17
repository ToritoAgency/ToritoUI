import { writable, derived, get } from 'svelte/store';
import { api, getStatus } from './api';
import type { Entry, Inventory } from './types';

/** Current execution state. */
export const state = writable('empty');
/** Why a paused program is about to end, if it is. */
export const ending = writable('');
export const vfs = writable('');
export const versions = writable({ ui: '', engine: '' });
/** Current error message. */
export const error = writable('');
/** Retained event history. */
export const entries = writable<Entry[]>([]);
/** Number of events lost to bounded history. */
export const dropped = writable(0);
/** Last safe inventory snapshot. */
export const inventory = writable<Inventory>({ modules: [], handles: [], files: [] });
/** Current event filter. */
export const filter = writable('');
/** Events matching the current filter. */
export const filtered = derived([entries, filter], ([$entries, $filter]) =>
  $entries.filter((e) =>
    (e.text + ' ' + e.detail + ' ' + e.level).toLowerCase().includes($filter.toLowerCase()),
  ),
);
/** Refresh the session snapshot. */
export async function refresh(): Promise<void> {
  try {
    const data = await getStatus();
    state.set(data.state);
    // A page can be newer than a server left running from an earlier build.
    ending.set(data.ending ?? '');
    vfs.set(data.vfs ?? '');
    versions.set(data.versions ?? { ui: '', engine: '' });
    inventory.set(data.inventory);
    if (data.error) error.set(data.error);
  } catch (e) {
    error.set(String(e));
  }
}
/** Execute a session command. */
export async function command(name: string, body: object = {}): Promise<void> {
  try {
    error.set('');
    await api(name, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(body),
    });
    await refresh();
  } catch (e) {
    error.set(String(e));
  }
}
/** Upload a binary and its arguments. */
export async function load(
  file: File,
  args: string,
  folder: string,
  name: string,
  root: string | null,
): Promise<void> {
  try {
    error.set('');
    const form = new FormData();
    form.append('binary', file);
    form.append('args', JSON.stringify(args ? args.split('\n').filter(Boolean) : []));
    form.append('folder', folder.trim());
    form.append('name', name.trim());
    // Without this field the server keeps the file system it already uses.
    if (root !== null) form.append('vfs', root);
    await api('load', { method: 'POST', body: form });
    entries.set([]);
    dropped.set(0);
    await refresh();
  } catch (e) {
    error.set(String(e));
  }
}
/** Append new entries, joining consecutive pieces of program output into one row. */
function mergeOutput(current: Entry[], added: Entry[]): Entry[] {
  let combined = current.slice();
  for (const entry of added) {
    if (entry.level === 'Rewind') {
      const since = entry.since ?? 0;
      combined = combined.filter(
        (e) => e.id <= since || (e.level !== 'Stdout' && e.level !== 'Stderr'),
      );
    }
    const last = combined[combined.length - 1];
    const isOutput = entry.level === 'Stdout' || entry.level === 'Stderr';
    if (isOutput && last?.level === entry.level && !last.text.endsWith('\n')) {
      combined[combined.length - 1] = { ...last, text: last.text + entry.text };
    } else {
      combined.push(entry);
    }
  }
  return combined;
}

/** Start status polling and the event stream; return a cleanup function. */
export function connect(): () => void {
  let source: EventSource | undefined;
  let closed = false;
  api('session', { method: 'POST' })
    .then(() => {
      if (closed) return;
      source = new EventSource('/api/events');
      let pending: Entry[] = [];
      let scheduled = false;
      source.onmessage = (event) => {
        const entry: Entry = JSON.parse(event.data);
        pending.push(entry);
        // Show a stop at once instead of at the next poll.
        if (entry.text.includes('Breakpoint Hit')) void refresh();
        if (pending.length > 10000) {
          pending.shift();
          dropped.update((n) => n + 1);
        }
        if (!scheduled) {
          scheduled = true;
          requestAnimationFrame(() => {
            const combined = mergeOutput(get(entries), pending);
            dropped.update((n) => n + Math.max(0, combined.length - 10000));
            entries.set(combined.slice(-10000));
            pending = [];
            scheduled = false;
          });
        }
      };
      source.addEventListener('dropped', (event) =>
        dropped.update((n) => n + Number((event as MessageEvent).data)),
      );
    })
    .catch((e) => error.set(String(e)));
  void refresh();
  // Poll quickly while the program runs, because it can stop at any moment.
  let ticks = 0;
  const timer = setInterval(() => {
    ticks += 1;
    if (get(state) === 'running' || ticks % 5 === 0) void refresh();
  }, 300);
  return () => {
    closed = true;
    clearInterval(timer);
    source?.close();
  };
}
