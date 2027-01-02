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
    try { text = path.endsWith('/face') ? this.social.faces.text(body) : path.endsWith('/hello') ? this.social.hello(body) : this.social.turn(body); } catch (e) { if (!e.word) throw e; status = e.status; text = `error\t${e.word}\t${e.message}\n`; }
    if (answer === 'lost') { status = 0; text = ''; }
    if (answer === 'changed') text = (text[0] === 'A' ? 'B' : 'A') + text.slice(1);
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
  // (a store from before there were messages: the rest is still tested)
  const chatty = existsSync(join(STORE, 'src/services/MessageService.js'));
  if (chatty) {
    const { MessageService } = await load('MessageService.js'), { EventService } = await load('EventService.js');
    social.messages = new MessageService(dir, social, () => clock.t);
    social.events = new EventService(dir, social, () => clock.t);
  }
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
  await t.test('messages: only for a game that asks, told once, read, answered', { skip: !chatty && 'this store has no messages' }, async () => {
    const { ann, bob } = user, events = l => l.filter(x => /^event 9 /.test(x));
    await c.ann.turn(); await c.bob.turn();
    social.messages.text(ann.id, 'bob', 'hello \u00e9 there');
    assert.ok(!(await c.bob.turn()).some(l => /^(note|unread [^0])/.test(l)));
    await c.bob.say('messages');
    const seen = await c.bob.turn();
    has(seen, /^unread 1$/); has(seen, /^note ann 0\|hello \u00e9 there$/); assert.equal(events(seen).length, 1);
    assert.equal(events(await c.bob.turn()).length, 0, 'told once');
    assert.equal(social.messages.unread(bob.id), 1, 'nobody has looked yet');
    // read while an answer from before is on its way: it does not come back
    await c.bob.say('wait 16000');
    const [, , hex] = (await c.bob.say('request'))[0].split(' '), late = social.turn(Buffer.from(hex, 'hex').toString());
    assert.deepEqual(await c.bob.say('read 0'), ['queued 1']);
    await c.bob.say('answer 200 ' + Buffer.from(late).toString('hex'));
    const after = await c.bob.show();
    has(after, /^unread 0$/); assert.ok(!after.some(l => /^(note|event 9)/.test(l)), after.join('\n'));
    await c.bob.turn();
    assert.equal(social.messages.unread(bob.id), 0);
    assert.deepEqual([await c.bob.say('say ann \u0001'), await c.bob.say('say ann ' + 'x'.repeat(401)), await c.bob.say('say ann on my\tway \u{1F600}')], [['queued 0'], ['queued 0'], ['queued 1']]);
    // the answer is lost: the same again, and it is there once
    await c.bob.say('wait 16000'); await c.bob.go('lost'); await c.bob.say('wait 3000');
    await c.bob.go(); has(await c.bob.show(), /^event 1 ann\|say\|sent/);
    assert.deepEqual(social.messages.thread(ann.id, 'bob').list.map(m => m.text), ['hello \u00e9 there', 'on my way \u{1F600}']);
    await c.bob.say('say nobody hi');
    has(await c.bob.turn(), /^event 2 name\|Nobody here/);
  });
  await t.test('messages: the longest, more than fit, and a voice', { skip: !chatty && 'this store has no messages' }, async () => {
    for (let i = 0; i < 4; i++) social.messages.text(user.ann.id, 'bob', `${i}` + '\u{1F600}'.repeat(300));
    const { toWav, RATE } = await load('MessageService.js');
    social.messages.voice(user.ann.id, 'bob', toWav(Buffer.alloc(RATE * 6)));
    const seen = await c.bob.turn(), notes = seen.filter(l => /^note/.test(l));
    has(seen, /^unread 5$/);
    assert.deepEqual(notes.map(n => n.slice(0, 12)), ['note ann 0|2', 'note ann 0|3', 'note ann 3|']);
    assert.match(notes[0], /^note ann 0\|2\u{1F600}{63}$/u, 'cut between two letters');
    assert.deepEqual(await c.bob.say('read 1'), ['queued 1']);
    has(await c.bob.show(), /^note ann 3\|$/);
    has(await c.bob.turn(), /^unread 1$/);
    await c.bob.say('read 0'); await c.bob.turn();
    assert.equal(social.messages.unread(user.bob.id), 0);
  });
  await t.test('a game night: when it is near, and when it starts', { skip: !chatty && 'this store has no messages' }, async () => {
    social.events.create(user.bob.id, { title: 'Friday night', game: 'bruteforce', at: clock.t + 90 * 60_000, minutes: 60 });
    const told = l => l.filter(x => /^event 10 /.test(x)).map(x => x.split('|').slice(1, 4));
    assert.deepEqual(told(await c.bob.turn()), []);
    clock.t += 60 * 60_000;
    // (the first turns only say hello again: the store forgot this console in that hour)
    const near = []; for (let i = 0; i < 4; i++) near.push(...await c.bob.turn());
    has(near, /^plan Friday night\|Brute Force DX\|30$/);
    assert.deepEqual(told(near), [['Friday night', 'Brute Force DX', '30']], 'told once');
    clock.t += 10 * 60_000; await c.bob.turn();
    clock.t += 20 * 60_000;
    let all = []; for (let i = 0; i < 3; i++) all = [...all, ...told(await c.bob.turn())];
    assert.deepEqual(all, [['Friday night', 'Brute Force DX', '0']]);
    clock.t += 61 * 60_000; await c.bob.turn();
    assert.ok(!(await c.bob.turn()).some(l => /^plan/.test(l)));
    await c.ann.turn();
  });
  const dressed = existsSync(join(STORE, 'src/services/FaceService.js'));
  await t.test('what people wear: lines and pictures', { skip: !dressed && 'this store has no pictures' }, async () => {
    const { FaceService } = await load('FaceService.js'), worn = new Map();
    social.faces = await new FaceService().load();
    social.rewards = { look: id => worn.get(id) ?? {}, open() {}, match() {}, sure() {} };
    const looks = l => l.filter(x => /^look/.test(x));
    worn.set(user.ann.id, { avatar: 'ace', frame: 'wings', color: '#ffb52e', title: 'Deck crew' });
    worn.set(user.bob.id, { color: '#9fe8ff' });
    assert.deepEqual(looks(await c.bob.turn()), [], 'only when it asks');
    await c.bob.say('faces');
    assert.deepEqual(looks(await c.bob.turn()).sort(), ['look ann 1 ffffb52e|Deck crew', 'look bob 0 ff9fe8ff|']);
    assert.equal(looks(await c.bob.turn()).length, 2, 'they stay');
    const face = async who => (await c.bob.say('face ' + who))[0].slice(5);
    assert.equal(await face('bob'), ''); assert.equal(await c.bob.go(), null, 'nothing to fetch');
    assert.equal(await face('ann'), '');
    // one that is not what its id says is no picture, and it is not asked for again at once
    assert.equal(await c.bob.go('changed'), '/api/social/v1/face');
    assert.equal(await face('ann'), ''); assert.equal(await c.bob.go(), null);
    for (let i = 0; i < 4; i++) { await c.bob.turn(); await face('ann'); }
    const data = social.faces.pictures.get(social.faces.id(worn.get(user.ann.id)));
    assert.equal(await face('ann'), data.toString('hex'));
    // drawn: whole, and smaller
    const whole = (await c.bob.say('draw ann 64'))[0], small = (await c.bob.say('draw ann 25'))[0], one = Buffer.from(whole, 'hex');
    assert.equal(small.length, 25 * 25 * 8);
    const top = data.readUInt16LE(0), end = data.readUInt16LE(2), pick = data[4] & 3, share = [3, 0, 2, 1][pick];
    assert.equal(one[1], Math.floor(Math.floor(((top >> 11) * share + (end >> 11) * (3 - share)) * 255 / 31) / 3));
    const mean = (b, n) => b.filter((_, i) => i % 4 === n).reduce((x, y) => x + y, 0) / (b.length / 4);
    for (const n of [1, 2, 3]) assert.ok(Math.abs(mean(one, n) - mean(Buffer.from(small, 'hex'), n)) < 6, 'the same picture');
    // a turn goes first; a picture nobody has is asked for once; started again it is all still there
    const id = social.faces.id;
    social.faces.id = look => (look.avatar ? 'ab'.repeat(8) : '');
    await c.bob.turn(); await face('ann'); await c.bob.turn(); await c.bob.turn();
    await face('ann'); assert.equal(await c.bob.go(), null);
    social.faces.id = id.bind(social.faces);
    await c.bob.turn(); assert.equal(await face('ann'), data.toString('hex'), 'no need to fetch it again');
    worn.clear();
    assert.deepEqual(looks(await c.bob.turn()), []);
  });
  await t.test('a store without pictures: everything else goes on', async () => {
    const { rewards, faces } = social;
    social.rewards = social.faces = undefined;
    await c.ann.say('faces');
    const seen = await c.ann.turn();
    has(seen, /^state 2$/); has(seen, /^friend bob/); assert.ok(!seen.some(l => /^look/.test(l)));
    Object.assign(social, { rewards, faces });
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
