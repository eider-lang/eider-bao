// node:path is the one of the two that is for this system.
module.exports = require(process.platform === 'win32' ? 'path/win32' : 'path/posix');
