// is a relay reachable from here?   node server/check.js [host] [port]
import dgram from 'node:dgram';
import { randomBytes } from 'node:crypto';

const [host = 'play.xboxhomebrew.store', port = '7475'] = process.argv.slice(2);
const socket = dgram.createSocket('udp4');
const hello = Buffer.alloc(64);
hello.write('HX');
hello[2] = 1;
hello[3] = 1;
randomBytes(8).copy(hello, 4);
let sent = 0;
let since = 0;

const ask = () => {
  if (sent++ === 5) {
    console.log(`no answer from ${host}:${port} (udp). is it running, n is the port open?`);
    process.exit(1);
  }
  since = performance.now();
  socket.send(hello, Number(port), host, (e) => {
    if (e) { console.log(`cant send to ${host}: ${e.message}`); process.exit(1); }
  });
};
socket.on('message', (m) => {
  if (m.length < 34 || m[3] !== 2 || !m.subarray(4, 12).equals(hello.subarray(4, 12))) return;
  console.log(`its up. ${host}:${port} answered in ${Math.round(performance.now() - since)} ms, it sees u as ${[...m.subarray(28, 32)].join('.')}`);
  process.exit(0);
});
socket.on('error', (e) => { console.log(e.message); process.exit(1); });
ask();
setInterval(ask, 1000);
