// `bao --test [patterns]`, which is Node's `node --test`: runs files of tests that use node:test.
require('node:test')[Symbol.for('bao.test.main')](process.argv.splice(1).slice(1));
