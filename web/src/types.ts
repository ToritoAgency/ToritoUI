/** An event delivered by the engine. */
export interface Entry {
  id: number;
  category: number;
  level: string;
  text: string;
  detail: string;
  /** On a rewind notice, output after this event identifier no longer happened. */
  since?: number;
}
/** A module in the latest snapshot. */
export interface Module {
  name: string;
  base: number;
  size: number;
}
/** A handle in the latest snapshot. */
export interface Handle {
  name: string;
  type: string;
  handle: number;
}
/** The latest safe resource snapshot. */
export interface Inventory {
  modules: Module[];
  handles: Handle[];
  files: string[];
}
/** Current server status. */
export interface Status {
  state: string;
  /** "crashing" or "finishing" while paused just before the end, otherwise empty. */
  ending: string;
  /** Host folder used as the virtual file system; empty for a temporary one. */
  vfs: string;
  /** Versions of this UI and of the Torito library it was built with. */
  versions: { ui: string; engine: string };
  error: string;
  inventory: Inventory;
}

/** Breakpoints configured before execution. */
export interface Breakpoints {
  api: string[];
  code: string[];
  tls: boolean;
  anyApi: boolean;
}

/** One decoded instruction. */
export interface Instruction {
  address: string;
  bytes: string;
  mnemonic: string;
  operands: string;
  comment?: string;
  params?: string[];
  patchable?: boolean;
}
/** Overrides attached to one call instruction. */
export interface Patch {
  address: string;
  return: string | null;
  args: { index: number; value: string }[];
}
/** State returned by the debugger while paused. */
export interface DebugView {
  /** "crashing" or "finishing" while stopped just before the end. */
  ending?: string;
  registers: Record<string, string>;
  instructions: Instruction[];
  stack: string[];
  modules: Module[];
  snapshots: number[];
}
