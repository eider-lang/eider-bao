// `bao --bench files`, which is Node's `node --experimental-bench --bench`.
require('bao:bench').main(process.argv.splice(1).slice(1)).catch((error) => { process.stderr.write(`${error?.stack && !String(error.stack).includes(error.message) ? `${error}\n` : ''}${error?.stack ?? error}\n`); process.exit(1); });
