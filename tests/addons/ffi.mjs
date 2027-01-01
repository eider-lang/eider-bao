// node:ffi, with the library that ffi.c makes. What it says of mistakes is what Node 26 says.
import * as ffi from 'node:ffi';
import { strictEqual as same, deepStrictEqual as equal, throws } from 'node:assert';
import { Worker, isMainThread } from 'node:worker_threads';
const sig = (result, ...args) => ({ return: result, arguments: args });
const INTS = sig('int64', 'int8', 'uint8', 'int16', 'uint16', 'int32', 'uint32', 'int64', 'uint64', 'i8', 'i16', 'i32', 'i64');
const MIXED = sig('double', 'int32', 'double', 'float', 'int64', 'double', 'uint8', 'string', 'float', 'int32', 'int32', 'int8', 'double', 'double', 'double', 'double', 'float');
const { lib, functions: c } = ffi.dlopen(process.argv[2], {
  ints: INTS, mixed: MIXED, floats: sig('f64', 'f32', 'f64', 'f32', 'f64', 'f32', 'f64', 'f32', 'f64', 'f32', 'f32', 'f64'), half: sig('float', 'float'), low: sig('int8', 'int32'), most: sig('uint64'), nothing: {},
  back: sig('double', 'function'), backInts: sig('int64', 'function'), backFloat: sig('float', 'function'),
});
const code = (name, message) => ({ code: name, message });

// Calls, with more than there are registers for
const whole = [-1, 2, -3, 4, -5, 6, -7n, 8, -9, 10, -11, 12], sum = (values) => values.reduce((all, one, i) => all + Number(one) * (i + 1), 0);
same(c.ints(...whole), BigInt(sum(whole)));
const parts = [1.5, 2.25, 3.5, 4.25, 5.5, 6.25, 7.5, 8.25, 9.5, 10.5, 11.25];
same(c.floats(...parts), sum(parts));
const both = [-1, 2.5, 3.5, -4, 5.5, 6, 'g', 8.5, -9, 10, -11, 12.5, 13.5, 14.5, 15.5, 16.5], asNumbers = both.map((one) => (one === 'g' ? 103 : one));
same(c.mixed(...both), sum(asNumbers));
same(c.mixed(...both.with(6, Buffer.from('g'))), sum(asNumbers));
equal([c.half(3), c.low(200), c.most(), c.nothing(), c.half.name, c.ints.length], [1.5, -56, 2n ** 64n - 1n, undefined, 'half', 12]);

// Calls from C
const seen = [], called = lib.registerCallback({ ...MIXED, arguments: MIXED.arguments.with(6, 'pointer') }, (...args) => { seen.push(args.with(6, ffi.toString(args[6]))); return 0.5; });
equal([c.back(called), seen], [0.5, [both.with(3, -4n)]]);
same(c.backInts(lib.registerCallback(INTS, (...args) => { equal(args, whole.with(7, 8n).with(11, 12n)); return -5n; })), -5n);
same(c.backFloat(lib.registerCallback(sig('float', 'float'), (x) => c.half(x))), 2); // and into C again
let times = 0;
throws(() => c.backFloat(lib.registerCallback(sig('float', 'float'), () => { times++; throw new Error('mine'); })), { message: 'mine' });
same(times, 1);
throws(() => c.backFloat(lib.registerCallback(sig('float', 'float'), () => 'x')), code('ERR_INVALID_ARG_VALUE', 'Callback returned invalid value for declared FFI type'));
lib.refCallback(called); lib.unrefCallback(called); lib.unregisterCallback(called);
throws(() => lib.unregisterCallback(called), code('ERR_INVALID_ARG_VALUE', 'Callback not found'));
for (let i = 0; i < 2000; i++) lib.unregisterCallback(lib.registerCallback(() => {}));

// Mistakes
const bad = (text, run) => throws(run, code('ERR_INVALID_ARG_VALUE', text));
bad('Invalid argument count: expected 1, got 2', () => c.half(1, 2));
for (const value of [2 ** 31, 1.5, '1', 1n, NaN, true]) bad('Argument 0 must be an int32', () => c.low(value));
bad('Argument 0 must be a float', () => c.half('1'));
bad('Argument 1 must be a uint8', () => c.ints(...whole.with(1, -1)));
bad('Argument 6 must be an int64', () => c.ints(...whole.with(6, 2n ** 63n)));
bad('Argument 7 must be a uint64', () => c.ints(...whole.with(7, -1n)));
bad('Argument 0 must be a buffer, an ArrayBuffer, a string, or a bigint', () => c.back({}));
bad('Argument 0 must be a non-negative pointer bigint', () => c.back(-1n));
bad('Unsupported FFI type: int99', () => lib.getFunction('back', sig('int99')));
bad('Function half was already requested with a different signature', () => lib.getFunction('half', {}));
same(lib.getFunction('half', sig('f32', 'f32')), c.half);
throws(() => lib.getSymbol('no_such'), { code: 'ERR_FFI_CALL_FAILED' });
throws(() => ffi.dlopen('/no/such'), { code: 'ERR_FFI_CALL_FAILED' });

// Memory
const room = Buffer.alloc(16), at = ffi.getRawPointer(room);
ffi.setInt32(at, 4, -2); ffi.setFloat64(at, 8, 1.5); ffi.exportString('né', at, 4);
equal([room.readInt32LE(4), ffi.getFloat64(at, 8), ffi.getUint32(at, 4), ffi.toString(at), ffi.toString(0n)], [-2, 1.5, 2 ** 32 - 2, 'né', null]);
const copy = ffi.toBuffer(at, 2), view = ffi.toBuffer(at, 2, false);
room[0] = 65;
equal([String(copy), view[0], String(ffi.toBuffer(0n, 0))], ['n\xc3'.slice(0, 1) + '\ufffd', 65, '']);
bad('Value must be an int8', () => ffi.setInt8(at, 0, 200));
bad('The offset must be a non-negative integer', () => ffi.getInt8(at, -1));
throws(() => ffi.getInt8(0n), code('ERR_FFI_INVALID_POINTER', 'Cannot dereference a null pointer'));
throws(() => ffi.exportString('hello', at, 3), code('ERR_OUT_OF_RANGE', 'The value of "len" is out of range. It must be >= 6. Received 3'));

const { half } = c;
{ using again = ffi.dlopen(process.argv[2], { half: sig('float', 'float') }); same(again.functions.half(4), 2); }
lib.close(); lib.close();
throws(() => half(1), code('ERR_FFI_LIBRARY_CLOSED', 'Library is closed'));
if (isMainThread) new Worker(new URL(import.meta.url), { argv: [process.argv[2]] }).on('exit', (number) => same(number, 0));
console.log('ok');
