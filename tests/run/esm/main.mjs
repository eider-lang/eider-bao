import { answer } from './lib.mjs';
import data from './data.json' with { type: 'json' };
console.log('esm import:', answer);
const { double } = await import('./lib.mjs');
console.log('dynamic import and top-level await:', double(5));
console.log('json module:', data);
console.log('import.meta:', import.meta.filename.endsWith('/tests/run/esm/main.mjs'), import.meta.url.startsWith('file:///'));
console.log(['./lib.mjs', './none.js', 'node:fs', 'fs'].map((one) => import.meta.resolve(one).replace(new URL('.', import.meta.url).href, '')));
