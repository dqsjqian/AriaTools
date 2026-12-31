const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const page = fs.readFileSync(path.join(__dirname, '../platform/web/static/index.html'), 'utf8');
const nodes = {}, reads = [], posts = [], frames = [];
let stream, tick;
const element = id => nodes[id] ??= { addEventListener(name, handler) { this[name] = handler; } };
const flush = () => frames.splice(0).forEach(fn => fn());
const next = () => new Promise(resolve => setImmediate(resolve));
const ctx = vm.createContext({
    document: {querySelector: element, addEventListener() {}},
    AbortSignal: {timeout() {}},
    EventSource: class { constructor(url) { assert.equal(url, '/aria/stream'); stream = this; } },
    setInterval(fn) { tick = fn; },
    requestAnimationFrame(fn) { return frames.push(fn); },
    fetch: (url, opts) => new Promise(resolve => {
        if (opts.method === 'POST') posts.push(() => resolve({ok: true}));
        else reads.push(() => resolve({ok: true, json: async () => ({value: 100, enabled: false})}));
    })
});
vm.runInContext(page.split('<script>')[1].split('</script>')[0], ctx);
const event = (type, view, value) => stream.onmessage({data: JSON.stringify({type, view, value})});
(async () => {
    stream.onopen();
    event('state', 'tipcalc.total', 104);
    event('enabled', 'tipcalc.round_up', false);
    flush(); tick();
    assert.equal(reads.length, 0);
    assert.equal(element('#round').disabled, true);
    stream.onerror(); tick();
    assert.equal(reads.length, 7);
    stream.onopen();
    event('state', 'tipcalc.total', 105);
    event('enabled', 'tipcalc.round_up', true);
    reads.forEach(finish => finish());
    await next(); flush();
    assert.equal(element('#total').textContent, '105.00');
    assert.equal(element('#round').disabled, false);
    element('#round').onclick(); element('#round').onclick();
    await next(); assert.equal(posts.length, 1);
    posts[0](); await next(); assert.equal(posts.length, 2);
    event('state', 'tipcalc.total', 110); posts[1]();
    await next(); flush(); tick();
    assert.equal(element('#total').textContent, '110.00');
    assert.equal(reads.length, 7);
})().catch(error => { console.error(error); process.exitCode = 1; });
