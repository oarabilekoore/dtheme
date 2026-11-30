// dtheme Live Theme Extension
// Connects to the `dtheme` native messaging host (dtheme-host), which watches
// ~/.config/theme/firefox/theme.json and pushes updated palettes whenever
// dtheme re-renders on wallpaper, mode, preset, or strength changes.

const HOST = "dtheme";
const CACHE_KEY = "lastTheme";
const MIN_DELAY = 500;
const MAX_DELAY = 30000;

let port = null;
let delay = MIN_DELAY;
let timer = null;

async function apply(theme) {
  try {
    await browser.theme.update(theme);
  } catch (err) {
    console.error("[dtheme] theme.update failed:", err);
  }
}

// Paint the last known palette immediately at startup to prevent flashes.
async function applyCached() {
  try {
    const stored = await browser.storage.local.get(CACHE_KEY);
    if (stored[CACHE_KEY]) await apply(stored[CACHE_KEY]);
  } catch (err) {
    console.warn("[dtheme] no cached theme:", err);
  }
}

function scheduleReconnect() {
  if (timer) return;
  timer = setTimeout(() => {
    timer = null;
    connect();
  }, delay);
  delay = Math.min(delay * 2, MAX_DELAY);
}

function connect() {
  try {
    port = browser.runtime.connectNative(HOST);
  } catch (err) {
    console.warn("[dtheme] connectNative failed:", err);
    scheduleReconnect();
    return;
  }

  port.onMessage.addListener((msg) => {
    if (!msg || msg.type !== "theme" || !msg.theme) return;
    delay = MIN_DELAY;
    apply(msg.theme);
    browser.storage.local.set({ [CACHE_KEY]: msg.theme }).catch(() => {});
  });

  port.onDisconnect.addListener((p) => {
    const reason = p.error ? p.error.message : "closed";
    console.warn("[dtheme] native host disconnected:", reason);
    port = null;
    scheduleReconnect();
  });
}

applyCached();
connect();
