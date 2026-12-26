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
  program = join(mkdtempSync(join(tmpdir(), 'netplay-lock-')), 'lockstep');
  execFileSync('gcc', ['-std=gnu99', '-Wall', '-Wextra', '-Werror', '-g', '-O1',
    '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-o', program, join(here, 'lockstep.c'),
    ...['lockstep.c', 'netplay.c', 'monocypher/monocypher.c'].map((f) => join(here, '../client', f))], { stdio: 'inherit' });
}, { timeout: 60000 });

describe('lockstep', { concurrency: 3 }, () => {
  for (const scenario of ['clean', 'bad-network', 'desync']) {
    test(scenario, async (t) => {
      const server = createNetplayServer({ host: '127.0.0.1', port: 0, statusPort: 0 });
      const child = spawn(program, [String(await server.start()), scenario]);
      let out = '';
      child.stdout.on('data', (d) => { out += d; });
      child.stderr.on('data', (d) => { out += d; });
      const code = await new Promise((r) => child.on('close', r));
      server.stop();
      t.diagnostic(out.trim().replaceAll('\n', ' | '));
      assert.equal(code, 0, out);
    });
  }
});
