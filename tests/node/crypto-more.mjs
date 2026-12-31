// Kinds of keys, their forms, and what travels between threads and through v8.serialize.
import crypto from 'node:crypto';
import v8 from 'node:v8';
import { MessageChannel, receiveMessageOnPort } from 'node:worker_threads';

const attempt = (name, work) => {
  try { console.log(name, work()); } catch (error) { console.log(name, error.name, error.code); }
};
const data = Buffer.from('some data');

const pairs = {
  rsa: crypto.generateKeyPairSync('rsa', { modulusLength: 2048 }),
  'rsa-pss': crypto.generateKeyPairSync('rsa-pss', { modulusLength: 2048, hashAlgorithm: 'sha256', mgf1HashAlgorithm: 'sha256', saltLength: 32 }),
  dsa: crypto.generateKeyPairSync('dsa', { modulusLength: 2048, divisorLength: 256 }),
  ec: crypto.generateKeyPairSync('ec', { namedCurve: 'P-256' }),
  ed25519: crypto.generateKeyPairSync('ed25519'),
};
for (const [name, { publicKey, privateKey }] of Object.entries(pairs)) {
  const { publicExponent, ...details } = publicKey.asymmetricKeyDetails;
  console.log(name, publicKey.type, privateKey.asymmetricKeyType, details, String(publicExponent));
  const again = crypto.createPrivateKey(privateKey.export({ type: 'pkcs8', format: 'pem', cipher: 'aes-256-cbc', passphrase: 'x' }).length
    ? { key: privateKey.export({ type: 'pkcs8', format: 'pem', cipher: 'aes-256-cbc', passphrase: 'x' }), passphrase: 'x' } : null);
  console.log(again.equals(privateKey), crypto.createPublicKey(again).equals(publicKey));
  const hash = name === 'ed25519' ? null : 'sha256';
  const signature = crypto.sign(hash, data, again);
  console.log(crypto.verify(hash, data, publicKey, signature), crypto.verify(hash, Buffer.from('other'), publicKey, signature));
}

const dh = ['alice', 'bob'].map(() => crypto.generateKeyPairSync('dh', { group: 'modp14' }));
console.log(crypto.diffieHellman({ privateKey: dh[0].privateKey, publicKey: dh[1].publicKey })
  .equals(crypto.diffieHellman({ privateKey: dh[1].privateKey, publicKey: dh[0].publicKey })));

// Between threads
const { port1, port2 } = new MessageChannel();
const secret = crypto.createSecretKey(Buffer.from('0123456789abcdef'));
port1.postMessage({ secret, key: pairs.ec.privateKey });
const { message } = receiveMessageOnPort(port2);
console.log(message.secret.equals(secret), message.key.equals(pairs.ec.privateKey), message.key.type);
port1.close();
attempt('serialize a key', () => v8.serialize(secret));

// What is refused
attempt('exponent 1', () => crypto.generateKeyPairSync('rsa', { modulusLength: 512, publicExponent: 1 }) && 'made');
attempt('no such type', () => crypto.generateKeyPairSync('none', {}));
attempt('secret as private', () => crypto.createPrivateKey(secret));
attempt('not a key', () => crypto.createPublicKey('nonsense'));
attempt('raw jwk', () => crypto.createPublicKey({ key: { kty: 'EC', crv: 'P-256' }, format: 'jwk' }));

// Primes with what they must leave
const prime = crypto.generatePrimeSync(64, { add: 12n, rem: 11n, bigint: true });
console.log(prime % 12n, crypto.checkPrimeSync(prime));
console.log(crypto.getCipherInfo('aes-256-gcm'));

// However the data comes, in small pieces or large ones, the answer is the same, also when the program changes what it gave.
const large = Buffer.alloc(3 << 20, 'some text'), same = (values) => new Set(values.map(String)).size === 1;
const inPieces = (job, size, end = 'digest') => {
  const out = [];
  for (let at = 0; at < large.length; at += size) { const piece = Buffer.from(large.subarray(at, at + size)); out.push(job.update(piece)); piece.fill(0); }
  const last = job[end](...(end === 'digest' ? ['hex'] : []));
  return end === 'digest' ? last : Buffer.concat([...out, last]).toString('base64');
};
for (const name of ['sha256', 'RSA-SHA1', 'sha3-256', 'md5-sha1', 'shake128']) {
  const options = name === 'shake128' ? { outputLength: 16 } : undefined;
  console.log(name, same([1000, 16384, 16385, 1 << 20, large.length].map((size) => inPieces(crypto.createHash(name, options), size))), same([1000, 20000].map((size) => inPieces(crypto.createHmac(name === 'shake128' ? 'sha512' : name, 'k'), size))));
}
for (const name of ['aes-256-cbc', 'aes-128-ctr', 'aes-256-gcm']) console.log(name, same([1000, 16385, large.length].map((size) => inPieces(crypto.createCipheriv(name, Buffer.alloc(crypto.getCipherInfo(name).keyLength), Buffer.alloc(crypto.getCipherInfo(name).ivLength)), size, 'final'))));
for (const size of [0, 1 << 20, large.length]) console.log(size, Buffer.from(await crypto.webcrypto.subtle.digest('SHA-256', large.subarray(0, size))).toString('hex') === crypto.createHash('sha256').update(large.subarray(0, size)).digest('hex'));
