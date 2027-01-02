// Programs that this one starts: messages, a further stream, a socket that is handed over, and a cluster behind one port.
const { fork } = require('child_process'), cluster = require('cluster'), http = require('http'), net = require('net'), fs = require('fs');
const [, , role] = process.argv;
if (role === 'child') {
  fs.writeSync(4, 'on 4');
  process.on('message', (message, socket) => { if (socket) socket.end('handed over'); else process.send({ back: message }); });
} else if (!cluster.isPrimary) {
  const { id } = cluster.worker;
  const plain = http.createServer((request, response) => response.end(String(id))).listen(0, () => {
    let taken;
    try { Bao.serve({ port: plain.address().port, fetch() {} }); } catch ({ code }) { taken = code; }
    const fetch = async () => { await new Promise((done) => setTimeout(done, 20)); return new Response(String(id)); };
    process.send({ plain: plain.address().port, bao: Bao.serve({ port: 0, fetch }).port, taken });
  });
} else {
  const child = fork(__filename, ['child'], { stdio: ['inherit', 'inherit', 'inherit', 'ipc', 'pipe'] });
  child.stdio[4].once('data', (data) => {
    console.log(String(data));
    child.send({ text: 'é\n' });
    child.once('message', (message) => {
      console.log(JSON.stringify(message));
      const server = net.createServer((socket) => { child.send('take it', socket); server.close(); }).listen(0, '127.0.0.1', () => {
        net.connect(server.address().port, '127.0.0.1').on('data', (data) => console.log(String(data))).on('close', () => { child.disconnect(); workers(); });
      });
    });
  });
}
const workers = () => {
  let ready = 0;
  for (let i = 0; i < 2; i++) cluster.fork().on('message', async ({ plain, bao, taken }) => {
    if (++ready < 2) return;
    const ask = (port = plain) => new Promise((done) => http.get({ port, host: '127.0.0.1', agent: false }, (response) => response.on('data', (data) => done(String(data)))));
    console.log([await ask(), await ask()].sort().join(' '));
    // Both answer on the port of Bao.serve, and no connection is lost.
    const all = (await Promise.all(Array.from({ length: 100 }, () => ask(bao)))).sort();
    console.log(taken, all.length, [...new Set(all)].join(' '));
    cluster.disconnect();
  });
};
