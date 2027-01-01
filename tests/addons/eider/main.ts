import * as all from './all.ei';
import { add, big, delete as gone, many, shout } from './all.ei';

const text: string = shout('hello ✓');
const sum: bigint = big(1, 2n);
console.log(Object.keys(all).join(' '));
console.log(add(2, 3), all.scale(1.5, 2), sum, all.small(255, 65535, 4294967295), all.both(true, true), all.both(true, false), gone(1));
console.log(text, JSON.stringify(shout('')), [...all.reversed(new Uint8Array([1, 2, 3]))], all.reversed(new ArrayBuffer(0)).length, many('a', Buffer.from('bytes'), 0.5, 'd', -7, 'ü', true));
const refused = (call: () => unknown) => { try { return call(); } catch (error) { return (error as NodeJS.ErrnoException).code; } };
// @ts-expect-error
console.log(refused(() => add('1', 2)), refused(() => shout(1)), refused(() => shout('a\0b')), refused(() => all.both(1, true)), refused(() => all.reversed('x')), refused(() => add(2 ** 31, 0)));
