import assert from 'node:assert/strict';
import fs from 'node:fs';
import path from 'node:path';
import vm from 'node:vm';
import {fileURLToPath} from 'node:url';

const root = fileURLToPath(new URL('../../', import.meta.url));
const extensions = new Set(['.c', '.cc', '.cpp', '.cxx', '.h', '.hh', '.hpp', '.hxx', '.inl', '.mm']);
const macroStart = /^([ \t]*)(EM_(?:ASYNC_JS|JS|ASM(?:_INT|_DOUBLE|_PTR)?)|MAIN_THREAD_(?:ASYNC_)?EM_ASM(?:_INT|_DOUBLE|_PTR)?)\s*\(/;
const functions = new Map();
let checked = 0;

function checkSource(file) {
    const lines = fs.readFileSync(file, 'utf8').split(/\r?\n/);
    let protectedRegion = false;
    for (let i = 0; i < lines.length; ++i) {
        const line = lines[i];
        if (line.trim() === '// clang-format off') protectedRegion = true;
        if (line.trim() === '// clang-format on') protectedRegion = false;
        const match = macroStart.exec(line);
        if (!match) continue;
        const location = `${path.relative(root, file)}:${i + 1}`;
        assert.ok(protectedRegion, `${location}: embedded JavaScript must be protected from clang-format`);
        const [, indent, macro] = match;
        const named = macro === 'EM_JS' || macro === 'EM_ASYNC_JS';
        let name = `${macro}_${checked}`, params = [];
        if (named) {
            const header = /\(\s*[^,]+,\s*(\w+)\s*,\s*\(([^)]*)\)\s*,\s*\{\s*$/.exec(line);
            assert.ok(header, `${location}: put the JavaScript macro signature and opening brace on one line`);
            name = header[1];
            params = header[2].trim() && header[2].trim() !== 'void' ? header[2].split(',').map(param => {
                const identifier = /([A-Za-z_]\w*)\s*$/.exec(param);
                assert.ok(identifier, `${location}: expected a named parameter: ${param}`);
                return identifier[1];
            }) : [];
        } else {
            assert.match(line, /\(\s*\{\s*$/, `${location}: expected opening brace on the macro line`);
        }
        const body = [];
        // The closing brace must align with the macro invocation, not a nested JS callback.
        const ending = named ? /^\}\);\s*$/ : /^\}(?:,.*)?\);\s*$/;
        let end = i + 1;
        for (; end < lines.length; ++end) {
            const next = lines[end];
            if (next.startsWith(indent) && ending.test(next.slice(indent.length))) break;
            assert.ok(next.trim() !== '// clang-format on', `${location}: incomplete protected JavaScript block`);
            assert.ok(!macroStart.test(next), `${location}: missing macro terminator`);
            body.push(next);
        }
        assert.ok(end < lines.length, `${location}: missing macro terminator`);
        const prefix = macro === 'EM_ASYNC_JS' ? 'async ' : '';
        const script = new vm.Script(`(${prefix}function ${name}(${params.join(', ')}) {\n${body.join('\n')}\n})`, {filename: location});
        if (named) {
            assert.ok(!functions.has(name), `${location}: duplicate JS callback name ${name}`);
            functions.set(name, script);
        }
        ++checked;
        i = end;
    }
}

function scan(directory) {
    for (const entry of fs.readdirSync(directory, {withFileTypes: true})) {
        const file = path.join(directory, entry.name);
        if (entry.isDirectory()) scan(file);
        else if (extensions.has(path.extname(entry.name))) checkSource(file);
    }
}
scan(path.join(root, 'src'));
assert.ok(checked > 0, 'No embedded JavaScript found');

// Exercise the actual callbacks that broke the Emscripten optimizer.
const downloads = [], reads = [], warnings = [];
const bytes = new Uint8Array([1, 2, 3]);
const Module = {
    perlinOfferDownload: (name, data) => downloads.push([name, data]),
    FS: {readFile: name => { reads.push(name); return bytes; }}
};
const context = vm.createContext({Module, UTF8ToString: value => value, console: {warn: value => warnings.push(value)}});
const screenshot = functions.get('perlin_web_saved_screenshot').runInContext(context);
const rendererOverride = functions.get('perlin_web_renderer_override').runInContext(context);
screenshot('/perlin/screenshots/2026-12-09.png');
screenshot('/perlin/options.json');
assert.deepEqual(downloads, [['2026-12-09.png', bytes]]);
assert.deepEqual(reads, ['/perlin/screenshots/2026-12-09.png']);
const offer = Module.perlinOfferDownload;
Module.perlinOfferDownload = undefined;
screenshot('/perlin/screenshots/ignored.png');
assert.equal(reads.length, 1);
Module.perlinOfferDownload = offer;
Module.FS.readFile = () => { throw new Error('missing file'); };
screenshot('/perlin/screenshots/missing.png');
assert.equal(warnings.length, 1);
assert.match(warnings[0], /missing file/);
assert.equal(downloads.length, 1);

// The native ZIP buffer can be reused as soon as the callback returns.
context.HEAPU8 = new Uint8Array([0, 1, 2, 3, 0]);
const offerDownload = functions.get('perlin_js_offer_download').runInContext(context);
offerDownload('world.zip', 1, 3);
context.HEAPU8.fill(0);
assert.deepEqual(downloads[1], ['world.zip', bytes]);

for (const [value, expected] of [['webgpu', 1], ['gles', 2], ['auto', 0], [undefined, 0], [null, 0], [1, 0]]) {
    Module.perlinRendererOverride = value;
    assert.equal(rendererOverride(), expected);
}
console.log(`Embedded JavaScript: ${checked} protected macro bodies parsed; screenshot, download and renderer callbacks passed`);
