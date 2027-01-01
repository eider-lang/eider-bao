// module.registerHooks and module.register: functions of the program that say where modules are and what
// is in them. The host asks for each import, js/modules.js for each `require`, while there are any.
const internal = globalThis.__bao_internal, { check, system } = internal;
const Module = require('module');
const { fileURLToPath, pathToFileURL } = require('url');
const { readFileSync } = require('fs');
const { isAnyArrayBuffer } = require('util/types');

const pathOf = (url) => (url.startsWith('file:') ? fileURLToPath(url) : url);
const urlOf = (path) => (system.absolute.test(path ?? '') ? pathToFileURL(path).href : path);
const badReturn = (wanted, name, key, value) => check.make(TypeError, 'ERR_INVALID_RETURN_PROPERTY_VALUE',
  `Expected ${wanted} to be returned for the "${key}" from the "${name}" hook but got ${check.received(value)}.`);
const IMPORT = ['node', 'import', 'module-sync', 'node-addons'], REQUIRE = ['node', 'require', 'module-sync', 'node-addons'];
const more = process.execArgv.filter((option) => option.startsWith('--conditions=')).map((option) => option.slice(13));

// The conditions as the core takes them; undefined for the usual ones.
const conditionsOf = (list, usual) => {
  if (list === undefined || list === usual) return undefined;
  if (!Array.isArray(list)) throw check.invalidValue('conditions', list, 'expected an array');
  return list.length === usual.length && list.every((one, i) => one === usual[i]) ? undefined : [...list, ''].join('\0');
};

// The kind of module that a file is by its name and its package; undefined if its text has to say it.
const packageType = (url) => {
  const file = Module.findPackageJSON(url);
  try { return file && JSON.parse(readFileSync(file, 'utf8')).type; } catch { return undefined; }
};
const kindOf = (url) => {
  if (url.startsWith('node:')) return 'builtin';
  if (url.startsWith('data:')) return { 'text/javascript': 'module', 'application/json': 'json', 'application/wasm': 'wasm' }[/^data:([^,;]*)/.exec(url)[1]];
  if (!url.startsWith('file:')) return undefined;
  const extension = /\.\w+$/.exec(new URL(url).pathname)?.[0];
  switch (extension) {
    case '.mjs': return 'module';
    case '.cjs': return 'commonjs';
    case '.mts': return 'module-typescript';
    case '.cts': return 'commonjs-typescript';
    case '.json': return 'json';
    case '.wasm': return 'wasm';
    case '.node': return 'addon';
    case '.js': case '.ts': case undefined: {
      const type = packageType(url);
      if (type !== 'module' && type !== 'commonjs') return !type && extension === '.js' && url.includes('/node_modules/') ? 'commonjs' : undefined;
      return extension === '.ts' ? `${type}-typescript` : type;
    }
    default: return undefined;
  }
};

const resolvers = [], loaders = [];
// The last function that was registered comes first; each gets the next one, and has to call it or say
// `shortCircuit`. What one gives for the context is there for those after it.
const chain = (hooks, name, last, checked, context) => {
  let ran = hooks.length;
  const step = (i, run, next) => (what, given) => {
    ran = i;
    if (given && given !== context) Object.assign(context, given);
    const result = run(what, context, next);
    if (ran > 0 && ran === i && !result.shortCircuit) throw badReturn('true', name, 'shortCircuit', result.shortCircuit);
    return checked(result, what);
  };
  return hooks.reduce((next, hook, i) => step(i + 1, hook[name], next), step(0, last));
};
const checkedPlace = ({ url, format, importAttributes }) => {
  if (typeof url !== 'string') throw badReturn('a URL string', 'resolve', 'url', url);
  if (format && typeof format !== 'string') throw badReturn('a string', 'resolve', 'format', format);
  if (importAttributes && typeof importAttributes !== 'object') throw badReturn('an object', 'resolve', 'importAttributes', importAttributes);
  return { __proto__: null, url, format, importAttributes };
};
const isBytes = (source) => isAnyArrayBuffer(source) || ArrayBuffer.isView(source);
const checkedText = (loose) => (result, url) => {
  const { source, format } = result;
  if (!url.startsWith('node:') && typeof source !== 'string' && !isBytes(source) && format !== 'addon' && !(loose && format === 'commonjs' && source == null)) {
    throw badReturn('a string, an ArrayBuffer, or a TypedArray', 'load', 'source', source);
  }
  if (typeof format !== 'string' && format !== undefined) throw badReturn('a string', 'load', 'format', format);
  return result;
};

// What is there without hooks. For `import` those of module.register come before it.
const formats = new Map(); // what a `resolve` said of a URL
let others; // js/bao/hooks-thread.js
const usualPlace = (specifier, { parentURL, conditions }) => {
  let url;
  if (conditions?.includes('require') && !conditions.includes('import') && !specifier.startsWith('file:')) {
    const from = pathOf(parentURL ?? '/_'), names = conditionsOf(conditions, REQUIRE);
    const path = names === undefined ? internal.requireFrom(from).resolve(specifier) : __bao_resolve(specifier, from, false, names);
    url = Module.isBuiltin(path) ? `node:${path.replace(/^node:/, '')}` : urlOf(path);
  } else url = __bao_resolve_key(specifier, parentURL, conditionsOf(conditions, IMPORT));
  return { __proto__: null, url, format: kindOf(url) };
};
const usualText = (url, { format, importAttributes }, asText) => {
  if (url.startsWith('node:')) return { __proto__: null, format: 'builtin', source: null };
  let source;
  if (url.startsWith('data:')) {
    const [, type, body] = /^data:([^,]*),([^]*)$/.exec(url) ?? [];
    if (body === undefined) throw check.make(TypeError, 'ERR_INVALID_URL', 'Invalid URL');
    source = /;\s*base64\s*$/i.test(type) ? Buffer.from(decodeURIComponent(body), 'base64') : Buffer.from(decodeURIComponent(body));
  } else if (url.startsWith('file:')) {
    // A file that is not there may be the text of `bao -e`, which the host has.
    try { source = readFileSync(fileURLToPath(url)); } catch (error) { if (!/\/\[[a-z]+\](?:\.tsx)?$/.test(url)) throw error; source = Buffer.alloc(0); }
  } else throw check.make(Error, 'ERR_UNSUPPORTED_ESM_URL_SCHEME', `Only URLs with a scheme in: file, data, and node are supported by the default ESM loader. Received protocol '${/^[^:]*:?/.exec(url)[0]}'`);
  return { __proto__: null, format: format ?? kindOf(url), responseURL: url, source: asText ? internal.toText(source) : source };
};

const place = (specifier, parentURL, conditions, last, attributes) => {
  const context = { parentURL, importAttributes: { __proto__: null, ...attributes }, conditions: [...conditions] };
  return resolvers.length ? chain(resolvers, 'resolve', last, checkedPlace, context)(specifier, context) : last(specifier, context);
};
// The text of a module and what it is; undefined if both are as the file has them.
const contents = (url, format, importAttributes, conditions, last, loose) => {
  let usual, from;
  const base = (url, context) => { from = url; const { source, format } = usual = last(url, context); return { __proto__: null, ...usual, source, format }; };
  const context = { format, importAttributes, conditions };
  const result = loaders.length ? chain(loaders, 'load', base, checkedText(loose), context)(url, context) : base(url, context);
  let { source } = result;
  if (usual && !usual.changed && from === url && source === usual.source && (result.format === usual.format || !result.format)) return undefined;
  if (source == null && result.format === 'commonjs') return undefined;
  return { format: result.format, source: isBytes(source) && result.format !== 'wasm' ? Buffer.from(source.buffer ?? source, source.byteOffset, source.byteLength).toString().replace(/^\ufeff/, '') : source };
};
const strip = (source, path) => __bao_transpile(`ts\0\0${path}\0`, source);

const unknown = (format, url) => check.make(RangeError, 'ERR_UNKNOWN_MODULE_FORMAT', `Unknown module format: ${format} for URL ${url}`);
// For the host: the key of an import, and the module as [kind, text]: 0 an ES module, 1 whatever the text
// shows, 2 CommonJS, 3 JSON, 4 one that never comes; undefined for what it finds itself.
const ready = new Map(); // modules that `require` has asked the hooks for already
// An import that no hook ever answers is a promise that nothing settles, and the program goes on.
const NEVER = 'bao:never', orNever = (run, never) => { try { return run(); } catch (error) { if (error?.code === 'ERR_ASYNC_LOADER_REQUEST_NEVER_SETTLED') return never; throw error; } };
// The attributes in the modules that were loaded, until their imports are resolved.
const attributesIn = new Map();
const importSource = (url, text) => { const found = require('bao:code').importAttributes(text); if (found.size) attributesIn.set(url, found); };
const importPlace = (specifier, parent, json) => {
  const attributes = json ? { type: 'json' } : attributesIn.get(parent)?.get(specifier);
  if (parent === undefined && specifier.endsWith('/[eval].tsx')) return __bao_resolve_key(specifier);
  if (parent === undefined && (system.absolute.test(specifier) || !specifier.includes(':'))) specifier = pathToFileURL(specifier).href; // the program itself
  const { url, format } = orNever(() => place(specifier, parent, conditionsNow(IMPORT), others?.resolve ?? usualPlace, attributes), { url: NEVER });
  if (format) formats.set(url, format); else formats.delete(url);
  if (url.startsWith('node:') || URL.canParse(url)) return url;
  throw check.make(TypeError, 'ERR_INVALID_RETURN_PROPERTY_VALUE', `Expected a URL string to be returned for the "url" from the "resolve" hook but got type string ('${url}').`);
};
const importText = (url, json) => {
  if (url === NEVER) return [4, ''];
  const path = pathOf(url);
  let found;
  if (ready.has(path)) { found = ready.get(path); ready.delete(path); } else {
    const format = formats.get(url);
    formats.delete(url);
    found = orNever(() => contents(url, format, { __proto__: null, ...json && { type: 'json' } }, conditionsNow(IMPORT), others?.load ?? usualText, true), NEVER);
    if (found === NEVER) return [4, ''];
  }
  if (!found) return undefined;
  const { format, source } = found;
  switch (format) {
    case undefined:
      if (others) internal.withHooks.add(path); // of use if it is CommonJS
      return [1, source];
    case 'builtin': return undefined;
    case 'module': return [0, source];
    case 'module-typescript': return [0, strip(source, path)];
    case 'commonjs': case 'commonjs-typescript': {
      const text = format === 'commonjs' ? source : strip(source, path);
      internal.hookedText.set(path, text);
      if (others) internal.withHooks.add(path);
      return [2, text];
    }
    case 'json':
      if (!json) throw check.make(TypeError, 'ERR_IMPORT_ATTRIBUTE_MISSING', `Module "${url}" needs an import attribute of "type: json"`);
      return [3, source];
    default: throw unknown(format, url);
  }
};
const conditionsNow = (usual) => (more.length ? [...usual, ...more] : [...usual]);

// For `require`. Those of module.register hear only of modules that they gave the text of, and not of what a
// function of `createRequire` loads, as in Node.
const asksThread = (parent) => !!others && internal.withHooks.has(parent?.filename) && Module._cache[parent.filename] === parent;
const requirePlace = (request, parent, isMain, options) => {
  const usual = conditionsNow(REQUIRE);
  const last = (specifier, { conditions }) => {
    const names = conditionsOf(conditions, usual);
    const path = names === undefined || /^\.{0,2}\//.test(specifier) ? Module._resolveFilename(specifier, parent, isMain, options) : internal.resolveWith(specifier, parent, names);
    const url = Module.isBuiltin(path) || path.startsWith('node:') ? `node:${path.replace(/^node:/, '')}` : urlOf(path);
    return { __proto__: null, url, format: kindOf(url) };
  };
  const { url, format } = place(request, parent ? internal.urlOfModule(parent) ?? urlOf(parent.filename ?? undefined) : undefined, usual, !options?.paths && asksThread(parent) ? others.resolve : last);
  return { url, format, path: pathOf(url) };
};
const requireText = (url, format, parent) => {
  const asked = asksThread(parent);
  if (!loaders.length && !asked) return undefined;
  const found = contents(url, format, { __proto__: null }, conditionsNow(REQUIRE), asked ? others.load : (url, context) => usualText(url, context, true), !!others);
  if (found && asked) internal.withHooks.add(pathOf(url));
  return found;
};

const update = () => {
  if (resolvers.length || loaders.length || others) {
    internal.moduleHooks ??= { place: requirePlace, text: requireText, ready, strip, unknown };
    __bao_on_hooks(importPlace, importText, importSource);
  } else {
    internal.moduleHooks = undefined;
    __bao_on_hooks();
  }
};
class ModuleHooks {
  constructor(resolve, load) {
    this.resolve = resolve;
    this.load = load;
    if (resolve) resolvers.push(this);
    if (load) loaders.push(this);
    Object.freeze(this);
    update();
  }
  deregister() {
    for (const list of [resolvers, loaders]) if (list.includes(this)) list.splice(list.indexOf(this), 1);
    update();
  }
  [Symbol.dispose]() { this.deregister(); }
}
module.exports = {
  registerHooks({ resolve, load }) {
    if (resolve) check.function(resolve, 'hooks.resolve');
    if (load) check.function(load, 'hooks.load');
    return new ModuleHooks(resolve, load);
  },
  // import.meta.resolve
  resolve: (specifier, parent) => place(specifier, parent, conditionsNow(IMPORT), others?.resolve ?? usualPlace).url,
  usualPlace, usualText, chain, checkedPlace, checkedText, badReturn, conditionsNow: () => conditionsNow(IMPORT), setOthers(functions) { others = functions; update(); },
};
