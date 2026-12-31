// fetch and WebSocket over TLS 1.2 and 1.3: whom they reach and whom they refuse.
import { execFileSync, spawn } from 'node:child_process';
import { createHash } from 'node:crypto';
import { once } from 'node:events';
import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import http2 from 'node:http2';
import https from 'node:https';
import { createServer } from 'node:net';
import tls from 'node:tls';
import { gzipSync } from 'node:zlib';

if (process.argv[2]) { // with NODE_EXTRA_CA_CERTS
  console.log(await fetch(process.argv[2]).then((r) => r.text(), (e) => e.cause.code));
  console.log(await new Promise((done) => { const s = new WebSocket(process.argv[2].replace('https', 'wss')); s.onmessage = (e) => { done(e.data); s.close(); }; s.onerror = () => done('error'); }));
  process.exit();
}
const at = mkdtempSync('/tmp/bao-fetch-tls-');
const openssl = (...given) => execFileSync('openssl', given, { stdio: ['ignore', 'pipe', 'ignore'] });
const file = (name) => `${at}/${name}`, read = (name) => readFileSync(file(name), 'utf8');
openssl('req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-days', '3', '-subj', '/CN=the authority', '-keyout', file('ca.key'), '-out', file('ca.crt'));
const make = (name, kind, names, ...more) => {
  openssl('req', '-new', '-newkey', ...kind, '-nodes', '-subj', `/CN=${name}`, '-keyout', file(`${name}.key`), '-out', file(`${name}.csr`));
  writeFileSync(file(`${name}.ext`), `subjectAltName=${names}\n`);
  openssl('x509', '-req', '-in', file(`${name}.csr`), '-CA', file('ca.crt'), '-CAkey', file('ca.key'), '-CAcreateserial', '-extfile', file(`${name}.ext`), '-out', file(`${name}.crt`), ...(more.length ? more : ['-days', '2']));
  return { key: read(`${name}.key`), cert: read(`${name}.crt`) };
};
const RSA = ['rsa:2048'], EC = ['ec', '-pkeyopt', 'ec_paramgen_curve:P-256'];
// OpenSSL 4 refuses 0 days, and those before 3.4 have no dates.
const expired = () => {
  const old = (...more) => make('old', RSA, 'DNS:localhost', ...more);
  try { return old('-days', '0'); } catch { return old('-not_before', '20190101000000Z', '-not_after', '20200101000000Z'); }
};
const good = make('good', RSA, 'DNS:localhost,IP:127.0.0.1'), curve = make('curve', EC, 'DNS:localhost'), other = make('other', EC, 'DNS:other.test'), old = expired(); // at once
writeFileSync(file('own.cnf'), '[req]\ndistinguished_name = name\n[name]\n'); // the usual one has extensions, which would be there twice
openssl('req', '-x509', '-config', file('own.cnf'), '-newkey', 'rsa:2048', '-nodes', '-days', '3', '-subj', '/CN=localhost', '-addext', 'subjectAltName=DNS:localhost', '-addext', 'basicConstraints=critical,CA:FALSE', '-keyout', file('own.key'), '-out', file('own.crt'));
const own = { key: read('own.key'), cert: read('own.crt') }, ca = read('ca.crt');
const only = (version) => ({ minVersion: version, maxVersion: version });

const big = 'some text to pack '.repeat(100000);
const answer = async (q, r) => {
  let size = 0;
  for await (const piece of q) size += piece.length;
  const what = `${q.httpVersion} ${(q.socket ?? q.stream.session.socket).getProtocol()} ${q.method} ${size}`;
  if (q.url === '/big') return r.end(big);
  if (q.url === '/packed') { r.setHeader('content-encoding', 'gzip'); return r.end(gzipSync(big)); }
  if (q.url === '/slowly') { for (let i = 0; i < 5; i++) { r.write(`${i} `); await new Promise((d) => setTimeout(d, 5)); } return r.end('over'); }
  if (q.url === '/who') return r.end(String(q.socket.getPeerCertificate().subject?.CN));
  if (q.url === '/away') { r.writeHead(302, { location: '/there' }); return r.end(); }
  r.end(what);
};
await new Promise((done) => setTimeout(done, 1100)); // until `old` has expired
const servers = [];
const start = async (server) => { servers.push(server); server.listen(0, '127.0.0.1'); server.on('tlsClientError', () => {}); await once(server, 'listening'); return `https://localhost:${server.address().port}`; };
const get = async (url, options = { tls: { ca } }) => {
  try { const r = await fetch(url, options); return `${r.status} ${await r.text()}`; } catch (e) { return `${e.message}: ${e.cause?.code ?? e.cause?.message}`; }
};

for (const version of ['TLSv1.2', 'TLSv1.3']) {
  console.log(`== ${version}`);
  const upgrade = (server) => server.on('upgrade', (q, socket) => {
    socket.on('error', () => {});
    socket.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${createHash('sha1').update(`${q.headers['sec-websocket-key']}258EAFA5-E914-47DA-95CA-C5AB0DC85B11`).digest('base64')}\r\n\r\n`);
    socket.write(Buffer.concat([Buffer.from([0x81, 7]), Buffer.from(socket.getProtocol())]));
  });
  const url = await start(upgrade(https.createServer({ ...good, ...only(version) }, answer)));
  console.log('rsa:', await get(`${url}/`));
  console.log('ip address:', await get(url.replace('localhost', '127.0.0.1')));
  console.log('ecdsa:', await get(await start(https.createServer({ ...curve, ...only(version) }, answer))));
  const two = await start(http2.createSecureServer({ ...good, ...only(version), allowHTTP1: true }, answer));
  console.log('http/2:', await get(two), '|', (await Promise.all(Array.from({ length: 30 }, (_, i) => get(two, { method: 'POST', body: 'x'.repeat(i * 5000), tls: { ca } })))).map((t) => t.split(' ').at(-1)).join() === Array.from({ length: 30 }, (_, i) => i * 5000).join());
  console.log('upload:', await get(url, { method: 'POST', body: 'y'.repeat(5000000), tls: { ca } }));
  for (const [name, at] of [['http/1.1', url], ['http/2', two]]) console.log(name, 'big, packed:', (await get(`${at}/big`)) === `200 ${big}`, (await get(`${at}/packed`)) === `200 ${big}`, '| slowly:', await get(`${at}/slowly`), '| redirect:', await get(`${at}/away`));
  console.log('at once:', new Set(await Promise.all(Array.from({ length: 40 }, () => get(`${url}/big`)))).size);
  console.log('stranger:', await get(url, {}));
  console.log('anybody:', await get(url, { tls: { rejectUnauthorized: false } }));
  console.log('stranger again:', await get(url, {}));
  const wrong = await start(https.createServer({ ...other, ...only(version) }, answer));
  console.log('another name:', await get(wrong), '| by address:', await get(wrong.replace('localhost', '127.0.0.1')), '| anybody:', await get(wrong, { tls: { rejectUnauthorized: false } }));
  console.log('expired:', await get(await start(https.createServer({ ...old, ...only(version) }, answer))));
  const self = await start(https.createServer({ ...own, ...only(version) }, answer));
  console.log('signs itself:', await get(self, {}), '| trusted:', await get(self, { tls: { ca: own.cert } }));
  const asks = await start(https.createServer({ ...good, ...only(version), ca, requestCert: true, rejectUnauthorized: true }, answer));
  console.log('asks who:', await get(`${asks}/who`, { tls: { ca, cert: curve.cert, key: curve.key } }), '| nobody:', (await get(asks)).startsWith('fetch failed'));
  // A server that hangs up without saying so: the end of an answer without a length.
  const rude = await start(tls.createServer({ ...good, ...only(version) }, (socket) => { socket.on('error', () => {}); socket.once('data', () => { socket.write('HTTP/1.1 200 OK\r\n\r\nall of it'); setTimeout(() => socket._handle ? socket.destroy() : 0, 30); }); }));
  console.log('rude:', await get(rude));
  for (const [name, env] of [['extra authorities:', { NODE_EXTRA_CA_CERTS: file('ca.crt') }], ['without:', {}]]) {
    const one = spawn(process.execPath, [process.argv[1], url], { env: { ...process.env, ...env } });
    let text = '';
    one.stdout.on('data', (d) => { text += d; });
    await once(one, 'close');
    console.log(name, text.trim().replace('\n', ' | WebSocket: '));
  }
}
console.log('== others');
console.log('TLS 1.1:', (await get(await start(https.createServer({ ...good, ...only('TLSv1.1'), ciphers: 'ALL:@SECLEVEL=0' }, answer)))).replace(/:.*/, ''));

const plain = createServer((socket) => { socket.on('error', () => {}); socket.once('data', () => socket.end('HTTP/1.1 400 Bad Request\r\n\r\n')); });
plain.listen(0, '127.0.0.1'); await once(plain, 'listening');
console.log('not TLS:', (await get(`https://localhost:${plain.address().port}`)).replace(/:.*/, ''));
const mute = createServer((socket) => socket.on('error', () => {}));
mute.listen(0, '127.0.0.1'); await once(mute, 'listening');
const started = performance.now();
await fetch(`https://localhost:${mute.address().port}`, { signal: AbortSignal.timeout(100) }).catch((e) => console.log('no answer:', e.name, performance.now() - started < 2000));
console.log('bad authorities:', await get(await start(https.createServer(good, answer)), { tls: { ca: 'nothing' } }));
rmSync(at, { recursive: true });
process.exit();
