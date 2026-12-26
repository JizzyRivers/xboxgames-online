// Netplay server: introduces consoles to each other and relays for the pairs
// whose routers will not let them talk directly. See ../PROTOCOL.md.
//
// A process of its own, not part of the store: it speaks UDP (which Cloudflare
// does not proxy), and restarting the store must not drop anybody's game.
// It never sees game data: consoles seal it end to end before it gets here.

import dgram from 'node:dgram';
import http from 'node:http';
import { createHmac, randomBytes, timingSafeEqual } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { pathToFileURL } from 'node:url';

export const VERSION = 1;
export const T = {
  HELLO: 1, CHALLENGE: 2, ENTER: 3, ENTERED: 4, ERROR: 5, KEEP: 6,
  STATE: 7, LEAVE: 8, RELAY: 9, RELAYED: 10, DIRECT: 11,
};
export const E = { VERSION: 1, BAD_CODE: 2, FULL: 3, BUSY: 4, ROOM_TAKEN: 5, TITLE: 6, BUILD: 7, GONE: 8 };

const HELLO_SIZE = 64;
const ENTER_SIZE = 97;
const KEEP_SIZE = 36;
const FLAG_RELAY_ONLY = 1;
const ROOM_ID = /^[2-9A-HJ-NP-Z]{4}$/;

const DEFAULTS = {
  host: '0.0.0.0', port: 7475,
  statusHost: '127.0.0.1', statusPort: 7476,   // 0 turns the status page off
  maxRooms: 500, maxRoomsPerIp: 8, maxPlayers: 8,
  // Consoles report every 2 s and give each other up after 10 s of silence:
  // no sooner than that, but not much later, or one that crashed finds its own
  // place still taken when it comes back.
  memberTimeoutMs: 12_000,
  entersPerMinute: 30,             // host/join attempts from one address
  relayBytesPerSecond: 64 * 1024,  // per console
  relayBurst: 128 * 1024,
  titles: null,                    // { "4541005A": "Name" }: only these; null = any
};

const isPrivate = (ip) => {
  const [a, b] = ip;
  return a === 10 || (a === 172 && b >= 16 && b <= 31) || (a === 192 && b === 168);
};
const ipBytes = (address) => Buffer.from(address.split('.').map(Number));

export function createNetplayServer(options = {}) {
  const cfg = { ...DEFAULTS, ...options };
  const secret = randomBytes(32);
  const rooms = new Map();    // id -> room
  const members = new Map();  // token (latin1) -> member
  const attempts = new Map(); // ip -> { count, resetAt }
  const stats = { startedAt: Date.now(), roomsOpened: 0, relayedPackets: 0, relayedBytes: 0, throttled: 0 };
  const socket = dgram.createSocket('udp4');
  let status = null;
  let sweeper = null;

  const send = (buffer, to) => socket.send(buffer, to.port, to.address, () => {});
  const packet = (type, size) => {
    const b = Buffer.alloc(size);
    b[0] = 0x48; b[1] = 0x58; b[2] = VERSION; b[3] = type;
    return b;
  };

  // A cookie proves that a sender really receives at the address it writes
  // from; nothing is stored, and nothing sizeable is sent, before that.
  const cookieFor = (from, age = 0) => createHmac('sha256', secret)
    .update(`${from.address}|${from.port}|${Math.floor(Date.now() / 60_000) - age}`)
    .digest().subarray(0, 16);
  const cookieValid = (cookie, from) =>
    timingSafeEqual(cookie, cookieFor(from)) || timingSafeEqual(cookie, cookieFor(from, 1));

  function challenge(nonce, from) {
    const b = packet(T.CHALLENGE, 34);
    nonce.copy(b, 4);
    cookieFor(from).copy(b, 12);
    ipBytes(from.address).copy(b, 28);
    b.writeUInt16LE(from.port, 32);
    send(b, from);
  }

  function error(nonce, code, from) {
    const b = packet(T.ERROR, 13);
    nonce.copy(b, 4);
    b[12] = code;
    send(b, from);
  }

  function tooManyAttempts(ip) {
    const now = Date.now();
    let a = attempts.get(ip);
    if (!a || now >= a.resetAt) attempts.set(ip, a = { count: 0, resetAt: now + 60_000 });
    return ++a.count > cfg.entersPerMinute;
  }

  function removeMember(member) {
    members.delete(member.key);
    const { room } = member;
    room.slots[member.slot] = null;
    if (room.slots.every((m) => !m)) rooms.delete(room.id);
    else for (const other of room.slots) if (other) sendState(other);
  }

  function sendState(member) {
    const { room } = member;
    const others = room.slots.filter((m) => m && m !== member);
    const b = packet(T.STATE, 13 + others.length * 46);
    member.nonce.copy(b, 4);
    b[12] = others.length;
    let at = 13;
    for (const other of others) {
      b[at] = other.slot;
      other.publicKey.copy(b, at + 2);
      if (!room.relayOnly) {
        ipBytes(other.from.address).copy(b, at + 34);
        b.writeUInt16LE(other.from.port, at + 38);
        // A LAN address only between consoles behind one router, and only a
        // private one, so nobody can aim another console at a stranger.
        if (other.from.address === member.from.address && isPrivate(other.localIp)) {
          other.localIp.copy(b, at + 40);
          b.writeUInt16LE(other.localPort, at + 44);
        }
      }
      at += 46;
    }
    send(b, member.from);
  }

  function entered(member) {
    const b = packet(T.ENTERED, 30);
    member.nonce.copy(b, 4);
    b[12] = member.slot;
    b[13] = member.room.slots.length;
    member.token.copy(b, 14);
    send(b, member.from);
  }

  function onEnter(msg, from) {
    if (msg.length < ENTER_SIZE) return;
    const nonce = msg.subarray(4, 12);
    if (!cookieValid(msg.subarray(12, 28), from)) return challenge(nonce, from);

    const hosting = msg[28] === 1;
    const title = msg.readUInt32LE(30);
    const build = msg.readUInt32LE(34);
    const id = msg.toString('latin1', 38, 42);
    const verifier = msg.subarray(42, 58);
    const publicKey = msg.subarray(58, 90);
    if (!ROOM_ID.test(id)) return error(nonce, E.BAD_CODE, from);
    let room = rooms.get(id);

    // The answer may have been lost: the same console asking again gets the
    // same place, and it does not count as another attempt.
    const again = room?.slots.find((m) => m && m.publicKey.equals(publicKey) && m.nonce.equals(nonce));
    if (again && timingSafeEqual(room.verifier, verifier)) {
      again.from = from;
      again.seen = Date.now();
      return entered(again);
    }

    if (tooManyAttempts(from.address)) return error(nonce, E.BUSY, from);
    if (cfg.titles && !cfg.titles[title.toString(16).toUpperCase().padStart(8, '0')]) {
      return error(nonce, E.TITLE, from);
    }

    if (hosting) {
      if (room) return error(nonce, E.ROOM_TAKEN, from);
      let mine = 0;
      for (const r of rooms.values()) if (r.creatorIp === from.address) mine++;
      if (rooms.size >= cfg.maxRooms || mine >= cfg.maxRoomsPerIp) return error(nonce, E.BUSY, from);
      const size = Math.min(Math.max(msg[96], 2), cfg.maxPlayers);
      room = {
        id, title, build, verifier: Buffer.from(verifier), creatorIp: from.address,
        relayOnly: (msg[29] & FLAG_RELAY_ONLY) !== 0, slots: new Array(size).fill(null), openedAt: Date.now(),
      };
      rooms.set(id, room);
      stats.roomsOpened++;
    } else {
      // One answer for "no such room" and "wrong secret": nothing to probe.
      if (!room || !timingSafeEqual(room.verifier, verifier)) return error(nonce, E.BAD_CODE, from);
      if (room.title !== title) return error(nonce, E.TITLE, from);
      if (room.build !== build) return error(nonce, E.BUILD, from);
      // Slot 0 is the host's: once it has gone the room only winds down.
      if (!room.slots[0]) return error(nonce, E.BAD_CODE, from);
    }

    const slot = room.slots.indexOf(null);
    if (slot < 0) return error(nonce, E.FULL, from);
    const token = randomBytes(16);
    const member = {
      room, slot, token, key: token.toString('latin1'), from, nonce: Buffer.from(nonce),
      publicKey: Buffer.from(publicKey), localIp: Buffer.from(msg.subarray(90, 94)), localPort: msg.readUInt16LE(94),
      seen: Date.now(), allowance: cfg.relayBurst, allowanceAt: Date.now(),
    };
    room.slots[slot] = member;
    members.set(member.key, member);
    entered(member);
    for (const m of room.slots) if (m) sendState(m);
  }

  function onKeep(msg, from) {
    if (msg.length < KEEP_SIZE) return;
    const member = members.get(msg.toString('latin1', 20, 36));
    if (!member) return error(Buffer.alloc(8), E.GONE, from);
    // A router may give a console a new port mid-game; the cookie proves the
    // new address before anything is sent there.
    if (!cookieValid(msg.subarray(4, 20), from)) return challenge(member.nonce, from);
    const moved = member.from.address !== from.address || member.from.port !== from.port;
    member.from = from;
    member.seen = Date.now();
    sendState(member);
    if (moved) for (const m of member.room.slots) if (m && m !== member) sendState(m);
  }

  function onRelay(msg, from) {
    if (msg.length < 22) return;
    const member = members.get(msg.toString('latin1', 4, 20));
    if (!member || member.from.address !== from.address || member.from.port !== from.port) return;
    const target = member.room.slots[msg[20]];
    if (!target || target === member) return;

    const now = Date.now();
    member.allowance = Math.min(cfg.relayBurst,
      member.allowance + (now - member.allowanceAt) * cfg.relayBytesPerSecond / 1000);
    member.allowanceAt = now;
    if (member.allowance < msg.length) { stats.throttled++; return; }
    member.allowance -= msg.length;

    const body = msg.subarray(21);
    const b = packet(T.RELAYED, 5 + body.length);
    b[4] = member.slot;
    body.copy(b, 5);
    stats.relayedPackets++;
    stats.relayedBytes += b.length;
    send(b, target.from);
  }

  socket.on('message', (msg, rinfo) => {
    if (msg.length < 4 || msg.length > 1472 || msg[0] !== 0x48 || msg[1] !== 0x58) return;
    const from = { address: rinfo.address, port: rinfo.port };
    if (msg[2] !== VERSION) {
      if (msg[3] === T.HELLO && msg.length >= HELLO_SIZE) error(msg.subarray(4, 12), E.VERSION, from);
      return;
    }
    switch (msg[3]) {
      case T.HELLO: if (msg.length >= HELLO_SIZE) challenge(msg.subarray(4, 12), from); break;
      case T.ENTER: onEnter(msg, from); break;
      case T.KEEP: onKeep(msg, from); break;
      case T.RELAY: onRelay(msg, from); break;
      case T.LEAVE: {
        const member = msg.length >= 20 && members.get(msg.toString('latin1', 4, 20));
        if (member) removeMember(member);
        break;
      }
    }
  });
  socket.on('error', (e) => console.error('[netplay]', e.message));

  function sweep() {
    const now = Date.now();
    for (const m of [...members.values()]) if (now - m.seen > cfg.memberTimeoutMs) removeMember(m);
    for (const [ip, a] of attempts) if (now >= a.resetAt) attempts.delete(ip);
  }

  // Counts only: no codes, no addresses.
  function summary() {
    const titles = {};
    for (const room of rooms.values()) {
      const id = room.title.toString(16).toUpperCase().padStart(8, '0');
      const t = titles[id] ??= { name: cfg.titles?.[id] ?? null, rooms: 0, players: 0 };
      t.rooms++;
      t.players += room.slots.filter(Boolean).length;
    }
    return { status: 'online', protocol: VERSION, rooms: rooms.size, players: members.size, titles, ...stats };
  }

  return {
    rooms, members, summary,
    async start() {
      await new Promise((resolve, reject) => {
        socket.once('error', reject);
        socket.bind(cfg.port, cfg.host, () => { socket.off('error', reject); resolve(); });
      });
      sweeper = setInterval(sweep, Math.min(1000, cfg.memberTimeoutMs / 2));
      if (cfg.statusPort) {
        status = http.createServer((req, res) => {
          res.setHeader('Content-Type', 'application/json');
          res.end(JSON.stringify(summary()));
        });
        await new Promise((resolve, reject) => {
          status.once('error', reject);
          status.listen(cfg.statusPort, cfg.statusHost, resolve);
        });
      }
      return socket.address().port;
    },
    stop() {
      clearInterval(sweeper);
      status?.close();
      socket.close();
    },
  };
}

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const env = process.env;
  const options = {};
  if (env.NETPLAY_HOST) options.host = env.NETPLAY_HOST;
  if (env.NETPLAY_PORT) options.port = Number(env.NETPLAY_PORT);
  if (env.NETPLAY_STATUS_PORT) options.statusPort = Number(env.NETPLAY_STATUS_PORT);
  if (env.NETPLAY_TITLES) options.titles = JSON.parse(readFileSync(env.NETPLAY_TITLES, 'utf8'));
  const server = createNetplayServer(options);
  const port = await server.start();
  console.log(`[netplay] listening on UDP ${port}`);
  for (const signal of ['SIGINT', 'SIGTERM']) process.on(signal, () => { server.stop(); process.exit(0); });
}
