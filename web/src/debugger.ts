import { get, writable } from 'svelte/store';
import { api } from './api';
import { state } from './stores';
import type { Breakpoints, DebugView, Instruction, Patch } from './types';

/** Registers, stack and modules of the paused program, or null otherwise. */
export const view = writable<DebugView | null>(null);
/** Instructions shown in the execution window. */
export const listing = writable<Instruction[]>([]);
/** Return address whose call is marked in the listing. */
export const returnTo = writable('');
/** Addresses visited before the current listing. */
export const trail = writable<string[]>([]);
/** Active breakpoints. */
export const breakpoints = writable<Breakpoints>({
  api: [],
  code: [],
  tls: false,
  anyApi: false,
});
/** Active call patches. */
export const patches = writable<Patch[]>([]);
/** Register names whose value changed since the last stop. */
export const changed = writable<string[]>([]);
/** Address the memory view should show. */
export const memoryOrigin = writable('');
/** Message of the last failed debugger request. */
export const problem = writable('');

let previous: Record<string, string> = {};
let shownAt = '';

/** Post a JSON body to the server. */
export function post<T>(path: string, body: object = {}): Promise<T> {
  return api<T>(path, { method: 'POST', body: JSON.stringify(body) });
}

/** Run a request and record what went wrong, if anything. */
async function attempt(work: () => Promise<void>): Promise<void> {
  try {
    await work();
    problem.set('');
  } catch (reason) {
    problem.set(reason instanceof Error ? reason.message : String(reason));
  }
}

/** Show code starting at an address, "entry", "+offset" or "caller:address". */
export function show(address: string, remember = true): Promise<void> {
  return attempt(async () => {
    const result = await post<DebugView>('debugger', { action: 'disassemble', address });
    if (remember && shownAt) trail.update((t) => [...t, shownAt]);
    listing.set(result.instructions);
    shownAt = result.instructions[0]?.address ?? '';
    returnTo.set(address.startsWith('caller:') ? address.slice(7) : '');
  });
}

/** Return to the previous listing. */
export function back(): void {
  const last = get(trail).at(-1);
  trail.update((t) => t.slice(0, -1));
  if (last) void show(last, false);
}

/** Show the call that led to the function the program is stopped in. */
export function showCaller(): void {
  const top = get(view)?.stack[0]?.split(': ')[1];
  if (top) void show('caller:' + top);
}

/** Refresh registers, stack and code from a paused engine, optionally after an action. */
export function inspect(action = 'inspect', extra: object = {}): Promise<void> {
  return attempt(async () => {
    const result = await post<DebugView>('debugger', { action, ...extra });
    if (!result.registers) {
      view.update((v) => (v ? { ...v, snapshots: result.snapshots } : v));
      return;
    }
    changed.set(
      Object.keys(result.registers).filter(
        (key) => previous[key] !== undefined && previous[key] !== result.registers[key],
      ),
    );
    previous = result.registers;
    view.set(result);
    listing.set(result.instructions);
    shownAt = result.instructions[0]?.address ?? '';
    returnTo.set('');
    trail.set([]);
    const stack = result.registers.RSP ?? result.registers.ESP;
    if (stack && !get(memoryOrigin)) memoryOrigin.set(stack);
  });
}

/** Add, remove or list breakpoints. */
export function breakpoint(action: string, type = '', input = ''): Promise<void> {
  return attempt(async () => {
    const [module, ...rest] = input.split('!');
    breakpoints.set(
      await post<Breakpoints>('breakpoints', {
        action,
        type,
        module,
        function: rest.join('!'),
        address: input,
      }),
    );
  });
}

/** Add or remove the breakpoint at an instruction. */
export function toggleBreakpoint(address: string): Promise<void> {
  const present = get(breakpoints).code.includes(address);
  return breakpoint(present ? 'remove' : 'add', 'code', address);
}

/** Add, remove or list call patches. */
export function patch(body: object): Promise<void> {
  return attempt(async () => {
    patches.set((await post<{ patches: Patch[] }>('patches', body)).patches);
  });
}

/** Send an execution command such as resume or step. */
export function control(command: string, body: object = {}): Promise<void> {
  return attempt(async () => {
    await post(command, body);
    state.set('running');
  });
}

/** Force the conditional jump the program is stopped on. */
export async function force(taken: boolean): Promise<void> {
  await inspect('force-branch', { taken });
  await inspect();
}

/** Forget the previous program and show the entry point of the one just loaded. */
export function reset(): void {
  view.set(null);
  previous = {};
  shownAt = '';
  trail.set([]);
  memoryOrigin.set('');
  void show('entry', false);
  void breakpoint('list');
  void patch({ action: 'list' });
}

let last = '';
state.subscribe((current) => {
  if (current === last) return;
  last = current;
  if (current === 'loaded') reset();
  if (current === 'paused') {
    void breakpoint('list');
    void patch({ action: 'list' });
  }
  if (current === 'paused') void inspect();
  if (current === 'finished' || current === 'error') view.set(null);
});
