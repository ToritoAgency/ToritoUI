import { get, writable } from 'svelte/store';
import { control, reset } from './debugger';
import { error, load, state } from './stores';

/** The program chosen on the launch screen, kept so it can be loaded again. */
export const launch = writable<{
  file: File | null;
  args: string;
  folder: string;
  name: string;
  /** Chosen file system folder; null until the user picks one. */
  vfs: string | null;
}>({
  file: null,
  args: '',
  folder: '',
  name: '',
  vfs: null,
});

/** Load the chosen program; returns true on success. */
export async function loadProgram(): Promise<boolean> {
  const { file, args, folder, name, vfs } = get(launch);
  if (!file) return false;
  const loaded = get(state) === 'loaded';
  await load(file, args, folder, name, vfs);
  if (get(error)) return false;
  // Loading over a loaded program changes no state, so refresh the panels here.
  if (loaded) reset();
  return true;
}

/** Run the loaded program with the chosen time limit. */
export function run(): Promise<void> {
  return control('run', { seconds: 0, holdAtExit: true });
}
