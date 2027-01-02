// What JavaScript sees of Linux. js/macos/system.js has the same names; the build takes one of the two.
const SIGNALS = {
  __proto__: null, // names from programs are looked up here
  SIGHUP: 1, SIGINT: 2, SIGQUIT: 3, SIGILL: 4, SIGTRAP: 5, SIGABRT: 6, SIGIOT: 6, SIGBUS: 7, SIGFPE: 8, SIGKILL: 9, SIGUSR1: 10, SIGSEGV: 11, SIGUSR2: 12, SIGPIPE: 13,
  SIGALRM: 14, SIGTERM: 15, SIGCHLD: 17, SIGSTKFLT: 16, SIGCONT: 18, SIGSTOP: 19, SIGTSTP: 20, SIGTTIN: 21, SIGTTOU: 22, SIGURG: 23, SIGXCPU: 24, SIGXFSZ: 25,
  SIGVTALRM: 26, SIGPROF: 27, SIGWINCH: 28, SIGIO: 29, SIGPOLL: 29, SIGPWR: 30, SIGSYS: 31,
};
// How a file is opened.
const OPENING = { O_CREAT: 64, O_EXCL: 128, O_NOCTTY: 256, O_TRUNC: 512, O_APPEND: 1024, O_DIRECTORY: 65536, O_NOATIME: 262144, O_NOFOLLOW: 131072, O_SYNC: 1052672, O_DSYNC: 4096, O_DIRECT: 16384, O_NONBLOCK: 2048 };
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
  type: 'Linux', trees: false, // watching a directory tells only of what is directly in it
  machines: { x64: 'x86_64', arm64: 'aarch64' }, browser: (arch) => `Linux ${arch === 'x64' ? 'x86_64' : arch}`,
  errors: { __proto__: null }, // the numbers that differ from those of Linux, which all of bao knows
  dlopen: { RTLD_GLOBAL: 256, RTLD_LOCAL: 0, RTLD_DEEPBIND: 8 },
  // What the system says about itself, by the names of Linux's files.
  text: (path) => { try { return internal.toText(__bao_file(1, path)); } catch { return ''; } },
  pipe: () => undefined, // the name of a named pipe, if the path is one
  // Unix sockets: the longest path, whether there are ones without a file, and a path from the current folder that is short.
  sockets: { longest: 107, abstract: true, fromHere: (path) => `/proc/self/cwd/${path}` },
};
