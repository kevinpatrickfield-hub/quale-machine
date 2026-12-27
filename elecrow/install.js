/* Copies the controller's program onto the Elecrow board through its USB cable, with Espressif's own
   loader (esptool.js). Loaded only when someone presses the install button. */
import {ESPLoader, Transport} from './esptool.js';

const SIZE = 0x400000, STEP = 0x40000;   // the board's whole 4 MB, read a piece at a time
const quiet = {clean() {}, writeLine() {}, write() {}};

export function md5(b) {
  const K = Array.from({length: 64}, (_, i) => Math.floor(Math.abs(Math.sin(i + 1)) * 2 ** 32) >>> 0), S = [7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21];
  const n = b.length, m = new Uint8Array((n + 72) >> 6 << 6), v = new DataView(m.buffer); m.set(b); m[n] = 0x80;
  v.setUint32(m.length - 8, n * 8 >>> 0, true); v.setUint32(m.length - 4, Math.floor(n / 2 ** 29), true);
  let h = [0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476];
  for (let p = 0; p < m.length; p += 64) {
    let [a, x, c, d] = h;
    for (let i = 0; i < 64; i++) {
      const r = i >> 4, f = [(x & c) | (~x & d), (d & x) | (~d & c), x ^ c ^ d, c ^ (x | ~d)][r], g = [i, 5 * i + 1, 3 * i + 5, 7 * i][r] % 16;
      const t = (a + f + K[i] + v.getUint32(p + g * 4, true)) | 0, s = S[r * 4 + i % 4];
      [a, d, c, x] = [d, c, x, (x + (t << s | t >>> 32 - s)) | 0];
    }
    h = h.map((y, i) => (y + [a, x, c, d][i]) | 0);
  }
  const out = new DataView(new ArrayBuffer(16)); h.forEach((y, i) => out.setInt32(i * 4, y, true));
  return [...new Uint8Array(out.buffer)].map(y => y.toString(16).padStart(2, '0')).join('');
}

/* The loader asks every chip for its revision at the first ESP32's address. This chip has nothing there and can crash, so it isn't asked. */
class Loader extends ESPLoader {
  applyDetectedChip(chip) { super.applyDetectedChip(chip); if (/S3/.test(chip.CHIP_NAME)) chip.getChipRevision = undefined; }
}
/* Opens the board's loader, runs a job with it, and always restarts the board afterwards. */
async function withLoader(port, job) {
  const transport = new Transport(port), loader = new Loader({transport, baudrate: 460800, romBaudrate: 115200, terminal: quiet});
  try {
    const chip = await loader.main();
    if (!/S3/i.test(chip)) throw Error(`This is not the Elecrow. It says it is ${chip}.`);
    return await job(loader);
  } finally {
    try { await loader.after('hard_reset'); } catch (e) {}
    try { await transport.disconnect(); } catch (e) {}
  }
}
async function readAll(loader, progress) {
  const all = new Uint8Array(SIZE);
  for (let at = 0; at < SIZE; at += STEP) all.set(await loader.readFlash(at, STEP, (_, n) => progress((at + n) / SIZE)), at);
  if (await loader.flashMd5sum(0, SIZE) !== md5(all)) throw Error('The copy did not match the board.');
  return all;
}
async function writeAll(loader, files, progress) {
  const total = files.reduce((a, f) => a + f.data.length, 0);
  await loader.writeFlash({fileArray: files, flashMode: 'keep', flashFreq: 'keep', flashSize: 'keep', eraseAll: false, compress: true, calculateMD5Hash: md5,
    reportProgress: (i, done, size) => progress((files.slice(0, i).reduce((a, f) => a + f.data.length, 0) + done / size * files[i].data.length) / total)});
}
export const save = (port, progress) => withLoader(port, l => readAll(l, progress));
export const restore = (port, data, progress) => withLoader(port, l => writeAll(l, [{data, address: 0}], progress));
/* The board's saved settings, between these pieces, are left as they are. */
export async function install(port, progress) {
  const get = async name => { const r = await fetch(new URL(name, import.meta.url)); if (!r.ok) throw Error('The program could not be downloaded.'); return r; };
  const {parts} = await (await get('controller.json')).json();
  const files = await Promise.all(parts.map(async p => ({address: p.at, data: new Uint8Array(await (await get(p.file)).arrayBuffer())})));
  parts.forEach((p, i) => { if (md5(files[i].data) !== p.md5) throw Error('The program arrived damaged. Try again.'); });
  return withLoader(port, l => writeAll(l, files, progress));
}
