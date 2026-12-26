// direct play: game/online_host.c, the second server there is, with real clients.
import { describe, test, before } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { mkdtempSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const here = dirname(fileURLToPath(import.meta.url));
let program;

before(() => {
  program = join(mkdtempSync(join(tmpdir(), 'netplay-host-')), 'host');
  execFileSync('gcc', ['-std=gnu99', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function', '-g', '-O1',
    '-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-o', program,
    join(here, 'host.c'), join(here, '../game/online_host.c'), join(here, '../client/netplay.c'),
    join(here, '../client/monocypher/monocypher.c')], { stdio: 'inherit' });
}, { timeout: 60000 });

describe('direct play', { concurrency: 3 }, () => {
  for (const scenario of ['clean', 'bad-network', 'refusals', 'again', 'rubbish', 'guessing']) {
    test(scenario, async (t) => {
      const child = spawn(program, [scenario]);
      let out = '';
      child.stdout.on('data', (d) => { out += d; });
      child.stderr.on('data', (d) => { out += d; });
      const code = await new Promise((r) => child.on('close', r));
      t.diagnostic(out.trim().replaceAll('\n', ' | '));
      assert.equal(code, 0, out);
    });
  }
});
