// HeadWay service worker: works offline, but always tries the network first for the page itself,
// so a new version of the app reaches people as soon as they are online.
const CACHE = 'headway-v7';
const CORE = ['./', 'index.html', 'manifest.json', 'icon.svg', 'img/bust.webp', 'cloud.js', 'bust.js', 'bust.bin'];

self.addEventListener('install', event => {
  self.skipWaiting();
  event.waitUntil(caches.open(CACHE).then(cache => cache.addAll(CORE)));
});

self.addEventListener('activate', event => {
  event.waitUntil(
    caches.keys()
      .then(keys => Promise.all(keys.filter(key => key !== CACHE).map(key => caches.delete(key))))
      .then(() => self.clients.claim())
  );
});

self.addEventListener('fetch', event => {
  const req = event.request;
  if (req.method !== 'GET') return;
  const url = new URL(req.url);
  if (url.origin !== self.location.origin) return;
  // The product site lives next to the app in about/ and is not part of the offline app.
  if (url.pathname.startsWith(new URL('about/', self.registration.scope).pathname)) return;

  // The page: network first, cached copy when offline.
  if (req.mode === 'navigate' || url.pathname.endsWith('/') || url.pathname.endsWith('.html')) {
    event.respondWith(
      fetch(req)
        .then(res => { const copy = res.clone(); caches.open(CACHE).then(c => c.put(req, copy)); return res; })
        .catch(() => caches.match(req).then(hit => hit || caches.match('index.html')))
    );
    return;
  }

  // Icons, voice recordings and other files: cache first, then remember what was downloaded.
  // cloud.js, bust.js and bust.bin change with the app: raise CACHE above whenever it is rebuilt.
  event.respondWith(
    caches.match(req).then(hit => hit || fetch(req).then(res => {
      if (res.ok) { const copy = res.clone(); caches.open(CACHE).then(c => c.put(req, copy)); }
      return res;
    }))
  );
});
