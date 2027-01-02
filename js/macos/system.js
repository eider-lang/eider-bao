// What JavaScript sees of macOS. js/linux/system.js has the same names; the build takes one of the two.
const SIGNALS = {
  __proto__: null, SIGHUP: 1, SIGINT: 2, SIGQUIT: 3, SIGILL: 4, SIGTRAP: 5, SIGABRT: 6, SIGIOT: 6, SIGBUS: 10, SIGFPE: 8, SIGKILL: 9, SIGUSR1: 30, SIGSEGV: 11, SIGUSR2: 31, SIGPIPE: 13, SIGALRM: 14,
  SIGTERM: 15, SIGCHLD: 20, SIGCONT: 19, SIGSTOP: 17, SIGTSTP: 18, SIGTTIN: 21, SIGTTOU: 22, SIGURG: 16, SIGXCPU: 24, SIGXFSZ: 25, SIGVTALRM: 26, SIGPROF: 27, SIGWINCH: 28, SIGIO: 23, SIGINFO: 29, SIGSYS: 12,
};
// How a file is opened.
const OPENING = { O_CREAT: 512, O_EXCL: 2048, O_NOCTTY: 131072, O_TRUNC: 1024, O_APPEND: 8, O_DIRECTORY: 1048576, O_NOFOLLOW: 256, O_SYNC: 128, O_DSYNC: 4194304, O_SYMLINK: 2097152, O_NONBLOCK: 4 };
const system = {
  // Paths are written with / in all of bao: which ones are absolute, and how programs see them.
  absolute: /^\//, native: (path) => path,
  modeOf: (mode) => mode, // of a file, as stat has it
  killing: (signal) => signal, // what a child process is sent for it
  // The program and its arguments that run a command, and variables that it needs.
  shell: (command, given) => ({ file: given || '/bin/sh', args: ['-c', command] }),
  variable: undefined, // names of variables are as they are written
  home: 'HOME', temporary: () => (process.env.TMPDIR || process.env.TMP || process.env.TEMP || '/tmp').replace(/(?!^)\/$/, ''),
  brokenPipe: 32,
  sharesPorts: true, // whether programs can listen on one port side by side
  pipesReset: false, // whether a pipe of a program that was ended is reset, and not at its end
  endOfLine: '\n', nowhere: '/dev/null', pieceSize: 65536, // how much a stream holds
  type: 'Darwin', trees: true, // watching a directory tells of all that is in it
  machines: { arm64: 'arm64' }, browser: () => 'MacIntel',
  // The numbers that differ from those of Linux, which all of bao knows.
  errors: {
    __proto__: null, EDEADLK: 11, EAGAIN: 35, EWOULDBLOCK: 35, EINPROGRESS: 36, EALREADY: 37, ENOTSOCK: 38, EDESTADDRREQ: 39, EMSGSIZE: 40, EPROTOTYPE: 41, ENOPROTOOPT: 42, EPROTONOSUPPORT: 43,
    ESOCKTNOSUPPORT: 44, ENOTSUP: 45, EAFNOSUPPORT: 47, EADDRINUSE: 48, EADDRNOTAVAIL: 49, ENETDOWN: 50, ENETUNREACH: 51, ENETRESET: 52, ECONNABORTED: 53, ECONNRESET: 54, ENOBUFS: 55,
    EISCONN: 56, ENOTCONN: 57, ESHUTDOWN: 58, ETIMEDOUT: 60, ECONNREFUSED: 61, ELOOP: 62, ENAMETOOLONG: 63, EHOSTDOWN: 64, EHOSTUNREACH: 65, ENOTEMPTY: 66, EDQUOT: 69, ESTALE: 70, ENOLCK: 77,
    ENOSYS: 78, EFTYPE: 79, EOVERFLOW: 84, ECANCELED: 89, EIDRM: 90, ENOMSG: 91, EILSEQ: 92, EBADMSG: 94, EMULTIHOP: 95, ENODATA: 96, ENOLINK: 97, ENOSR: 98, ENOSTR: 99, EPROTO: 100, ETIME: 101,
    EOPNOTSUPP: 102, EUNATCH: 4023, EREMOTEIO: 4030, ENONET: 4056, // libuv's numbers for those that macOS does not have
  },
  dlopen: { RTLD_GLOBAL: 8, RTLD_LOCAL: 4 },
  // What the system says about itself, by the names of Linux's files: host/macos/system.cpp makes the texts.
  text: (path) => __bao_system(path),
  pipe: () => undefined, // the name of a named pipe, if the path is one
  // Unix sockets: the longest path, whether there are ones without a file, and a path from the current folder that is short.
  sockets: { longest: 103, abstract: false, fromHere: (path) => {
    if (__bao_encode(path).byteLength > 101) throw new Error('invalid argument');
    return path.startsWith('.') ? path : `./${path}`;
  } },
};
