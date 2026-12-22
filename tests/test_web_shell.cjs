// Run with Node.js. This checks the shell's error state independently of WASM
// and WebGL, so a failed blank canvas is not mistaken for a successful load.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');

const html = fs.readFileSync(require('node:path').join(__dirname, '../web/shell.html'), 'utf8');
const script = html.match(/<script>([\s\S]*?)<\/script>/)[1];
assert.match(html, /#status\s*\{[^}]*z-index:\s*1/);
let randomCounter = 0;
function boot(language, href = 'https://example.test/cpu_sim.html', shared = new Map(), open = null) {
    const elements = new Map([...html.matchAll(/<[^>]+ id="([^"]+)"[^>]*>/g)]
        .map(([tag, id]) => [id, { style: {}, hidden: /\shidden[\s>]/.test(tag) }]));
    const handlers = {};
    const document = { documentElement: {}, getElementById: id => elements.get(id) };
    const location = new URL(href);
    location.assign = url => { location.href = url; };
    const storage = {
        get length() { return shared.size; },
        key: i => Array.from(shared.keys())[i] ?? null,
        getItem: key => shared.get(key) ?? null,
        setItem: (key, value) => { shared.set(key, value); },
        removeItem: key => { shared.delete(key); },
    };
    const context = {
        document, navigator: { language }, console, location, URL, URLSearchParams,
        localStorage: storage,
        crypto: { getRandomValues: arr => { arr.fill(++randomCounter); return arr; } },
        window: { addEventListener: (type, f) => { handlers[type] = f; }, open: open ?? (() => null) },
    };
    vm.runInNewContext(script, context);
    return { ...context, elements, handlers };
}
const cz = boot('cs-CZ');
assert.equal(cz.document.documentElement.lang, 'cs');
assert.equal(cz.elements.get('startup-help').hidden, true);
cz.Module.setStatus('');
assert.equal(cz.elements.get('status').hidden, true);
cz.Module.cpuSandboxShowError('graphics', 'No GL context');
cz.Module.setStatus('');
cz.handlers.unhandledrejection({ reason: 'downstream exception' });
assert.equal(cz.elements.get('status').hidden, false);
assert.equal(cz.elements.get('canvas').style.display, 'none');
assert.equal(cz.elements.get('startup-help').hidden, false);
assert.match(cz.elements.get('startup-message').textContent, /spustit WebGL 2/);
assert.equal(cz.elements.get('startup-error').textContent, 'No GL context');
const en = boot('en-US');
en.handlers.unhandledrejection({ reason: 'wasm load failed' });
assert.match(en.elements.get('startup-message').textContent, /stopped unexpectedly/);
assert.equal(en.elements.get('startup-error').textContent, 'wasm load failed');
const cfg = boot('en');
cfg.Module.cpuSandboxShowError('configuration', '<invalid JSON>');
assert.match(cfg.elements.get('startup-message').textContent, /configuration could not be loaded/);
assert.equal(cfg.elements.get('startup-error').textContent, '<invalid JSON>');
console.log('Web shell startup checks passed.');

const chosenLang = boot('en-US', 'https://example.test/cpu_sim.html',
    new Map([['cpu_sandbox_tour', 'lang=cs\ndone=cfg1\n']]));
assert.equal(chosenLang.document.documentElement.lang, 'cs');
const shared = new Map();
const destination = { url: 'https://example.test/cpu_sim.html', confirmed: true, focus() {} };
const cfgPage = boot('en', 'https://example.test/cpu_configurator.html', shared, url => {
    if (destination.confirmed) destination.url = url;
    return destination;
});
assert.equal(cfgPage.Module.cpuSandboxTransfer('cpu_sim', '{"name":"processor A"}', 'a.json'), true);
const acceptedA = destination.url;
assert.equal(boot('en', acceptedA, shared).Module.cpuSandboxHandoffField('name'), 'a.json');
destination.confirmed = false;
assert.equal(cfgPage.Module.cpuSandboxTransfer('cpu_sim', '{"name":"processor B"}', 'b.json'), true);
assert.equal(destination.url, acceptedA);
assert.equal(boot('en', destination.url, shared).Module.cpuSandboxHandoffField('json'), '{"name":"processor A"}');
destination.confirmed = true;
assert.equal(cfgPage.Module.cpuSandboxTransfer('cpu_sim', '{"name":"processor B"}', 'b.json'), true);
assert.notEqual(destination.url, acceptedA);
assert.equal(boot('en', destination.url, shared).Module.cpuSandboxHandoffField('json'), '{"name":"processor B"}');
assert.equal(boot('en', 'https://example.test/cpu_sim.html?config=@shared&handoff=missing', shared)
    .Module.cpuSandboxHandoffField('json'), '');
cfgPage.localStorage.setItem = () => { throw new Error('Storage disabled'); };
assert.equal(cfgPage.Module.cpuSandboxTransfer('cpu_sim', '{}', 'denied.json'), false);
assert.equal(boot('en', destination.url, shared).Module.cpuSandboxHandoffField('name'), 'b.json');
console.log('Web handoff state checks passed.');

// A blocked popup must preserve the source URL and all previously received
// configurations. A canceled destination must not age out an accepted URL.
const sourceUrl = 'https://example.test/cpu_configurator.html';
const blocked = boot('en', sourceUrl, shared);
const priorStorage = new Map(shared);
assert.equal(blocked.Module.cpuSandboxTransfer('cpu_sim', '{}', 'blocked.json'), false);
assert.equal(blocked.location.href, sourceUrl);
assert.deepEqual(shared, priorStorage);
const cancellable = boot('en', sourceUrl, shared, () => ({ focus() {} }));
for (let i = 0; i < 32; ++i)
    assert.equal(cancellable.Module.cpuSandboxTransfer('cpu_sim', '{}', 'canceled.json'), true);
assert.equal(boot('en', acceptedA, shared).Module.cpuSandboxHandoffField('name'), 'a.json');
assert.equal(boot('en', destination.url, shared).Module.cpuSandboxHandoffField('name'), 'b.json');
const intactWhenFull = new Map(shared);
cancellable.localStorage.setItem = () => { throw new Error('Storage quota reached'); };
assert.equal(cancellable.Module.cpuSandboxTransfer('cpu_sim', '{}', 'full.json'), false);
assert.deepEqual(shared, intactWhenFull);
assert.equal(cancellable.location.href, sourceUrl);
console.log('Blocked, canceled and storage-full handoff checks passed.');
