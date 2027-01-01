// node:ffi: functions of shared libraries, called from JavaScript. host/ffi.cpp makes the calls.
const { check } = globalThis.__bao_internal;
const [OPEN, SYMBOL, WRAP, CLOSE, REGISTER, UNREGISTER, READ, WRITE, ADDRESS, VIEW, TEXT, COPY, MAY] = Array.from({ length: 13 }, (_, i) => i);
const wrong = (text) => check.make(TypeError, 'ERR_INVALID_ARG_VALUE', text), wrongType = (text) => check.make(TypeError, 'ERR_INVALID_ARG_TYPE', text);
const closed = () => check.make(Error, 'ERR_FFI_LIBRARY_CLOSED', 'Library is closed');
const noPointer = (text) => check.make(Error, 'ERR_FFI_INVALID_POINTER', text);

// ---- Types: each name's letter in host/ffi.cpp
const LETTERS = {
  __proto__: null, void: 'v', char: 'k', bool: 'C', int8: 'c', i8: 'c', uint8: 'C', u8: 'C', int16: 's', i16: 's', uint16: 'S', u16: 'S', int32: 'i', i32: 'i', uint32: 'I', u32: 'I',
  int64: 'l', i64: 'l', uint64: 'L', u64: 'L', float: 'f', float32: 'f', f32: 'f', double: 'd', float64: 'd', f64: 'd',
  pointer: 'p', ptr: 'p', string: 'p', str: 'p', buffer: 'p', arraybuffer: 'p', function: 'p',
};
const types = {
  __proto__: null, VOID: 'void', POINTER: 'pointer', BUFFER: 'buffer', ARRAY_BUFFER: 'arraybuffer', FUNCTION: 'function', BOOL: 'bool', CHAR: 'char', STRING: 'string', FLOAT: 'float', DOUBLE: 'double',
  INT_8: 'int8', UINT_8: 'uint8', INT_16: 'int16', UINT_16: 'uint16', INT_32: 'int32', UINT_32: 'uint32', INT_64: 'int64', UINT_64: 'uint64', FLOAT_32: 'float32', FLOAT_64: 'float64',
};
const letter = (type, what) => {
  if (typeof type !== 'string') throw wrongType(`${what} must be a string`);
  return LETTERS[type] ?? (() => { throw wrong(`Unsupported FFI type: ${type}`); })();
};
// A signature as letters, the result first.
const lettersOf = (signature, name, whole = 'Function signature') => {
  if (signature === null || typeof signature !== 'object') throw wrongType(`${whole} must be an object`);
  const { return: result, arguments: args } = signature;
  let out = result === undefined ? 'v' : letter(result, `Return value type of function ${name}`);
  if (args === undefined) return out;
  if (!Array.isArray(args)) throw wrongType(`Arguments list of function ${name} must be an array`);
  for (let i = 0; i < args.length; i++) {
    const one = letter(args[i], `Argument ${i} of function ${name}`);
    if (one === 'v') throw wrong(`Argument ${i} of function ${name} must not be 'void'; use an empty array for no-argument functions`);
    out += one;
  }
  return out;
};
const callable = (pointer, call) => Object.defineProperty(call, 'pointer', { value: pointer, enumerable: true, configurable: true, writable: true });

// ---- Files of Eider: core/native.ei writes the code that calls this, with the library it made and its functions' types.
const ofEider = (path, functions) => {
  const id = __bao_ffi(OPEN, path), out = { __proto__: null };
  for (const name in functions) out[name] = __bao_ffi(WRAP, id, __bao_ffi(SYMBOL, id, `eider_${name}`), functions[name], name);
  return out;
};

// ---- Libraries
class DynamicLibrary {
  #id; #path; #functions = { __proto__: null }; #letters = new Map(); #symbols = { __proto__: null };
  constructor(path) {
    if (path !== null && typeof path !== 'string') throw wrongType('Library path must be a string or null');
    if (path?.includes('\0')) throw wrong('Library path must not contain null bytes');
    if (path === null && process.platform === 'win32') throw wrong('Opening the current process is not supported on Windows');
    this.#id = __bao_ffi(OPEN, path);
    this.#path = path ?? '';
    for (const name of ['path', 'symbols']) Object.defineProperty(this, name, { get: () => (name === 'path' ? this.#path : this.getSymbols()), enumerable: true, configurable: true });
  }
  #open() { if (!this.#id) throw closed(); return this.#id; }
  get functions() { return this.getFunctions(); }
  close() {
    __bao_ffi(MAY);
    if (!this.#id) return;
    __bao_ffi(CLOSE, this.#id);
    this.#id = 0;
    this.#functions = { __proto__: null };
    this.#symbols = { __proto__: null };
  }
  [Symbol.dispose]() { this.close(); }
  getSymbol(name) {
    const id = this.#open();
    if (typeof name !== 'string') throw wrongType('Symbol name must be a string');
    if (name.includes('\0')) throw wrong('Symbol name must not contain null bytes');
    return (this.#symbols[name] ??= __bao_ffi(SYMBOL, id, name));
  }
  getSymbols() { this.#open(); return { __proto__: null, ...this.#symbols }; }
  getFunction(name, signature) {
    const id = this.#open();
    if (typeof name !== 'string') throw wrongType('Function name must be a string');
    const letters = lettersOf(signature, name), known = this.#letters.get(name);
    if (known !== undefined) {
      if (known !== letters) throw wrong(`Function ${name} was already requested with a different signature`);
      return this.#functions[name];
    }
    const pointer = this.getSymbol(name), call = callable(pointer, __bao_ffi(WRAP, id, pointer, letters, name));
    this.#letters.set(name, letters);
    return (this.#functions[name] = call);
  }
  getFunctions(definitions) {
    this.#open();
    if (definitions === undefined) return { __proto__: null, ...this.#functions };
    if (definitions === null || typeof definitions !== 'object') throw wrongType('Functions signatures must be an object');
    const out = { __proto__: null };
    for (const name of Object.keys(definitions)) out[name] = this.getFunction(name, definitions[name]);
    return out;
  }
  toFunction(pointer, signature) {
    const id = this.#open();
    if (typeof pointer !== 'bigint') throw wrongType('Function pointer must be a bigint');
    if (pointer <= 0n || pointer >= 1n << 64n) throw wrong('Invalid function pointer');
    return callable(pointer, __bao_ffi(WRAP, id, pointer, lettersOf(signature, 'anonymous'), ''));
  }
  registerCallback(signature, callback) {
    const id = this.#open();
    if (arguments.length < 2) { callback = signature; signature = {}; if (typeof callback !== 'function') throw wrongType('First argument must be a function or a signature object'); }
    if (typeof callback !== 'function') throw wrongType('Second argument must be a function');
    return __bao_ffi(REGISTER, id, callback, lettersOf(signature, 'callback', 'Callback signature'));
  }
  #find(pointer, only) {
    const id = this.#open();
    if (typeof pointer !== 'bigint') throw wrongType('The first argument must be a bigint');
    if (!__bao_ffi(UNREGISTER, id, pointer, only)) throw wrong('Callback not found');
  }
  unregisterCallback(pointer) { this.#find(pointer, false); }
  // A callback is never collected before its library is closed, so both only look whether it is there.
  refCallback(pointer) { this.#find(pointer, true); }
  unrefCallback(pointer) { this.#find(pointer, true); }
}
const dlopen = (path, definitions) => {
  const lib = new DynamicLibrary(path);
  try { return { lib, functions: definitions === undefined ? { __proto__: null } : lib.getFunctions(definitions), [Symbol.dispose]() { lib.close(); } }; } catch (error) { lib.close(); throw error; }
};

// ---- Memory
const MOST = (1n << 64n) - 1n;
const isPointer = (pointer, what = 'The pointer') => {
  if (typeof pointer !== 'bigint') throw wrongType(`${what} must be a bigint`);
  if (pointer < 0n || pointer > MOST) throw wrong(`${what} must be a non-negative bigint that fits a pointer`);
};
const whole = (value, what) => { if (!Number.isSafeInteger(value) || value < 0) throw wrong(`The ${what} must be a non-negative integer`); };
const place = (pointer, offset) => {
  __bao_ffi(MAY);
  isPointer(pointer);
  whole(offset, 'offset');
  if (pointer === 0n) throw noPointer('Cannot dereference a null pointer');
};
const access = {};
for (const name of ['Int8', 'Uint8', 'Int16', 'Uint16', 'Int32', 'Uint32', 'Int64', 'Uint64', 'Float32', 'Float64']) {
  const type = LETTERS[name.toLowerCase()];
  Object.assign(access, {
    [`get${name}`](pointer, offset = 0) { place(pointer, offset); return __bao_ffi(READ, pointer, type, offset); },
    [`set${name}`](pointer, offset, value) {
      if (arguments.length < 2) throw wrong('Expected an offset argument');
      if (arguments.length < 3) throw wrong('Expected a value argument');
      place(pointer, offset);
      __bao_ffi(WRITE, pointer, type, offset, value);
    },
  });
}
const viewOf = (pointer, length, copy, what) => {
  __bao_ffi(MAY);
  isPointer(pointer, 'The first argument');
  whole(length, 'length');
  if (!length) return new ArrayBuffer(0);
  if (pointer === 0n) throw noPointer(`Cannot create ${what} from a null pointer`);
  return __bao_ffi(VIEW, pointer, length, copy);
};
const copyTo = (bytes, pointer, length) => {
  __bao_ffi(MAY);
  isPointer(pointer);
  whole(length, 'length');
  if (length < bytes.byteLength) throw check.make(RangeError, 'ERR_OUT_OF_RANGE', `The value of "len" is out of range. It must be >= ${bytes.byteLength}. Received ${length}`);
  if (pointer === 0n) { if (!bytes.byteLength) return; throw noPointer('Cannot write to a null pointer'); }
  __bao_ffi(COPY, bytes, pointer);
};

module.exports = {
  DynamicLibrary, dlopen,
  dlclose(handle) { handle.close(); },
  dlsym: (handle, symbol) => handle.getSymbol(symbol),
  exportArrayBuffer(source, pointer, length) { if (!(source instanceof ArrayBuffer)) throw check.invalidType('arrayBuffer', 'ArrayBuffer', source); copyTo(source, pointer, length); },
  exportArrayBufferView(source, pointer, length) { if (!ArrayBuffer.isView(source)) throw check.invalidType('arrayBufferView', 'ArrayBufferView', source); copyTo(source, pointer, length); },
  exportString(text, pointer, length, encoding = 'utf8') {
    check.string(text, 'string');
    const end = /^(?:ucs-?2|utf-?16le)$/i.test(encoding) ? '\0\0' : '\0';
    copyTo(Buffer.concat([Buffer.from(text, encoding), Buffer.from(end, 'latin1')]), pointer, length);
  },
  exportBuffer(source, pointer, length) { if (!Buffer.isBuffer(source)) throw check.invalidType('buffer', 'Buffer', source); copyTo(source, pointer, length); },
  ...access,
  getCurrentEventLoop() { throw check.make(Error, 'ERR_METHOD_NOT_IMPLEMENTED', 'bao has no event loop of libuv'); },
  getRawPointer: (source) => __bao_ffi(ADDRESS, source) ?? (() => { throw wrongType('The first argument must be a Buffer, ArrayBuffer, SharedArrayBuffer, or ArrayBufferView'); })(),
  suffix: { win32: 'dll', darwin: 'dylib' }[process.platform] ?? 'so',
  toString(pointer) { __bao_ffi(MAY); isPointer(pointer, 'The first argument'); return pointer === 0n ? null : __bao_ffi(TEXT, pointer); },
  toArrayBuffer: (pointer, length, copy = true) => viewOf(pointer, length, copy, 'an ArrayBuffer'),
  toBuffer: (pointer, length, copy = true) => Buffer.from(viewOf(pointer, length, copy, 'a buffer')),
  types,
};
Object.defineProperty(module.exports, Symbol.for('bao.eider'), { value: ofEider });
