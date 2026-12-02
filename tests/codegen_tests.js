'use strict';

const assert = require('node:assert/strict');
const fs = require('node:fs');
const os = require('node:os');
const path = require('node:path');
const { spawnSync } = require('node:child_process');
const { instantiate } = require('../runtime/run_wasm');

const compiler = path.resolve(process.argv[2] || 'build/imp_compile.exe');
const root = path.resolve(__dirname, '..');
const temporary = fs.mkdtempSync(path.join(os.tmpdir(), 'imp-codegen-'));
let checks = 0;

function compile(source, optimize) {
    const input = path.join(temporary, 'test.imp');
    const output = path.join(temporary, 'test.wasm');
    fs.writeFileSync(input, source);
    const run = spawnSync(compiler, [input, '-o', output, ...(optimize ? [] : ['--no-optimize'])],
        { encoding: 'utf8', timeout: 15000 });
    if (run.error) throw run.error;
    return { ...run, output };
}
function execute(source, expectedLines, expectedResult, entry = 'main', args = []) {
    for (const optimize of [false, true]) {
        const compiled = compile(source, optimize);
        assert.equal(compiled.status, 0, compiled.stderr);
        const bytes = fs.readFileSync(compiled.output);
        assert(WebAssembly.validate(bytes), 'generated module must validate');
        const lines = [];
        const { instance } = instantiate(bytes, line => lines.push(line));
        const result = instance.exports[entry](...args);
        assert.deepEqual(lines, expectedLines);
        assert.equal(result, expectedResult);
        checks++;
    }
}
function runtimeError(source, pattern) {
    for (const optimize of [false, true]) {
        const compiled = compile(source, optimize);
        assert.equal(compiled.status, 0, compiled.stderr);
        assert.throws(() => instantiate(fs.readFileSync(compiled.output)).instance.exports.main(), pattern);
        checks++;
    }
}
function rejected(source, pattern) {
    for (const optimize of [false, true]) {
        const compiled = compile(source, optimize);
        assert.equal(compiled.status, 1, compiled.stderr);
        assert.match(compiled.stderr, pattern);
        checks++;
    }
}
function sample(name) { return fs.readFileSync(path.join(root, 'samples', name), 'utf8'); }

try {
    execute(sample('codegen_demo.imp'), ['120', '100', '40', '30', '20', '10', '11.5 0.0 1', '8 true']);
    execute(sample('codegen_record_parameter.imp'), ['1 2', '4 6']);
    execute(sample('codegen_record_return.imp'), ['9 1.5 true', '3 2.5 true', 'false']);
    execute(sample('codegen_record_array.imp'), ['7 0 0', '8 1 1', '1', '20', '20', '3']);
    execute(sample('codegen_recursive_record.imp'), ['0 0', '10 4']);
    const conversionError = sample('codegen_conversion_error.imp');
    execute(conversionError, [], 0, 'toBoolean', [0n]);
    execute(conversionError, [], 1, 'toBoolean', [1n]);
    runtimeError(conversionError, /integer-to-boolean conversion requires 0 or 1/);
    const samples = [
        ['01_1_shadowing.imp', 'foo', ['20'], 10n],
        ['02_variables_type_inference.imp', 'demonstrateVariables', ['10 3.14 false']],
        ['03_expression_bodied_routine.imp', 'multiply', [], 42n, [6n, 7n]],
        ['04_if_else_return.imp', 'findMax', [], 9n, [3n, 9n]],
        ['05_while_loop.imp', 'countdown', ['5', '4', '3', '2', '1']],
        ['06_for_loop_range_reverse.imp', 'printRange', ['10', '9', '8', '7', '6', '5', '4', '3', '2', '1']],
        ['07_record_dotted_access.imp', 'createPoint', ['0.0 1.5']],
        ['08_array_1based_indexing.imp', 'initializeArray', ['100 999']],
        ['10_forward_declaration_mutual_recursion.imp', 'isEven', [], 1, [10n]],
        ['11_boolean_operators_extended_not.imp', 'testBooleanLogic', ['false true true false']],
        ['12_assignment_conversion_table.imp', 'testTypeConversions', ['8', '1', '1.0']],
        ['13_reference_semantics_user_types.imp', 'testReferenceSemantics', ['99.0 2.0']],
        ['14_sizeless_array_parameter.imp', 'testSizelessArray', ['100', '40', '30', '20', '10']],
        ['15_recursion_factorial.imp', 'testFactorial', ['120']],
        ['16_nested_records.imp', 'testNestedRecords', ['0.0 10.0 5.0 0.0']],
        ['17_array_of_records.imp', 'testArrayOfRecords', ['1.0 1.0 2.0 4.0']],
        ['18_structures_as_parameters.imp', 'testStructuresAsParameters', ['4.0 6.0', '15']],
    ];
    for (const [file, entry, lines, result, args] of samples) execute(sample(file), lines, result, entry, args);
    execute(sample('09_for_loop_over_array.imp') + '\nroutine main() is var a: RealArray; printArrayElements(a) end',
        ['0.0', '0.0', '0.0', '0.0', '0.0']);
    execute(sample('demo_lexer_highlights.imp') + '\nroutine main() is var a: array [2] integer; print sumArray(a) end', ['0']);
    execute('routine main() is var a is 9; if true then var a is 2; print a end; print a end', ['2', '9']);
    execute('routine main() is var a is 2; type R is record var n: integer is 3 end; var r: R; print r.n, a end', ['3 2']);
    execute('type R is record var a is 2; var b is a + 3 end\nroutine main() is var r: R; print r.a, r.b end', ['2 5']);
    execute('routine main() is var n is 2; type A is array [n] integer; if true then var n is 3; var a: A; print a.size, n end end', ['2 3']);
    execute('routine main() is var x is 8; type R is record var a is x end; if true then var x is 2; var r: R; print r.a, x end end', ['8 2']);
    execute('type R is record var n is 2; var data: array [n] integer end\nroutine main() is var r: R; print r.data.size end', ['2']);
    execute('var x is 8\ntype R is record var a is x end\nroutine main() is var x is 2; var r: R; print r.a, x end', ['8 2']);
    execute('var g is f()\nroutine f(): integer => 42\nroutine main() is print g end', ['42']);
    execute('routine main() is var a: array [2] array [2] integer; a[1][1] := 7; print a[1][1], a[2][1] end', ['7 0']);
    execute('routine main() is var n is 10000; var a: array [n] integer; a[n] := 42; print a[n], a.size end', ['42 10000']);
    execute('routine main() is var a: array [0] integer; for x in a loop print x end; for i in 2 .. 1 loop print i end; print a.size end', ['0']);
    execute('routine main() is for i in 9223372036854775807 .. 9223372036854775807 loop print i end end', ['9223372036854775807']);
    execute('routine main() is print 9223372036854775807 + 1, -7 / 2, -7 % 2, 1 + 2.5, 3 < 4.0 end',
        ['-9223372036854775808 -3 -1 3.5 true']);
    execute('routine main() is var a: integer is -2.5; var b: boolean is 1; print a, b end', ['-3 true']);
    execute('routine main() is var a: integer is 4503599627370495.0; var b: integer is 2.49; var c: integer is -2.49; print a, b, c end',
        ['4503599627370495 2 -2']);
    execute('var g is 2\nroutine init(): integer is g := g + 3; return g end\nvar h is init()\nroutine main() is print g, h end', ['5 5']);
    execute('routine f(n: integer, a: array [n] integer): integer => a.size\nroutine main() is var a: array [2] integer; print f(2, a) end', ['2']);
    execute('routine make(n: integer): array [n] integer is var a: array [n] integer; return a end\nroutine main() is var a is make(2); var b is a; print b.size end', ['2']);
    execute('var n is 2\ntype A is array [n] integer\nroutine main() is var n is 3; var a: A; var b: A is a; print b.size, n end', ['2 3']);
    execute('var n is 2\ntype A is array [n] integer\nroutine f(n: integer, a: A) is print n, a.size end\nroutine main() is var a: A; f(3,a) end', ['3 2']);
    execute('var g is 0\nroutine effect(): integer is g := g + 1; print g; return g end\nroutine main() is var unused is effect(); print 10, effect(); print g end', ['1', '2', '10 2', '2']);
    execute('routine copy(a: array [] integer): array [] integer => a\nroutine main() is var a: array [2] integer; var b is copy(a); b[2] := 8; print a[2], a = b end', ['8 true']);
    execute('routine main() is var a: array [2] integer; a[1] := 2; a[2] := 3; for x in a reverse loop print x end end', ['3', '2']);
    execute('routine main() is print true = false, true /= false, not (1 > 2) end', ['false true true']);
    runtimeError(sample('codegen_bounds_error.imp'), /index out of bounds/);
    runtimeError('routine main() is var a: array [2] integer; print a[0] end', /index out of bounds/);
    runtimeError('routine main() is var a: array [-1] integer end', /invalid array size/);
    runtimeError('routine main() is var b: boolean is 2 end', /requires 0 or 1/);
    runtimeError('routine main() is var unused is 1 / 0 end', /divide by zero/);
    runtimeError('routine f(): integer is if false then return 1 end end\nroutine main() is print f() end', /without returning/);
    runtimeError('routine f(a: array [3] integer) is print a.size end\nroutine main() is var a: array [2] integer; f(a) end', /length mismatch/);
    runtimeError('routine main() is var n is 2; var a: array [n] integer; var b: array [3] integer; n := 3; a := b end', /length mismatch/);
    runtimeError('routine main() is var n is 3; var a: array [2] integer; var b: array [n] integer is a end', /length mismatch/);
    runtimeError('type R is record var x: integer end\nvar first is f()\nvar r: R\nroutine f():integer => r.x\nroutine main() is print first end', /before its initialization/);
    runtimeError('var a: integer is a\nroutine main() is print a end', /before its initialization/);
    execute('routine main() is print 1000000000000000000000.0 end', ['1e+21']);
    rejected('routine main() is print missing end', /undeclared/);
    rejected('routine main() is var x is 1; var x is 2 end', /duplicate/);
    rejected(sample('01_routine_call_print.imp'), /duplicate/);
    rejected('routine f(): integer\nroutine main() is print f() end', /no definition/);
    rejected('routine f(a: integer)\nroutine f(a: real) is end', /parameter mismatch/);
    rejected('routine f(a: array [2] integer)\nroutine f(a: array [3] integer) is end', /parameter mismatch/);
    rejected('type A is record var x: integer end\ntype B is record var y: integer end\nroutine use(a: A) is print a.x end\nroutine main() is var b: B; use(b) end', /incompatible reference types/);
    rejected('type A is record var x: integer end\ntype B is record var x: real end\nroutine make(): A is var b: B; return b end', /incompatible reference types/);
    rejected('routine main() is var a: array [2] integer; var b: array [2.0] integer is a end', /size must be integer/);
    rejected('routine main() is var x: integer; print x.noField end', /field access/);
    rejected('routine main() is var a: array [2] integer; a.size := 1 end', /read-only/);
    rejected('routine main() is if 1 then print 2 end end', /condition must be boolean/);
    rejected('routine main() is for i in 1 .. 3 loop i := 5 end end', /read-only/);
    rejected('routine v() is end\nroutine main() is var x is v() end', /void/);
    rejected('routine main() is var a: array [2] integer; print a[1.0] end', /index must be integer/);
    rejected('routine main() is print 1.2 % 1.0 end', /% requires integers/);
    rejected('routine main() is print true + false end', /compatible operands/);
    console.log(`${checks}/${checks} code generation and execution cases passed`);
} finally {
    // mkdtemp created this exact child of the OS temporary directory.
    if (path.dirname(temporary) === path.resolve(os.tmpdir()) && path.basename(temporary).startsWith('imp-codegen-'))
        fs.rmSync(temporary, { recursive: true });
}
