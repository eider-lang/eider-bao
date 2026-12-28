// process.binding(name): what old programs take from Node's insides, as far as it is somewhere else too.
const util = require('util');
const { check } = globalThis.__bao_internal, pending = process.execArgv.includes('--pending-deprecation');
const warned = new Set(), warn = (text, code) => { if (pending && !warned.has(code)) { warned.add(code); process.emitWarning(text, 'DeprecationWarning', code); } };
const TYPES = ['isArrayBuffer', 'isArrayBufferView', 'isAsyncFunction', 'isDataView', 'isDate', 'isExternal', 'isMap', 'isMapIterator', 'isNativeError', 'isPromise', 'isRegExp', 'isSet', 'isSetIterator', 'isTypedArray', 'isUint8Array', 'isAnyArrayBuffer'];
const make = {
  __proto__: null,
  util: () => Object.fromEntries(TYPES.map((name) => [name, util.types[name]])),
  uv: () => ({
    errname(number) { warn("Directly calling process.binding('uv').errname(<val>) is being deprecated. Please make sure to use util.getSystemErrorName() instead.", 'DEP0119'); return util.getSystemErrorName(number); },
    ...Object.fromEntries([...util.getSystemErrorMap()].map(([number, [name]]) => [`UV_${name}`, number])),
  }),
  constants: () => { const { constants: { signals, errno, priority, dlopen, UV_UDP_REUSEADDR } } = require('os'); return { os: { UV_UDP_REUSEADDR, dlopen, errno, signals, priority }, fs: { ...require('fs').constants }, crypto: { ...require('crypto').constants }, zlib: { ...require('zlib').constants }, trace: {} }; },
  config: () => ({ ...process.config.variables }),
  natives: () => ({}),
};
const made = { __proto__: null };
module.exports = (name) => {
  warn('process.binding() is deprecated. Please use public APIs instead.', 'DEP0111');
  name = `${name}`;
  if (!make[name]) throw check.make(Error, 'ERR_INVALID_MODULE', `No such module: ${name}`);
  return (made[name] ??= make[name]());
};
