// What an engine on a new system can get wrong, each checked by its result. Runs in jsc.exe and in the trial's own program.
var failures = 0;
function check(name, run) {
    let answer;
    const start = Date.now();
    try { answer = run(); } catch (e) { answer = `${e}\n${e && e.stack}`; }
    if (answer !== true) failures++;
    print(`${answer === true ? 'ok  ' : 'FAIL'} ${name} (${Date.now() - start} ms)${answer === true ? '' : ': ' + answer}`);
}
const same = (a, b) => a === b || `${a} is not ${b}`;

check('a hot loop of integers', () => {
    const step = (a, i) => (a * 31 + i) | 0;
    let a = 7;
    for (let i = 0; i < 5e7; i++) a = step(a, i);
    let b = 7;
    for (let i = 0; i < 5e7; i++) b = (Math.imul(b, 31) + i) | 0;
    return same(a, b);
});
check('a hot loop of doubles', () => {
    let x = 0;
    for (let i = 1; i < 3e7; i++) x += 1 / (i * i);
    return Math.abs(x - Math.PI ** 2 / 6) < 1e-7 || x;
});
check('objects, closures and a full heap', () => {
    let kept = [], sum = 0;
    for (let i = 0; i < 3e6; i++) {
        const o = { i, next: () => o.i + 1, text: 'n' + i };
        if (i % 100 === 0) kept.push(o);
    }
    for (const o of kept) sum += o.next() + o.text.length;
    return same(sum, kept.reduce((n, o) => n + o.i + 1 + String(o.i).length + 1, 0));
});
check('exceptions through compiled code', () => {
    const inner = i => { if (i % 3 === 0) throw new RangeError('x' + i); return i; };
    let caught = 0;
    for (let i = 0; i < 3e5; i++) { try { inner(i); } catch (e) { if (e instanceof RangeError && e.message === 'x' + i) caught++; } }
    return same(caught, 1e5);
});
check('a stack that overflows', () => {
    const down = n => down(n + 1) + 1;
    for (let i = 0; i < 5; i++) { try { down(0); return 'no error'; } catch (e) { if (!(e instanceof RangeError)) return String(e); } }
    return true;
});
check('regular expressions', () => {
    let n = 0;
    for (let i = 0; i < 2e5; i++) n += /^(\w+)-(?<n>\d+)$/u.exec('item-' + i).groups.n.length;
    return same(n, 1088890) === true && same('aé漢😀'.replace(/\p{L}/gu, '.'), '...😀');
});
check('Intl and Unicode', () => {
    const got = [new Intl.NumberFormat('de-DE').format(1234567.5), 'É'.normalize('NFD').length, ['z', 'ä', 'a'].sort(new Intl.Collator('de').compare).join(''),
        new Intl.DateTimeFormat('en-GB', { timeZone: 'Asia/Tokyo', dateStyle: 'long' }).format(new Date(0))].join('|');
    return same(got, '1.234.567,5|2|aäz|1 January 1970');
});
check('a time zone with summer time', () => same(new Intl.DateTimeFormat('en-US', { timeZone: 'America/New_York', timeStyle: 'long' }).format(new Date(Date.UTC(2026, 6, 1))).replace(/\s/g, ' '), '8:00:00 PM EDT'));
check('generators, async functions and BigInt', () => {
    function* f() { let [a, b] = [0n, 1n]; for (;;) { yield a; [a, b] = [b, a + b]; } }
    const fib = k => { let a = 0n, b = 1n; while (k--) [a, b] = [b, (a + b) % 1000n]; return a; };
    let i = 0;
    for (const n of f()) if (i++ === 300) return same(n % 1000n, fib(300)) === true && same(String(n).length, 63);
});
check('WebAssembly', () => {
    // (func (export "sum") (param i32) (result i32) ...): the sum of 1 to n
    const code = new Uint8Array([0, 97, 115, 109, 1, 0, 0, 0, 1, 6, 1, 96, 1, 127, 1, 127, 3, 2, 1, 0, 7, 7, 1, 3, 115, 117, 109, 0, 0, 10, 30, 1, 28, 1, 1, 127,
        3, 64, 32, 1, 32, 0, 106, 33, 1, 32, 0, 65, 1, 107, 34, 0, 65, 0, 74, 13, 0, 11, 32, 1, 11]);
    const { sum } = new WebAssembly.Instance(new WebAssembly.Module(code)).exports;
    let last;
    for (let i = 0; i < 2000; i++) last = sum(10000);
    return same(last, 50005000);
});
check('typed arrays and sorting', () => {
    const a = new Float64Array(1e6);
    let s = 1;
    for (let i = 0; i < a.length; i++) a[i] = s = (s * 48271) % 2147483647;
    a.sort();
    for (let i = 1; i < a.length; i++) if (a[i - 1] > a[i]) return 'out of order at ' + i;
    return true;
});
check('JSON', () => {
    const v = Array.from({ length: 1e5 }, (_, i) => ({ i, s: 'é' + i, n: [i / 3, null, true] }));
    return same(JSON.stringify(JSON.parse(JSON.stringify(v))), JSON.stringify(v));
});
function turn(n) { return n + 1; }
if (typeof sumInEider === 'function') {
    check('Eider from JavaScript, with threads', () => same(sumInEider(1e7), 50000005000000));
    check('Eider from a hot loop', () => { let n = 0; for (let i = 0; i < 2000; i++) n += sumInEider(i); return same(n, 1333333000); });
} else if (failures) throw new Error(failures + ' failed');
