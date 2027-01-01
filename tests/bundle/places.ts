// Where errors say they are from, once this is built with a source map (run.sh)
interface Size { width: number }

class Wrong extends Error {}
function check(size: Size): never {
  throw new Wrong(`not ${size.width}`);
}
const places = (stack: unknown) => String(stack).split('\n').map((line) => line.replace(/^.*[@(\/]([\w.]+:\d+):\d+\)?$/, '$1')).join(' ');
try { check({ width: 1 }); } catch (error: any) {
  console.log(places(error.stack), error.line, error.sourceURL.split('/').slice(-2).join('/'), Object.keys(error).length);
}
const holder: { stack?: string } = {};
Error.captureStackTrace(holder);
console.log(places(holder.stack));
process.setSourceMapsEnabled(false);
console.log(places(new Error('as it runs').stack) === 'places.ts:17');
process.setSourceMapsEnabled(true);
check({ width: 2 });
