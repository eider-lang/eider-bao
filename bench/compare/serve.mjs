// The same answers from each runtime's own server, or from node:http with `node` as the argument.
const port = 8087, hostname = '127.0.0.1';
const answer = async (request) => (request.method === 'POST' ? Response.json({ got: (await request.json()).items.length }) : new Response('hello ' + new URL(request.url).pathname));
if (process.argv[2] === 'node' || !(globalThis.Bao || globalThis.Bun || globalThis.Deno)) {
  const { createServer } = await import('node:http');
  createServer((request, response) => {
    if (request.method !== 'POST') return response.writeHead(200, { 'content-type': 'text/plain;charset=utf-8' }).end('hello ' + request.url);
    const parts = [];
    request.on('data', (part) => parts.push(part)).on('end', () => response.writeHead(200, { 'content-type': 'application/json' }).end(JSON.stringify({ got: JSON.parse(Buffer.concat(parts)).items.length })));
  }).listen(port, hostname);
} else if (globalThis.Bao) Bao.serve({ port, hostname, fetch: answer });
else if (globalThis.Bun) Bun.serve({ port, hostname, fetch: answer });
else Deno.serve({ port, hostname, onListen() {} }, answer);
