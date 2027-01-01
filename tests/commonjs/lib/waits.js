// An await in the body of a function that has no brackets.
const path = require('path');
const either = async (a, b) => await a && await b;
module.exports = { either, name: path.basename(__filename) };
