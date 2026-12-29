// client/social.c against the store itself: STORE is its folder (a clone of
// HomebrewStoreAPI-JS with npm ci done). Without it there is nothing to test.
import { test, after } from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync, spawn } from 'node:child_process';
import { mkdtempSync, rmSync, existsSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { createInterface } from 'node:readline';

const here = dirname(fileURLToPath(import.meta.url)), STORE = process.env.STORE ?? '', skip = existsSync(join(STORE, 'src/services/SocialService.js')) ? false : 'set STORE to the store\'s folder';
const dir = mkdtempSync(join(tmpdir(), 'social-c-')), exe = join(dir, 'social.exe'), running = [];
after(() => { running.forEach(p => p.kill()); try { rmSync(dir, { recursive: true, force: true }); } catch { /* Windows still holds it */ } });

class Console {
  constructor(social, code, seed) {
    this.social = social; this.lost = false; this.waiting = [];
    this.p = spawn(exe, [`key=${code}\r\nuser=x\r\n`, String(seed)]); running.push(this.p);
    this.p.on('exit', c => this.waiting.splice(0).forEach(w => w.no(new Error('ended with ' + c))));
    let got = [];
    createInterface({ input: this.p.stdout }).on('line', l => { if (l === '.') { this.waiting.shift().yes(got); got = []; } else got.push(l); });
  }
  say(line) { return new Promise((yes, no) => { this.waiting.push({ yes, no }); this.p.stdin.write(line + '\n'); }); }
  /** one request, if it wants to make one */
  async go(answer = 'normal') {
    const [, path, hex] = (await this.say('request'))[0].split(' ');
    if (path === 'none') return null;
    const body = Buffer.from(hex, 'hex').toString();
    let status = 200, text = '';
    try { text = path.endsWith('/hello') ? this.social.hello(body) : this.social.turn(body); } catch (e) { if (!e.word) throw e; status = e.status; text = `error\t${e.word}\t${e.message}\n`; }
    if (answer === 'lost') { status = 0; text = ''; }
    if (answer === 'forged') text = text.replace('ok\t', 'ok\t').replace(/\n/, '\nasks\tEve\n');
    await this.say(`answer ${status} ${Buffer.from(text).toString('hex') || '00'}`);
    return path;
  }
  async turn() { await this.say('wait 16000'); for (let i = 0; i < 6 && await this.go(); i++); return this.show(); }
  async show() { return (await this.say('show')).map(l => l.trim()); }
}

test('social.c and the store', { skip }, async t => {
  execFileSync(process.env.CC ?? 'gcc', ['-std=c99', '-Wall', '-Wextra', '-Werror', '-O1', ...(process.platform === 'win32' ? [] : ['-fsanitize=address,undefined']), '-o', exe, ...['test/social.c', 'client/social.c', 'client/link.c', 'client/monocypher/monocypher.c'].map(f => join(here, '..', f))], { stdio: 'inherit' });
  const load = f => import(pathToFileURL(join(STORE, 'src/services', f)).href);
  const { AccountService } = await load('AccountService.js'), { SocialService } = await load('SocialService.js');
  const accounts = new AccountService(dir), clock = { t: Date.UTC(2027, 0, 1) }, social = new SocialService(dir, accounts, () => clock.t), c = {}, user = {};
  for (const [i, n] of ['ann', 'bob'].entries()) {
    user[n] = await accounts.create({ username: n, password: 'correct horse battery' });
    c[n] = new Console(social, accounts.addKey(user[n], 'Xbox').code, i + 7);
  }
  const has = (lines, re) => assert.ok(lines.some(l => re.test(l)), `${re} in\n${lines.join('\n')}`);

  await t.test('hello, and friends', async () => {
    has(await c.ann.turn(), /^state 2$/);
    has(await c.bob.turn(), /^user bob$/);
    await c.ann.say('word ask bob');
    has(await c.ann.turn(), /^event 1 bob\|ask\|asked/);
    const seen = await c.bob.turn();
    has(seen, /^asks ann$/); has(seen, /^event 8 ann/);
    assert.ok(!(await c.bob.turn()).some(l => /^event 8/.test(l)), 'told once');
    await c.bob.say('word yes ann');
    has(await c.bob.turn(), /^friend ann 1 0 0 Brute Force DX\|$/);
  });
  await t.test('activity and an invite', async () => {
    await c.ann.say('at 1 1 In a room\twith a tab \u00e9');
    await c.ann.turn();
    has(await c.bob.turn(), /^friend ann 1 1 1 Brute Force DX\|In a room with a tab \u00e9$/);
    await c.ann.turn();
    assert.deepEqual(await c.ann.say('invite bob ABCD-EFGH-JKLM'), ['queued 1']);
    has(await c.ann.turn(), /^event 1 bob\|call\|sent/);
    assert.ok(![...social.calls.values()].flat().some(x => x.box.includes(Buffer.from('ABCD').toString('hex'))), 'the store cannot read the code');
    const seen = await c.bob.turn();
    has(seen, /^invite ann ABCD-EFGH-JKLM$/); has(seen, /^event 7 ann/);
    assert.equal((await c.bob.turn()).filter(l => /^event 7/.test(l)).length, 0, 'an invite comes once');
    assert.equal([...social.calls.values()].flat().length, 0);
  });
  await t.test('matches: also when answers get lost, and two at once', async () => {
    await c.ann.say('match one 1 0'); await c.bob.say('match one 1 2');
    await c.ann.say('wait 16000');
    await c.ann.go('lost');
    await c.ann.say('match two 1 0');
    await c.ann.say('wait 3000');
    await c.ann.go();
    const a = await c.ann.turn();
    assert.equal(social.profile('ann').games[0].matches, 2, 'each counted once');
    has(a, /^event 5 first\|Boots on the ground\|Finish a mission with a friend\|10/); has(a, /^queue 0 /);
    const b = await c.bob.turn();
    has(b, /^event 4 mission\|\|3\|12\|0$/);
    assert.equal(social.board('bruteforce', 'mission', '3').every(r => r.sure), true, 'both sent in the same');
  });
  await t.test('a forged answer is not believed, a restarted store is', async () => {
    await c.ann.say('wait 16000');
    await c.ann.go('forged');
    assert.ok(!(await c.ann.show()).some(l => /Eve/.test(l)));
    social.sessions.clear();
    await c.ann.say('match three 0 0');
    await c.ann.say('wait 60000');
    for (let i = 0; i < 3; i++) { await c.ann.go(); await c.ann.say('wait 60000'); }
    has(await c.ann.turn(), /^state 2$/);
    assert.equal(social.profile('ann').games[0].matches, 3);
  });
  await t.test('bye, and a key that is taken away', async () => {
    await c.bob.turn(); await c.ann.say('bye'); await c.ann.go(); await c.bob.turn();
    has(await c.bob.show(), /^friend ann 0/);
    accounts.removeKey?.(user.bob, user.bob.keys[0].id); user.bob.keys.length = 0;
    await c.bob.turn();
    has(await c.bob.show(), /^state 3$/);
  });
  accounts.flush?.(); social.flush();
});
