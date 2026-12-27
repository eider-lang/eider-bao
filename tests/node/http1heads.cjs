// A request must be read alike however it comes: whole, which host/http1.cpp reads, and in two pieces, which
// js/bao/http1.js reads by itself. The heads are made up, most of them with something wrong.
const { HTTPParser } = require('_http_common');
const read = (text, cut) => { const out = []; const p = new HTTPParser(); p.initialize(HTTPParser.REQUEST, undefined, 0, false); p[2] = (...a) => { out.push(a); return 0; }; p[3] = (b) => { out.push(String(b)); }; p[4] = () => { out.push('done'); };
  const b = Buffer.from(text, 'latin1'); let r = p.execute(cut ? b.subarray(0, cut) : b); if (cut && !(r instanceof Error)) r = p.execute(b.subarray(cut)); return JSON.stringify([out, r instanceof Error ? r.code : 'ok']); };
const names = ['Host', 'Content-Length', 'connection', 'Upgrade', 'Transfer-Encoding', 'X-\xe9', 'a b', '', 'Accept', 'X_1'], values = ['x', ' 5', '5', ' close', 'keep-alive', ' upgrade', 'chunked', ' \t v \t', '', ' a\x01', ' \xff\x80', 'a\nb', 'a\rb', ' h2c , websocket'];
const methods = ['GET', 'POST', 'PATCH', 'DELETE', 'CONNECT', 'get', 'M-SEARCH', 'OPTIONS', 'HEAD', 'PUT', 'BREW'], urls = ['/', '/a?b=c', '*', 'http://h/', '', '/\xe9', '/ x', '/\x7f'], versions = ['HTTP/1.1', 'HTTP/1.0', 'HTTP/2.0', 'HTTP/1.2', 'http/1.1', 'HTTP/1.1 ', '']; const eol = ['\r\n', '\r\n', '\r\n', '\r\n', '\r\n', '\r\n', '\r\n', '\n', '\r'];
let seed = 7; const pick = (l) => l[(seed = (seed * 1103515245 + 12345) & 0x7fffffff, seed >> 8) % l.length], often = (l) => (pick([0, 1, 2]) ? l[0] : pick(l));
let bad = 0;
for (let i = 0; i < 20000; i++) { let t = `${often(methods)} ${often(urls)} ${often(versions)}${pick(eol)}`; for (let k = pick([0, 1, 2, 3, 4]); k > 0; k--) t += `${pick(names)}:${pick(values)}${pick(eol)}`; t += pick(eol) + pick(['', 'hello', 'hello world']);
  const a = read(t), b = read(t, 3); if (a !== b && bad++ < 5) console.log(JSON.stringify(t), '\n ', a, '\n ', b); }
console.log("read differently:", bad);
