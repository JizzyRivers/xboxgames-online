// The server alone, spoken to by hand.
import { describe, test } from 'node:test';
import assert from 'node:assert/strict';
import dgram from 'node:dgram';
import { createNetplayServer, T, E } from '../server/server.js';

const open = async (options) => {
  const server = createNetplayServer({ host: '127.0.0.1', port: 0, statusPort: 0, entersPerMinute: 1000, ...options });
  return { server, port: await server.start() };
};

async function client(port) {
  const socket = dgram.createSocket('udp4');
  await new Promise((r) => socket.bind(0, '127.0.0.1', r));
  const queue = [];
  socket.on('message', (m) => queue.push(m));
  return {
    socket,
    send: (b) => socket.send(b, port, '127.0.0.1'),
    async next(type, wait = 300) {
      const end = Date.now() + wait;
      while (Date.now() < end) {
        const at = queue.findIndex((m) => type === undefined || m[3] === type);
        if (at >= 0) return queue.splice(at, 1)[0];
        await new Promise((r) => setTimeout(r, 5));
      }
      return null;
    },
  };
}
const message = (type, size) => {
  const b = Buffer.alloc(size);
  b.write('HX'); b[2] = 1; b[3] = type;
  return b;
};
async function cookie(c) {
  c.send(message(T.HELLO, 64));
  return (await c.next(T.CHALLENGE)).subarray(12, 28);
}
function enter(kind, cookieBytes, { room = 'ABCD', key = 1, players = 2 } = {}) {
  const b = message(T.ENTER, 97);
  cookieBytes.copy(b, 12);
  b[28] = kind;
  b.write(room, 38);
  b.fill(9, 42, 58);
  b.fill(key, 58, 90);
  b[96] = players;
  return b;
}

describe('server', { concurrency: 4 }, () => {
test('no answer is larger than what an unproven address sent', async () => {
  const { server, port } = await open();
  const c = await client(port);
  for (const b of [message(T.HELLO, 64), enter(1, Buffer.alloc(16)), message(T.KEEP, 36)]) {
    c.send(b);
    const answer = await c.next();
    assert.ok(answer && answer.length <= b.length);
  }
  assert.equal(server.rooms.size, 0);
  c.send(message(T.HELLO, 20));
  assert.equal(await c.next(undefined, 100), null);
  c.socket.close(); server.stop();
});

test("another address cannot use a console's token or cookie", async () => {
  const { server, port } = await open();
  const [a, b, thief] = [await client(port), await client(port), await client(port)];
  a.send(enter(1, await cookie(a), { key: 1 }));
  const token = (await a.next(T.ENTERED)).subarray(14, 30);
  b.send(enter(2, await cookie(b), { key: 2 }));
  await b.next(T.ENTERED);
  const relay = message(T.RELAY, 40);
  token.copy(relay, 4);
  relay[20] = 1;
  thief.send(relay);
  assert.equal(await b.next(T.RELAYED, 100), null);
  a.send(relay);
  assert.equal((await b.next(T.RELAYED)).length, 24);
  thief.send(enter(1, await cookie(a), { room: 'WXYZ' }));
  assert.ok(await thief.next(T.CHALLENGE));
  assert.equal(server.rooms.size, 1);
  for (const c of [a, b, thief]) c.socket.close();
  server.stop();
});

test('guessing is limited, and so are rooms and relaying', async () => {
  const { server, port } = await open({ entersPerMinute: 6, maxRoomsPerIp: 2, relayBytesPerSecond: 1, relayBurst: 100 });
  const a = await client(port);
  const proof = await cookie(a);
  const outcome = async (b) => { a.send(b); const m = await a.next(); return m[3] === T.ERROR ? m[12] : 0; };
  assert.equal(await outcome(enter(1, proof, { room: 'AAAA' })), 0);
  await a.next(T.STATE);
  assert.equal(await outcome(enter(1, proof, { room: 'BBBB' })), 0);
  await a.next(T.STATE);
  assert.equal(await outcome(enter(1, proof, { room: 'CCCC' })), E.BUSY);
  assert.equal(await outcome(enter(2, proof, { room: 'DDDD' })), E.BAD_CODE);
  assert.equal(await outcome(enter(2, proof, { room: 'DDDD' })), E.BAD_CODE);
  assert.equal(await outcome(enter(2, proof, { room: 'DDDD' })), E.BAD_CODE);
  assert.equal(await outcome(enter(2, proof, { room: 'AAAA', key: 3 })), E.BUSY);
  a.socket.close(); server.stop();
});

test('silent consoles are forgotten, and rubbish is survived', async () => {
  const { server, port } = await open({ memberTimeoutMs: 200 });
  const a = await client(port);
  a.send(enter(1, await cookie(a)));
  await a.next(T.ENTERED);
  assert.equal(server.rooms.size, 1);
  for (let i = 0; i < 3000; i++) {
    const b = Buffer.from(Array.from({ length: Math.floor(Math.random() * 120) }, () => Math.random() * 256));
    if (b.length > 3) { b.write('HX'); b[2] = 1; b[3] = i % 13; }
    a.send(b);
  }
  await new Promise((r) => setTimeout(r, 500));
  assert.equal(server.rooms.size, 0);
  assert.ok(await cookie(a));
  a.socket.close(); server.stop();
});
});
