// client/link.c against a stand-in for the store's /api/link/v1, written from
// LINKING.md.
import { test, before } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { createHash, createPublicKey, diffieHellman, generateKeyPairSync } from 'node:crypto';
import http from 'node:http';
import { mkdtempSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
let program;
before(() => {
  program = join(mkdtempSync(join(tmpdir(), 'link-')), 'link');
  execFileSync('gcc', ['-std=gnu99', '-Wall', '-Wextra', '-Werror', '-g', '-O1', '-fsanitize=address,undefined',
    '-fno-sanitize-recover=all', '-o', program, join(here, 'link.c'),
    ...['link.c', 'monocypher/monocypher.c'].map((f) => join(here, '../client', f))], { stdio: 'inherit' });
}, { timeout: 60000 });

const blake = (...p) => p.reduce((h, x) => h.update(x), createHash('blake2b512')).digest();
const letters = '23456789ABCDEFGHJKLMNPQRSTUVWXYZ', ticket = 'ab'.repeat(16);
const raw = (k) => Buffer.from(k.export({ format: 'jwk' }).x, 'base64url');

async function run({ told, wrongSeal = false, head = 0 }) {
  const key = generateKeyPairSync('x25519'), store = raw(key.publicKey);
  let k, asked = 0, name;
  const seal = (line) => `${line}\t${blake('xbhs seal\n', wrongSeal ? Buffer.alloc(32) : k.subarray(32), line).toString('hex').slice(0, 64)}\n`;
  const server = http.createServer(async (q, r) => {
    for (let i = 0; i < head; i++) r.setHeader(`x-${i}`, 'y'.repeat(60));
    let body = '';
    for await (const d of q) body += d;
    if (q.method === 'POST' && q.url === '/api/link/v1/start') {
      const theirs = Buffer.from(body.slice(0, 64), 'hex');
      name = body.slice(65);
      const publicKey = createPublicKey({ key: { kty: 'OKP', crv: 'X25519', x: theirs.toString('base64url') }, format: 'jwk' });
      k = blake('xbhs link\n', diffieHellman({ privateKey: key.privateKey, publicKey }), theirs, store);
      r.writeHead(201).end(seal(`code\tABC234\t${ticket}`));
    } else if (q.url === `/api/link/v1/poll/${ticket}`) told(r, seal, asked++);
    else r.writeHead(404).end('error\tpath\tThere is nothing here\n');
  });
  await new Promise((ok) => server.listen(0, '127.0.0.1', ok));
  const child = spawn(program, [String(server.address().port), store.toString('hex')]);
  let out = '';
  child.stdout.on('data', (d) => { out += d; });
  child.stderr.on('data', (d) => { out += d; });
  const code = await new Promise((ok) => child.on('close', ok));
  server.close();
  return { code, out, name, secret: k && [...k.subarray(0, 16)].map((b) => letters[b & 31]).join('') };
}

test('linked, and what it signs is right', async () => {
  const r = await run({ told: (res, seal, n) => res.end(n < 3 ? 'waiting\n' : seal('linked\tPFNY\tJizzyRivers')) });
  const hash = createHash('sha256').update(Buffer.alloc(32768)).digest('hex');
  const sign = blake(`tsfp upload\n${r.secret}\n${hash}`).toString('hex').slice(0, 64);
  assert.equal(r.out, `code ABC234\nlinked PFNY JizzyRivers ${sign}\n`);
  assert.deepEqual([r.code, r.name], [0, 'Test Xbox 2']);
});
// cloudflare puts over 1000 bytes before the answer, more than the 512 that link.c has room for
test('a head that is longer than the room for the answer', async () => {
  const r = await run({ head: 30, told: (res, seal) => res.end(seal('linked\tPFNY\tJizzyRivers')) });
  assert.match(r.out, /^code ABC234\nlinked PFNY JizzyRivers /);
  assert.equal(r.code, 0);
});
test('somebody in the middle cannot show a code', async () => {
  const r = await run({ told: () => {}, wrongSeal: true });
  assert.deepEqual([r.code, r.out], [1, 'refused 201\n']);
});
test('nor say that it is linked', async () => {
  const r = await run({ told: (res) => res.end(`linked\tPFNY\tMallory\t${'0'.repeat(64)}\n`) });
  assert.equal(r.code, 1);
  assert.match(r.out, /^code ABC234\nbad /);
});
test('a code that ran out', async () => {
  const r = await run({ told: (res) => res.writeHead(404).end('error\tcode\tThat code has run out\n') });
  assert.equal(r.out, 'code ABC234\nbad That code has run out\n\n');
});
