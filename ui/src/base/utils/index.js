
const util = require('util');

class _TextDecoder extends util.TextDecoder {}
class _TextEncoder extends util.TextEncoder {}

module.exports._TextDecoder = _TextDecoder;
module.exports._TextEncoder = _TextEncoder;
