// Loads and saves the progress file, and says so when that fails.
import { complete, merge } from './deck.js';

export async function openStore(warn) {
  const get = async () => {
    const r = await fetch('/api/progress', { cache: 'no-store' });
    if (!r.ok) throw new Error('load');
    return { state: complete(await r.json()), rev: r.headers.get('ETag') };
  };
  const store = { state: complete(null), broken: false, rev: null, queue: Promise.resolve(), onSaved: () => {} };
  try {
    Object.assign(store, await get());
  } catch {
    store.broken = true;                                // never write an empty box over a real one
    warn('Your progress could not be loaded. Restart the app, then reload this page before you study.');
  }
  const put = () => fetch('/api/progress', { method: 'PUT', body: JSON.stringify(store.state),
    headers: { 'Content-Type': 'application/json', 'If-Match': store.rev } });

  store.save = () => {
    if (store.broken) return store.queue;
    return store.queue = store.queue.then(async () => {
      try {
        let r = await put();
        if (r.status === 412) {                         // another window saved first
          const other = await get();
          Object.assign(store.state, merge(store.state, other.state));
          store.rev = other.rev;
          r = await put();
        }
        if (!r.ok) throw new Error('save');
        store.rev = r.headers.get('ETag');
        warn('');
        store.onSaved(true);
      } catch {
        warn('Not saved: the app has stopped. Start it again and answer one more card; everything is then saved.');
        store.onSaved(false);
      }
    });
  };
  store.refresh = async () => {                         // true if another window changed something
    if (store.broken) return false;
    await store.queue;
    try {
      const other = await get();
      if (other.rev === store.rev) return false;
      Object.assign(store, other);
      return true;
    } catch { return false; }
  };
  return store;
}
