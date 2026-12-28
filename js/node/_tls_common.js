// node:_tls_common, an old name for a part of node:tls
const { createSecureContext, SecureContext } = require('tls');
module.exports = { SecureContext, createSecureContext };
process.emitWarning('The _tls_common module is deprecated. Use `node:tls` instead.', 'DeprecationWarning', 'DEP0192');
