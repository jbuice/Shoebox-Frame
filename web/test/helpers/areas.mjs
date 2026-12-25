// The pages read the areas that areas.c writes: do they say what the program of the frame says, and what the model of its rules says?      node test/helpers/areas.mjs PROGRAM ARGUMENT...
// (READER=file.js: another reader than src/note.js.) It ends with 1 if there is a difference, and shows the first ones. The same arguments, EVERY and DICE give the same areas once more
import { spawn } from 'node:child_process';
import { resolve } from 'node:path';
import { pathToFileURL } from 'node:url';
import { crc32 } from 'node:zlib';
const { settingsIn } = await import(process.env.READER ? pathToFileURL(resolve(process.env.READER)) : '../../src/note.js'), [program, ...args] = process.argv.slice(2), HEAD = 32, SIZE = HEAD + 3 * 4096;
/** Settled, with this generation and content: the page says the same. Everything else is nothing for the page: nobody knows it (0), or the frame has to settle it first (1) */
const same = (s, [known, gen, photos, sum]) => (known === 2 ? !!s && s.gen === gen && s.used === (photos !== 1) && crc32(s.content) === sum : !s);
/** The pages of a place: generation, /place that is enough alone, -place given up with this one; ? = never sealed, ' = not with all bits; r = a record of 1.4 */
function show(area) {
  const ones = b => b.reduce((n, x) => { for (; x; x &= x - 1) n++; return n; }, 0);
  return [0, 1, 2].map(p => { const l = Array.from({ length: 15 }, (_, i) => { const g = area.subarray(4096 * p + 256 * i, 4096 * p + 256 * i + 256), u = o => g.readUInt32LE(o), n = ones(g), old = u(4) === 0x31535050, end = old ? 160 : 176;
    if (n > 1983) return n < 2048 ? '~' : '_'; if (n < 65) return '0'; if (u(0) !== 0x54534150 || crc32(g.subarray(0, end)) !== u(end)) return 'x'; if (old) return 'r' + u(8);
    return u(8) + (g[14] ? '/' + g[14] : '') + [0, 1, 2].filter(q => u(16 + 4 * q) === u(8)).map(q => '-' + (q + 1)).join('') + (32 - ones(g.subarray(252)) < 24 ? '?' : u(252) ? "'" : ''); }); while (l.at(-1) === '_') l.pop(); return `    place ${p + 1}: ${l.join(' ')}`; }).join('\n');
}
const child = spawn(program, args, { stdio: ['ignore', 'pipe', 'pipe'] }), seen = [0, 0, 0], said = []; child.stderr.on('data', b => { said.push(b); }); const ended = new Promise(r => { child.on('close', (...a) => r(a)); });
let rest = Buffer.alloc(0), n = 0, wrong = 0, odd = 0; for await (const chunk of child.stdout) {
  const b = rest.length ? Buffer.concat([rest, chunk]) : chunk; let o = 0; for (; b.length - o >= SIZE; o += SIZE) {
    const a = Array.from({ length: 8 }, (_, i) => b.readUInt32LE(o + 4 * i)), area = b.subarray(o + HEAD, o + SIZE), s = settingsIn(area), frame = same(s, a), model = same(s, a.slice(4)); n++; seen[a[0]]++; if (frame && model) continue;
    if (wrong++ < 3) console.log(`DIFFERENT: ${args.join(' ')}, area ${n}: the page says ${s ? 'generation ' + s.gen : 'nobody knows it'}; the program of the frame ${a.slice(0, 2)}${a.slice(0, 4).join() === a.slice(4).join() ? '' : `, the model of the rules ${a.slice(4, 6)}`} (0 nobody knows, 1 to be settled first, 2 settled; generation)\n${show(area)}`); odd += !frame;
  }
  rest = b.subarray(o);
}
const [code] = await ended; console.log(`${program.split('/').at(-1)} ${args.join(' ')}: ${n} areas compared: ${seen[2]} settled, ${seen[1]} that have to be settled first, ${seen[0]} that nobody knows; ${wrong ? `${wrong} DIFFERENT (${odd} from the program)` : 'no difference'}`);
// (1: the lives are not content with themselves, too many in so few of them have lost their settings, say. That is for their own tests)
const bad = ![0, 1].includes(code) || !n; if (bad) console.log(`FAILED: it has ended with ${code}\n${Buffer.concat(said).toString().slice(-600)}`); process.exitCode = wrong || bad ? 1 : 0;
