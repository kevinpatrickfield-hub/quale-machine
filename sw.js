/* Keeps a copy of the app so it opens without internet.
   Each time the app is opened it asks for the newest version, waits up to 3 seconds,
   and otherwise opens the copy. It never touches a page that is already open. */
const CACHE = 'quale-machine-app', PAGE = './', WAIT = 3000;
const FILES = [PAGE, 'manifest.webmanifest', 'icon-192.png', 'icon-512.png', 'icon-maskable-512.png'];

self.addEventListener('install', e => e.waitUntil((async () => {
  const cache = await caches.open(CACHE);
  await cache.addAll(FILES.map(f => new Request(f, {cache: 'reload'})));
  await self.skipWaiting();
})()));
self.addEventListener('activate', e => e.waitUntil(self.clients.claim()));

self.addEventListener('fetch', e => {
  const r = e.request;
  if (r.method !== 'GET' || r.cache === 'no-store' || !r.url.startsWith(self.registration.scope)) return;   // no-store is the page looking for an update
  if (r.mode === 'navigate') e.respondWith(newest(PAGE));
  else if (FILES.some(f => new URL(f, self.registration.scope).href === r.url)) e.respondWith(newest(r.url));
});

async function newest(url) {
  const cache = await caches.open(CACHE), copy = await cache.match(url);
  try {
    const r = await fetch(url, {cache: 'no-cache', ...(copy && {signal: AbortSignal.timeout(WAIT)})});
    if (!r.ok) throw Error(r.status);
    const headers = {}; for (const h of ['content-type', 'last-modified']) if (r.headers.has(h)) headers[h] = r.headers.get(h);
    const whole = new Response(await r.arrayBuffer(), {headers});   // all of it has arrived, so a dropped connection can't leave half an app
    await cache.put(url, whole.clone());
    return whole;
  } catch (err) { if (copy) return copy; throw err; }
}
