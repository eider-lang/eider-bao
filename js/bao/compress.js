// Compression of what Bao.serve answers, for `compress: true`.
const zlib = require('zlib');
const { Readable, pipeline } = require('stream');
const { promisify } = require('util');

const { BROTLI_OPERATION_FLUSH, BROTLI_PARAM_QUALITY, BROTLI_PARAM_SIZE_HINT, ZSTD_e_flush, Z_SYNC_FLUSH } = zlib.constants;
const LEAST = 1024; // bytes: less than that is not worth it
const TEXT = /^(?:text\/(?!event-stream)|application\/(?:json|javascript|xml|wasm|manifest\+json|x-ndjson|[\w.-]+\+(?:json|xml))|image\/(?:svg\+xml|bmp)|font\/(?:ttf|otf))/i;
// The quickest first: where a client likes several the same, that one is taken.
const WAYS = {
  zstd: { whole: promisify(zlib.zstdCompress), stream: (flush) => zlib.createZstdCompress(flush ? { flush: ZSTD_e_flush } : {}) },
  br: {
    whole: (bytes) => promisify(zlib.brotliCompress)(bytes, { params: { [BROTLI_PARAM_QUALITY]: 4, [BROTLI_PARAM_SIZE_HINT]: bytes.length } }),
    stream: (flush) => zlib.createBrotliCompress({ params: { [BROTLI_PARAM_QUALITY]: 4 }, ...(flush && { flush: BROTLI_OPERATION_FLUSH }) }),
  },
  gzip: { whole: promisify(zlib.gzip), stream: (flush) => zlib.createGzip(flush ? { flush: Z_SYNC_FLUSH } : {}) },
};
const choose = (accept) => {
  const wants = new Map();
  for (const part of accept.toLowerCase().split(',')) {
    const [name, ...parameters] = part.split(';').map((text) => text.trim()), q = parameters.find((text) => text.startsWith('q='));
    wants.set(name, q ? Number(q.slice(2)) || 0 : 1);
  }
  let best, most = 0;
  for (const name in WAYS) {
    const q = wants.get(name) ?? wants.get('*') ?? 0;
    if (q > most) { best = name; most = q; }
  }
  return best;
};
const through = (body, coder) => {
  pipeline(Readable.fromWeb(body), coder, () => {}); // an error of one ends the other, and is told to who reads
  return Readable.toWeb(coder);
};

// The response to send for `response`: the same one, where there is nothing to gain. `take` gives its body.
module.exports = (response, { accept, ranged, head, take, isFile }) => {
  const { status, headers } = response;
  if (response.bodyUsed || status === 206 || headers.has('content-encoding') || headers.has('content-range') || /\bno-transform\b/i.test(headers.get('cache-control') ?? '') || !TEXT.test(headers.get('content-type') ?? '')) return response;
  const out = new Headers(headers), varies = out.get('vary');
  if (varies !== '*' && !/(?:^|,)\s*accept-encoding\s*(?:,|$)/i.test(varies ?? '')) out.append('vary', 'Accept-Encoding');
  const again = (body) => new Response(body, { status, statusText: response.statusText, headers: out });
  const way = ranged || head ? undefined : choose(accept), body = take(response) ?? null;
  const compressed = (body) => {
    out.set('content-encoding', way);
    out.delete('content-length');
    out.delete('accept-ranges');
    const tag = out.get('etag');
    if (tag && !tag.startsWith('W/')) out.set('etag', `W/${tag}`); // the bytes are others
    return again(body);
  };
  if (!way || body === null) return again(body);
  if (isFile(body)) {
    if (!(body.size >= LEAST)) return again(body);
    if (!out.has('last-modified')) out.set('last-modified', new Date(body.lastModified).toUTCString());
    return compressed(through(body.stream(), WAYS[way].stream(false)));
  }
  if (body instanceof ReadableStream) return compressed(through(body, WAYS[way].stream(true)));
  const bytes = typeof body === 'string' ? Buffer.from(body) : body;
  if (bytes.length < LEAST) return again(body);
  return WAYS[way].whole(bytes).then((small) => (small.length < bytes.length ? compressed(small) : again(body)));
};
