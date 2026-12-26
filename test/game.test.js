// The file made for games (game/online_netplay.cpp) is what client/ makes, and
// plays like it.
import { describe, test, before } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { mkdtempSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { createNetplayServer } from '../server/server.js';

const here = dirname(fileURLToPath(import.meta.url));
const game = join(here, '../game');
const names = ['host', 'join', 'poll', 'send', 'leave', 'slot', 'is_direct', 'rtt'];
let program, object;

before(() => {
  const dir = mkdtempSync(join(tmpdir(), 'netplay-game-'));
  program = join(dir, 'consoles');
  object = join(dir, 'game.o');
  const checks = ['-Wall', '-Wextra', '-Werror', '-g', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all'];
  execFileSync('g++', ['-std=c++98', '-pedantic', '-Wno-long-long', ...checks, '-c', join(game, 'online_netplay.cpp'), '-o', object]);
  execFileSync('gcc', ['-std=gnu99', ...checks, ...names.map((n) => `-Dnp_${n}=online_np_${n}`), '-c',
    join(here, 'consoles.c'), '-o', join(dir, 'consoles.o')]);
  execFileSync('g++', ['-fsanitize=address,undefined', '-o', program, join(dir, 'consoles.o'), object]);
}, { timeout: 60000 });

test('it is up to date, and every name in it is ours', () => {
  execFileSync('python3', [join(game, 'make_source.py'), '--check']);
  const symbols = execFileSync('nm', ['--defined-only', object], { encoding: 'utf8' }).trim().split('\n')
    .map((l) => l.split(' ').pop()).filter((n) => !/^(_GLOBAL__|_sub_[DI]_|\.L|_ZL?\d+__asan|__odr_asan|_?_?asan|\.|\*)/.test(n));
  assert.deepEqual(symbols.filter((n) => !/^(online_|_ZL\d+online_)/.test(n)), []);
});

describe('consoles', { concurrency: 4 }, () => {
  for (const scenario of ['direct', 'relay', 'bad-network', 'refusals', 'three']) {
    test(scenario, async () => {
      const server = createNetplayServer({ host: '127.0.0.1', port: 0, statusPort: 0, entersPerMinute: 1000,
        relayBytesPerSecond: 4e6, relayBurst: 4e6 });
      const port = await server.start();
      const child = spawn(program, [String(port), scenario]);
      let out = '';
      child.stdout.on('data', (d) => { out += d; });
      child.stderr.on('data', (d) => { out += d; });
      const code = await new Promise((r) => child.on('close', r));
      server.stop();
      assert.equal(code, 0, out);
    });
  }
});
