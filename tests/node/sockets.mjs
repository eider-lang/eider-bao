// What node:net's sockets do beyond sending bytes: addresses, a socket used twice, resets, names
// looked up by the program, buffers of its own, and servers that turn connections away.
import net from 'node:net';
import { createHash, randomBytes } from 'node:crypto';
import { once } from 'node:events';
const listening = async (server, ...args) => { server.listen(...args); await once(server, 'listening'); return server.address().port; };

let heard;
const reset = new Promise((resolve) => { heard = resolve; });
const echo = net.createServer((socket) => socket.on('error', (error) => heard(error.code)).pipe(socket));
const port = await listening(echo, 0, '127.0.0.1');

const again = new net.Socket();
for (const word of ['once', 'twice']) {
  again.connect(port, '127.0.0.1');
  await once(again, 'connect');
  console.log(again.address().port === again.localPort, again.localAddress, again.remoteAddress, again.remotePort === port);
  again.end(word);
  console.log(String((await once(again, 'data'))[0]), again.bytesWritten);
  await once(again, 'close');
}

const lookup = (host, options, callback) => { console.log('asked for', host, options.all); callback(null, [{ address: '::1', family: 6 }, { address: '127.0.0.1', family: 4 }]); };
const named = net.connect({ host: 'some.example', port, lookup });
await once(named, 'connect');
console.log(named.autoSelectFamilyAttemptedAddresses.map((one) => one.replace(port, 'port')), named.remoteAddress);
named.setNoDelay(true).setKeepAlive(true, 1000).setTypeOfService(16);
named.resetAndDestroy();
console.log('the server hears', await reset);

const near = net.connect({ host: '127.0.0.1', port, localAddress: '127.0.0.2' });
await once(near, 'connect');
console.log('from', near.localAddress);
near.destroy();

const pieces = [], buffer = Buffer.alloc(4);
const own = net.connect({ host: '127.0.0.1', port, onread: { buffer, callback: (size, from) => { pieces.push(from.toString('latin1', 0, size)); } } });
own.end('0123456789');
await once(own, 'close');
console.log(pieces.join('|'));

const blockList = new net.BlockList();
blockList.addSubnet('127.0.0.0', 8);
console.log((await once(net.connect({ host: '127.0.0.1', port, blockList }), 'error'))[0].code);
const closed = net.createServer({ blockList }, () => console.log('never'));
const refused = net.connect(await listening(closed, 0, '127.0.0.1'), '127.0.0.1');
await once(refused.resume(), 'close');
closed.close();

const full = net.createServer(() => {});
full.maxConnections = 0;
full.on('drop', ({ remoteAddress, localPort }) => console.log('dropped', remoteAddress, localPort === full.address().port));
await once(net.connect(await listening(full, 0, '127.0.0.1'), '127.0.0.1').resume(), 'close');
full.close();

// What is more than the system takes at once comes back whole, from a reader that pauses too, and while the
// program always has an immediate waiting.
const whole = (size, slow) => new Promise((done, fail) => {
  const data = randomBytes(size), hash = (bytes) => createHash('sha256').update(bytes).digest('hex'), got = [];
  const c = net.connect(port, '127.0.0.1').on('error', fail);
  c.on('data', (piece) => { got.push(piece); if (slow && got.length % 3 === 0) { c.pause(); setTimeout(() => c.resume(), 1); } });
  c.on('close', () => done(hash(Buffer.concat(got)) === hash(data)));
  for (let at = 0; at < size; at += 300000) c.write(data.subarray(at, at + 300000));
  c.end();
});
let busy = true;
const goOn = () => { if (busy) setImmediate(goOn); };
goOn();
console.log(await Promise.all([whole(8e6, true), whole(8e6), whole(1), whole(65536), whole(65537, true)]));
busy = false;
// Every way to end one, some before they are connected.
await Promise.all(Array.from({ length: 150 }, (_, i) => new Promise((done) => {
  const c = net.connect(port, '127.0.0.1', () => { c.write('x'.repeat(i)); if (i % 3 === 0) c.destroy(); else if (i % 3 === 1) c.resetAndDestroy(); else c.end(); });
  c.resume().on('error', () => {}).on('close', done);
  if (i % 25 === 7) c.destroy();
})));
// A write that waits hears that the connection is given up, and one that nobody reads keeps no program alive.
const stuck = net.createServer((socket) => socket.pause());
const giving = net.connect(await listening(stuck, 0, '127.0.0.1'), '127.0.0.1').on('error', () => {});
const told = new Promise((done) => giving.write(Buffer.alloc(3e7), () => done(giving.destroyed)));
setTimeout(() => giving.destroy(), 20);
console.log('given up', await told);
stuck.close();
echo.close();

// Text goes out in its encoding, and is counted in bytes: while connecting, in one piece, and in several.
const counting = net.createServer((socket) => {
  const pieces = [];
  socket.on('data', (piece) => pieces.push(piece)).on('end', () => socket.end(Buffer.concat(pieces).toString('hex')));
});
const counted = net.connect(await listening(counting, 0, '127.0.0.1'), '127.0.0.1');
for (const [text, encoding] of [['é€', 'latin1'], ['é€💳\ud800'], ['é', 'utf16le'], ['6162', 'hex']]) counted.write(text, encoding);
console.log(counted.bytesWritten);
await once(counted, 'connect');
counted.cork();
counted.write('ü');
counted.write('ü', 'latin1');
console.log(counted.bytesWritten);
counted.uncork();
counted.end('x'.repeat(5));
console.log(String((await once(counted, 'data'))[0]), counted.bytesWritten);
counting.close();

// It never answers, and the program does not wait for it.
const lost = net.connect(80, '10.255.255.1').on('error', () => {});
setTimeout(() => lost.destroy(), 20);
for (const wrong of [() => net.connect(65536), () => net.connect({}), () => net.createServer().listen({ port: -1 }), () => net.connect({ port: 1, localAddress: 'here' })]) try { wrong(); } catch (error) { console.log(error.code); }

// What is an IP address, and what is not.
const texts = ['127.0.0.1', '01.2.3.4', '1.2.3', '1.2.3.4.', '256.1.1.1', '1.2.3.4.5', ' 1.2.3.4', '1.2.3.4\n', '::', '::1', '1::', ':1', '1:', ':::', '1::2::3', '2001:252::1::2008:6', '1:2:3:4:5:6:7:8', '1:2:3:4:5:6:7', '1:2:3:4:5:6:7:8:9', '1:2:3:4:5:6:7::', '::2:3:4:5:6:7:8', '1::3:4:5:6:7:8', '1:2:3:4::5:6:7:8',
  '::ffff:1.2.3.4', '::1.2.3.4', '1:2:3:4:5:6:1.2.3.4', '1:2:3:4:5:6:7:1.2.3.4', '1.2.3.4::', '::1.2.3.4:5', '::01.2.3.4', '12345::', 'g::', 'fe80::1%eth0', 'fe80::1%', '::1%a b', '[::1]', '', 'x', 0, null, undefined];
for (const text of texts) console.log(JSON.stringify(text), net.isIP(text), net.isIPv4(text), net.isIPv6(text));
