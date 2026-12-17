import type { Status } from './types';

const stored = 'torito-key';
let token = localStorage.getItem(stored) ?? '';

/** Whether this browser holds a key from an earlier sign-in. */
export const signedIn = () => token !== '';

/** Exchange the password for a key and start the page again. */
export async function signIn(password: string): Promise<void> {
  const response = await fetch('/api/login', {
    method: 'POST',
    headers: { 'Content-Type': 'application/json' },
    body: JSON.stringify({ password }),
  });
  const data = await response.json().catch(() => ({}));
  if (!response.ok) throw new Error(data.error || `Request failed (${response.status})`);
  localStorage.setItem(stored, data.key);
  location.reload();
}

/** Forget the key and show the sign-in page. */
export function signOut(): void {
  token = '';
  localStorage.removeItem(stored);
  location.reload();
}

/** Send an authenticated request and return its JSON response. */
export async function api<T = Record<string, never>>(
  path: string,
  options: RequestInit = {},
): Promise<T> {
  const response = await fetch('/api/' + path, {
    ...options,
    headers: { 'X-Torito-Token': token, ...options.headers },
  });
  // The password was changed, so the stored key no longer works.
  if (response.status === 401 && token) signOut();
  const data = await response.json().catch(() => ({}));
  if (!response.ok) throw new Error(data.error || `Request failed (${response.status})`);
  return data as T;
}
/** Get the current session status. */
export function getStatus(): Promise<Status> {
  return api<Status>('status');
}

/** Download an authenticated artifact. */
export async function downloadArtifact(id: string, name: string): Promise<void> {
  const response = await fetch('/api/artifacts/' + encodeURIComponent(id), {
    headers: { 'X-Torito-Token': token },
  });
  if (!response.ok) throw new Error(`Download failed (${response.status})`);
  const url = URL.createObjectURL(await response.blob());
  const link = document.createElement('a');
  link.href = url;
  link.download = name;
  link.click();
  URL.revokeObjectURL(url);
}
