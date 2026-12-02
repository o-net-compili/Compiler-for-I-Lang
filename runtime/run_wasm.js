#!/usr/bin/env node
'use strict';

const fs = require('node:fs');

function format(value, type) {
    if (type === 'boolean') return value ? 'true' : 'false';
    if (type === 'real' && Number.isInteger(value) && !String(value).includes('e')) return `${value}.0`;
    return String(value);
}

function argument(text, type) {
    if (type === 'integer' && /^[+-]?\d+$/.test(text)) {
        const value = BigInt(text);
        if (value >= -(1n << 63n) && value < (1n << 63n)) return value;
    }
    if (type === 'real' && text.trim() !== '' && Number.isFinite(Number(text))) return Number(text);
    if (type === 'boolean' && ['true', 'false', '0', '1'].includes(text))
        return text === 'true' || text === '1' ? 1 : 0;
    throw new Error(`invalid ${type} argument '${text}'`);
}

function instantiate(bytes, writeLine = console.log) {
    const module = new WebAssembly.Module(bytes);
    const sections = WebAssembly.Module.customSections(module, 'imp.signatures');
    if (sections.length !== 1) throw new Error('missing imp.signatures metadata');
    const signatures = JSON.parse(Buffer.from(sections[0]).toString('utf8'));
    const values = [];
    const reasons = {
        1: 'array index out of bounds (indices start at 1)',
        2: 'WebAssembly heap exhausted',
        3: 'non-void routine reached its end without returning a value',
        4: 'array length mismatch',
        5: 'invalid array size',
        6: 'integer-to-boolean conversion requires 0 or 1',
        7: 'global variable accessed before its initialization',
    };
    const instance = new WebAssembly.Instance(module, { env: {
        print_integer(value) { values.push(format(value, 'integer')); },
        print_real(value) { values.push(format(value, 'real')); },
        print_boolean(value) { values.push(format(value, 'boolean')); },
        print_end() { writeLine(values.join(' ')); values.length = 0; },
        fail(reason) { throw new Error(reasons[reason] || `runtime failure ${reason}`); },
    } });
    return { instance, signatures };
}

function main(args) {
    const file = args.shift();
    if (!file) throw new Error('Usage: node runtime/run_wasm.js module.wasm [--entry name] [--show-result] [-- args...]');
    let entry = 'main', showResult = false, inputs = [];
    for (let i = 0; i < args.length; ++i) {
        if (args[i] === '--entry' && i + 1 < args.length) entry = args[++i];
        else if (args[i] === '--show-result') showResult = true;
        else if (args[i] === '--') { inputs = args.slice(i + 1); break; }
        else throw new Error(`unexpected argument '${args[i]}'`);
    }
    const { instance, signatures } = instantiate(fs.readFileSync(file));
    if (!Object.hasOwn(signatures, entry))
        throw new Error(`routine '${entry}' was not exported. Available routines: ${Object.keys(signatures).join(', ')}`);
    const signature = signatures[entry];
    if (inputs.length !== signature.params.length)
        throw new Error(`routine '${entry}' expects ${signature.params.length} arguments, got ${inputs.length}`);
    if (showResult && ['array', 'record'].includes(signature.result))
        throw new Error('print aggregate fields inside the source program to display this result');
    const values = inputs.map((text, i) => argument(text, signature.params[i]));
    const result = instance.exports[entry](...values);
    if (showResult && signature.result !== 'void') console.log(format(result, signature.result));
}

module.exports = { instantiate };
if (require.main === module) {
    try { main(process.argv.slice(2)); }
    catch (error) { console.error(`Execution error: ${error.message}`); process.exitCode = 1; }
}
