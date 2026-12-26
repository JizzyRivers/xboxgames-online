// node --test test     (needs gcc)
import { describe, test, before } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { mkdtempSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createNetplayServer } from '../server/server.js';

const here = dirname(fileURLToPath(import.meta.url));
let program;

before(() => {
  program = join(mkdtempSync(join(tmpdir(), 'netplay-')), 'consoles');
  execFileSync('gcc', ['-std=gnu99', '-Wall', '-Wextra', '-Werror', '-g', '-O1',
    '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-o', program,
    join(here, 'consoles.c'), join(here, '../client/netplay.c'), join(here, '../client/monocypher/monocypher.c')],
  { stdio: 'inherit' });
});

const open = async (options) => {
  const server = createNetplayServer({ host: '127.0.0.1', port: 0, statusPort: 0, entersPerMinute: 1000, ...options });
  return { server, port: await server.start() };
};

function consoles(port, scenario, onLine) {
  return new Promise((resolve) => {
    const child = spawn(program, [String(port), scenario]);
    let out = '';
    child.stdout.on('data', (d) => { out += d; onLine?.(String(d)); });
    child.stderr.on('data', (d) => { out += d; });
    child.on('close', (code) => resolve({ code, out }));
  });
}

// Each test has a server and ports of its own, so they run side by side.
describe('consoles', { concurrency: 4 }, () => {
for (const [scenario, relayed] of [['direct', null], ['strict-router', null], ['relay', true], ['relay-only', true], ['bad-network', null],
  ['falls-back', true], ['refusals', null], ['three', null]]) {
  test(`${scenario}`, async (t) => {
    const { server, port } = await open({ relayBytesPerSecond: 4e6, relayBurst: 4e6 });
    const { code, out } = await consoles(port, scenario);
    t.diagnostic(out.trim().replaceAll('\n', ' | '));
    if (relayed) assert.ok(server.summary().relayedPackets > 500);
    server.stop();
    assert.equal(code, 0, out);
  });
}

test('a server that swaps the keys gets nowhere', async () => {
  const { server, port } = await open();
  const swap = setInterval(() => {
    for (const room of server.rooms.values()) room.slots[0]?.publicKey.fill(9);
  }, 1);
  const { code, out } = await consoles(port, 'swapped-key');
  clearInterval(swap);
  server.stop();
  assert.equal(code, 0, out);
});

test('a direct game outlives the server', async (t) => {
  const { server, port } = await open();
  const { code, out } = await consoles(port, 'server-lost', (l) => { if (l.includes('STOP SERVER')) server.stop(); });
  t.diagnostic(out.trim().replaceAll('\n', ' | '));
  assert.equal(code, 0, out);
});

});
