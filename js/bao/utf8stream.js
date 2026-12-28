// fs.Utf8Stream: text for a file or a descriptor, kept until there is enough of it or somebody asks.
const { EventEmitter } = require('events');
const { check } = globalThis.__bao_internal;

const LARGEST = 16 * 1024, PAUSE = 100; // bytes in one write; ms before one is tried again
const nothing = Buffer.alloc(0);
const isBusy = (error) => error.code === 'EAGAIN' || error.code === 'EBUSY';
const isNoFile = (error) => ['EBADF', 'EINVAL', 'ENOTSUP', 'EOPNOTSUPP', 'EROFS'].includes(error?.code); // what fsync says about a pipe
const sleep = () => { Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, PAUSE); };
const destroyed = () => check.make(Error, 'ERR_INVALID_STATE', 'Invalid state: Utf8Stream is destroyed');

class Utf8Stream extends EventEmitter {
  // What waits: `rest` is being written, `pieces` come after it (in 'buffer' mode, lists of Buffers).
  #pieces = []; #lengths = []; #rest; #size = 0;
  #fd = -1; #file = null; #fs; #text; #options; #full;
  #writing = false; #opening = false; #reopening = false; #ending = false; #over = false; #telling = false; #drains = false;
  #flushes = []; #syncing = 0; #tries = 0; #retry = null; #interval;

  constructor(options = {}) {
    check.object(options, 'options');
    super();
    const { fs = {}, contentMode = 'utf8', append = true, retryEAGAIN, mode } = options, or = (name, value) => options[name] || value;
    check.object(fs, 'options.fs');
    this.#fs = { ...require('fs'), ...fs };
    for (const name of ['write', 'writeSync', 'fsync', 'fsyncSync', 'close', 'open', 'mkdir', 'mkdirSync']) check.function(this.#fs[name], `options.fs.${name}`);
    const own = this.#options = { minLength: or('minLength', 0), maxLength: or('maxLength', 0), maxWrite: or('maxWrite', LARGEST), periodicFlush: or('periodicFlush', 0), maxWriteRetries: or('maxWriteRetries', 0), sync: or('sync', false), fsync: or('fsync', false), append: append || false, mkdir: or('mkdir', false), retryEAGAIN: retryEAGAIN || (() => true), mode, contentMode };
    for (const name of ['minLength', 'maxLength', 'maxWrite', 'periodicFlush', 'maxWriteRetries']) check.uint32(own[name], `options.${name}`);
    for (const name of ['sync', 'fsync', 'append', 'mkdir']) check.boolean(own[name], `options.${name}`);
    check.function(own.retryEAGAIN, 'options.retryEAGAIN');
    check.oneOf(contentMode, 'options.contentMode', ['buffer', 'utf8']);
    this.#text = contentMode === 'utf8';
    this.#rest = this.#text ? '' : nothing;
    this.#full = Math.max(own.minLength, LARGEST + 3);
    const to = options.fd ?? options.dest;
    if (typeof to === 'number') { this.#fd = to; process.nextTick(() => this.emit('ready')); } else if (typeof to === 'string') this.#open(to); else throw check.invalidType('fd', ['number', 'string'], to);
    if (own.minLength >= own.maxWrite) throw check.make(RangeError, 'ERR_INVALID_ARG_VALUE', `The argument 'minLength' should be smaller than maxWrite (${own.maxWrite}). Received ${own.minLength}`);
    this.on('newListener', (name) => { if (name === 'drain') this.#drains = false; });
    if (own.periodicFlush) (this.#interval = setInterval(() => { if (!this.#flushes.length && !this.#syncing) this.flush(); }, own.periodicFlush)).unref();
  }

  get mode() { return this.#options.mode; }
  get file() { return this.#file; }
  get fd() { return this.#fd; }
  get minLength() { return this.#options.minLength; }
  get maxLength() { return this.#options.maxLength; }
  get writing() { return this.#writing; }
  get sync() { return this.#options.sync; }
  get fsync() { return this.#options.fsync; }
  get append() { return this.#options.append; }
  get periodicFlush() { return this.#options.periodicFlush; }
  get contentMode() { return this.#options.contentMode; }
  get mkdir() { return this.#options.mkdir; }

  write(data) {
    if (this.#over) throw destroyed();
    if (this.#text) check.string(data, 'data');
    else if (!ArrayBuffer.isView(data)) throw check.invalidType('data', ['Buffer', 'TypedArray', 'DataView'], data);
    else if (!Buffer.isBuffer(data)) data = Buffer.from(data.buffer, data.byteOffset, data.byteLength);
    const { maxLength, maxWrite, minLength } = this.#options, last = this.#pieces.length - 1;
    if (maxLength && this.#size + data.length > maxLength) this.emit('drop', data);
    else {
      if (last < 0 || this.#lengths[last] + data.length > maxWrite) { this.#pieces.push(this.#text ? data : [data]); this.#lengths.push(data.length); } else {
        if (this.#text) this.#pieces[last] += data; else this.#pieces[last].push(data);
        this.#lengths[last] += data.length;
      }
      this.#size += data.length;
      if (!this.#writing && this.#size >= minLength) this.#next();
    }
    return this.#size < this.#full;
  }
  flush(callback = () => {}) {
    check.function(callback, 'cb');
    if (this.#over) { callback(destroyed()); return; }
    if (!this.#options.minLength && !this.#writing && !this.#size) { callback(); return; }
    this.#flushes.push(callback);
    if (!this.#writing) this.#next();
  }
  flushSync() {
    if (this.#over) throw destroyed();
    if (this.#fd < 0) throw check.make(Error, 'ERR_INVALID_STATE', 'Invalid state: Invalid file descriptor');
    const retried = this.#writing && !this.#opening && this.#retry !== null;
    if (retried) { clearTimeout(this.#retry); this.#retry = null; }
    // What is on its way already is not written again; all else goes out in its order.
    if ((!this.#writing || this.#opening || retried || this.#telling) && this.#rest.length) {
      this.#pieces.unshift(this.#text ? this.#rest : [this.#rest]);
      this.#lengths.unshift(this.#rest.length);
      this.#rest = this.#text ? '' : nothing;
    }
    try {
      while (this.#pieces.length) {
        let piece = this.#take();
        try { while (piece.length) piece = this.#writeNow(piece); } catch (error) { this.#pieces.unshift(this.#text ? piece : [piece]); this.#lengths.unshift(piece.length); throw error; }
      }
    } finally { if (retried) this.#resume(); }
    if (this.#text) try { this.#fs.fsyncSync(this.#fd); } catch { /* not everything can be synced */ }
  }
  reopen(file) {
    if (this.#over) throw destroyed();
    if (this.#opening) { this.once('ready', () => { if (!this.#over) this.reopen(file); }); return; }
    if (this.#ending) return;
    if (!this.#file) throw check.make(Error, 'ERR_OPERATION_FAILED', 'Operation failed: Unable to reopen a file descriptor, you must pass a file to SonicBoom');
    if (file) this.#file = file;
    this.#reopening = true;
    if (this.#writing) return; // after this write
    const before = this.#fd;
    this.once('ready', () => { if (before !== this.#fd) this.#fs.close(before, (error) => { if (error) this.emit('error', error); }); });
    this.#open(this.#file);
  }
  end() {
    if (this.#over) throw destroyed();
    if (this.#opening) { this.once('ready', () => { if (!this.#over) this.end(); }); return; }
    if (this.#ending) return;
    this.#ending = true;
    if (!this.#writing) this.#finish();
  }
  destroy() {
    if (this.#over) return;
    const lost = this.#opening && this.#flushes.length;
    this.#close();
    if (lost) this.#fail(destroyed());
  }
  [Symbol.dispose]() { this.destroy(); }

  // An error is the answer to those who wait for a flush, and an event.
  #fail(error) {
    const waiting = this.#flushes.splice(0);
    for (const callback of waiting) callback(error);
    if (!waiting.length || this.listenerCount('error')) this.emit('error', error);
  }
  #open(file) {
    const { sync, append, mode, mkdir } = this.#options, folder = require('path').dirname(file), how = append ? 'a' : 'w';
    this.#opening = this.#writing = true;
    this.#drains = false;
    const opened = (error, fd) => {
      const again = this.#reopening;
      this.#opening = this.#writing = this.#reopening = false;
      if (error) {
        if (!sync) this.#fail(error); else process.nextTick(() => { if (this.listenerCount('error')) this.emit('error', error); });
        return;
      }
      this.#fd = fd;
      this.#file = file;
      if (sync) process.nextTick(() => this.emit('ready')); else this.emit('ready');
      if (this.#over || this.#writing) return;
      if (this.#size > this.#options.minLength || this.#flushes.length) this.#next(); else if (again) process.nextTick(() => this.#drained());
    };
    if (sync) {
      let fd;
      try { if (mkdir) this.#fs.mkdirSync(folder, { recursive: true }); fd = this.#fs.openSync(file, how, mode); } catch (error) { opened(error); throw error; }
      opened(null, fd);
    } else if (mkdir) this.#fs.mkdir(folder, { recursive: true }, (error) => { if (error) opened(error); else this.#fs.open(file, how, mode, opened); });
    else this.#fs.open(file, how, mode, opened);
  }
  #take() {
    const piece = this.#pieces.shift();
    this.#lengths.shift();
    return this.#text ? piece : piece.length === 1 ? piece[0] : Buffer.concat(piece);
  }
  // What is left of a piece when `n` bytes of it are out. A character that was split goes again as a whole.
  #without(piece, n) {
    if (this.#text) {
      const bytes = Buffer.from(piece);
      if (n >= bytes.length) n = piece.length; else { while (n > 0 && (bytes[n] & 0xc0) === 0x80) n--; n = bytes.toString('utf8', 0, n).length; }
    }
    this.#size = Math.max(this.#size - n, 0);
    return piece.slice(n);
  }
  #writeSync(piece) { return this.#text ? this.#fs.writeSync(this.#fd, piece, 'utf8') : this.#fs.writeSync(this.#fd, piece); }
  #again(error, length) { // whether it may be tried again
    if (!isBusy(error)) return false;
    const { maxWriteRetries, retryEAGAIN } = this.#options;
    this.#tries++;
    return !(maxWriteRetries > 0 && this.#tries > maxWriteRetries) && retryEAGAIN(error, length, this.#size - length);
  }
  #writeNow(piece) {
    for (;;) {
      let n;
      try { n = this.#writeSync(piece); } catch (error) { if (!this.#again(error, piece.length)) throw error; sleep(); continue; }
      this.#tries = 0;
      return this.#without(piece, n);
    }
  }
  #next() {
    this.#writing = true;
    if (!this.#rest.length) this.#rest = this.#pieces.length ? this.#take() : this.#text ? '' : nothing;
    this.#send();
  }
  #send() {
    const written = (error, n) => { if (error) this.#failed(error); else this.#wrote(n); };
    if (!this.#options.sync) { if (this.#text) this.#fs.write(this.#fd, this.#rest, 'utf8', written); else this.#fs.write(this.#fd, this.#rest, written); return; }
    let n;
    try { n = this.#writeSync(this.#rest); } catch (error) { this.#failed(error); return; }
    this.#wrote(n);
  }
  #failed(error) {
    if (!this.#again(error, this.#rest.length)) { this.#writing = false; this.#fail(error); return; }
    if (this.#options.sync) { sleep(); this.#send(); } else this.#retry = setTimeout(() => { this.#retry = null; this.#send(); }, PAUSE);
  }
  #wrote(n) {
    if (n > 0) this.#tries = 0;
    this.#rest = this.#without(this.#rest, n);
    this.#telling = true;
    try { this.emit('write', n); } finally { this.#telling = false; }
    if (this.#rest.length) { this.#send(); return; }
    if (this.#over) {
      this.#writing = false;
      if (this.#flushes.length) if (this.#size) this.#fail(destroyed()); else this.#drain();
      return;
    }
    if (this.#options.fsync) this.#fs.fsyncSync(this.#fd);
    if (!this.#reopening && this.#size && (this.#size > this.#options.minLength || this.#flushes.length || this.#ending)) { this.#next(); return; }
    this.#writing = false;
    if (this.#reopening) { this.#reopening = false; this.reopen(); } else if (this.#ending) this.#finish(); else this.#drain();
  }
  // After flushSync has written what waited for another try.
  #resume() {
    this.#writing = false;
    process.nextTick(() => {
      if (this.#over || this.#writing) return;
      if (this.#reopening) { this.#reopening = false; this.reopen(); } else if (this.#ending) this.#finish();
      else if (this.#size && (this.#size > this.#options.minLength || this.#flushes.length)) this.#next(); else this.#drained();
    });
  }
  #drain() {
    if (!this.#options.sync) this.#drained(); else if (!this.#drains) { this.#drains = true; process.nextTick(() => this.#drained()); }
  }
  #drained() {
    this.#drains = false;
    if (this.#writing) return;
    this.#flushed();
    if (!this.#writing && !this.#over && this.listenerCount('drain')) this.emit('drain');
  }
  #flushed() {
    for (const callback of this.#flushes.splice(0)) {
      this.#syncing++;
      let done = false;
      const over = (error) => { if (done) return; done = true; this.#syncing--; try { if (isNoFile(error)) callback(); else callback(error ?? undefined); } finally { this.#finish(); } };
      if (this.#options.fsync || this.#over) over(); else try { this.#fs.fsync(this.#fd, over); } catch (error) { over(error); }
    }
  }
  #finish() {
    if (!this.#ending || this.#writing || this.#over) return;
    if (this.#size) { this.#next(); return; }
    if (this.#flushes.length) this.#flushed();
    if (!this.#flushes.length && !this.#syncing && !this.#writing && !this.#size) this.#close();
  }
  #close() {
    if (this.#over) return;
    this.#over = true;
    if (this.#fd === -1) { this.once('ready', () => { this.#over = false; this.#close(); }); return; }
    clearInterval(this.#interval);
    this.#pieces.length = this.#lengths.length = 0;
    const closed = (error) => {
      if (error) { this.emit('error', error); return; }
      if (this.#ending && !this.#writing) this.emit('finish');
      this.emit('close');
    };
    try { this.#fs.fsync(this.#fd, () => { if (this.#fd === 1 || this.#fd === 2) closed(); else this.#fs.close(this.#fd, closed); }); } catch { /* there is no such file any more */ }
  }
}
module.exports = Utf8Stream;
