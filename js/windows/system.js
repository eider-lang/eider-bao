// What JavaScript sees of Windows. js/linux/system.js has the same names; the build takes one of them.
const SIGNALS = { __proto__: null, SIGHUP: 1, SIGINT: 2, SIGQUIT: 3, SIGILL: 4, SIGABRT: 22, SIGFPE: 8, SIGKILL: 9, SIGSEGV: 11, SIGTERM: 15, SIGBREAK: 21, SIGWINCH: 28 };
// How a file is opened.
const OPENING = { O_CREAT: 256, O_EXCL: 1024, O_TRUNC: 512, O_APPEND: 8 };
// A command with its %NAME% replaced, which cmd.exe does not do in what comes from a variable. A name that no variable has stays.
// `cd` is none, but means the current folder.
const filled = (command, env, cwd) => {
  let out = '', at = 0;
  for (let from, to; (from = command.indexOf('%', at)) >= 0 && (to = command.indexOf('%', from + 1)) >= 0;) {
    const name = command.slice(from + 1, to), value = name && (env[system.variable(env, name)] ?? (/^cd$/i.test(name) ? system.native(cwd ?? process.cwd()) : undefined));
    [out, at] = value === undefined || !name ? [out + command.slice(at, from + 1), from + 1] : [out + command.slice(at, from) + value, to + 1];
  }
  return out + command.slice(at);
};
const system = {
  // Paths are written with / in all of bao: which ones are absolute, and how programs see them.
  absolute: /^(?:[a-z]:)?[/\\]/i, native: (path) => path.replaceAll('/', '\\'),
  // A file can only be read, or written too, by everyone; nothing tells programs from other files.
  modeOf: (mode) => (typeof mode === 'bigint' ? mode & ~0o777n | (mode & 0o200n ? 0o666n : 0o444n) : mode & ~0o777 | (mode & 0o200 ? 0o666 : 0o444)),
  // A process can only be ended, so that is what the other signals do, but for the one about a window's size.
  killing: (signal) => (signal === 28 || [0, 2, 3, 15].includes(signal) ? signal : 9),
  // The program and its arguments that run a command, and variables that it needs. cmd.exe reads its command line in a way of its
  // own, so it gets the command in a variable, which it puts in place before it reads the line.
  shell(command, given, env, cwd) {
    const file = given || process.env.comspec || 'cmd.exe';
    return /^(?:.*[/\\])?cmd(?:\.exe)?$/i.test(file) ? { file, args: ['/d', '/s', '/c', '%BAO_COMMAND%'], env: { BAO_COMMAND: filled(command, env, cwd) } } : { file, args: ['-c', command] };
  },
  // What a variable is called that may be written in other letters.
  variable: (all, name) => { if (typeof name !== 'string' || Object.hasOwn(all, name)) return name; const plain = name.toUpperCase(); return Object.keys(all).find((one) => one.toUpperCase() === plain) ?? name; },
  home: 'USERPROFILE', temporary: () => (process.env.TEMP || process.env.TMP || `${process.env.SystemRoot || process.env.windir}\\temp`).replace(/(?<=[^:])\\$/, ''),
  brokenPipe: 22, // what its C library says when nobody reads a pipe any more
  endOfLine: '\r\n', nowhere: '\\\\.\\nul', pieceSize: 16384, // how much a stream holds
  type: 'Windows_NT', trees: true, // watching a directory tells of all that is in it
  machines: { x64: 'x86_64', arm64: 'arm64' }, browser: () => 'Win32',
  // The numbers that differ from those of Linux, which all of bao knows: those of its C library.
  errors: {
    __proto__: null, EDEADLK: 36, ENAMETOOLONG: 38, ENOLCK: 39, ENOSYS: 40, ENOTEMPTY: 41, EILSEQ: 42, EADDRINUSE: 100, EADDRNOTAVAIL: 101, EAFNOSUPPORT: 102, EALREADY: 103, EBADMSG: 104,
    ECANCELED: 105, ECONNABORTED: 106, ECONNREFUSED: 107, ECONNRESET: 108, EDESTADDRREQ: 109, EHOSTUNREACH: 110, EIDRM: 111, EINPROGRESS: 112, EISCONN: 113, ELOOP: 114, EMSGSIZE: 115,
    ENETDOWN: 116, ENETRESET: 117, ENETUNREACH: 118, ENOBUFS: 119, ENODATA: 120, ENOLINK: 121, ENOMSG: 122, ENOPROTOOPT: 123, ENOSR: 124, ENOSTR: 125, ENOTCONN: 126, ENOTSOCK: 128, ENOTSUP: 129,
    EOPNOTSUPP: 130, EOVERFLOW: 132, EPROTO: 134, EPROTONOSUPPORT: 135, EPROTOTYPE: 136, ETIME: 137, ETIMEDOUT: 138, ETXTBSY: 139, EWOULDBLOCK: 140,
  },
  dlopen: { },
  // What the system says about itself, by the names of Linux's files: host/windows/system.cpp makes the texts.
  text: (path) => __bao_system(path),
  // Unix sockets: the longest path, whether there are ones without a file, and a path from the current folder that is short.
  sockets: { longest: 107, abstract: false, fromHere: (path) => path },
};
