// TEMPORARY: what happens, and when, as one side of a named pipe ends.
const net = require('net'), at = process.platform === 'win32' ? '\\\\.\\pipe\\bao-ending' : '/tmp/bao-ending', from = Date.now();
const say = (...all) => console.log(Date.now() - from, ...all), watch = (name, s) => { for (const e of ['connect', 'data', 'end', 'finish', 'close', 'error']) s.on(e, (x) => (e === 'data' ? say(name, e, String(x).length) : say(name, e, x?.code ?? ''))); return s; };
const kind = process.argv[2];
const server = net.createServer({ allowHalfOpen: kind === 'half' }, (s) => {
  say('accepted');
  if (kind === 'quiet') { s.on('close', () => say('server close')); return void s.end('ok'); }
  watch('server', s);
  if (kind === 'both') s.end('ok'); else s.on('data', (d) => s.write(d)).on('end', () => s.end());
}).listen(at, () => {
  const c = watch('client', net.connect(at, () => { if (kind === 'both' || kind === 'quiet') c.end(); else { c.write('PING'); c.end(); } }));
  c.on('close', () => { server.close(() => say('server closed')); });
});
setTimeout(() => { say('STUCK', kind); process.exit(1); }, 4000).unref();
