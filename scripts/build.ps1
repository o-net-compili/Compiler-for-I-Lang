param([string]$Compiler = '')
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
Push-Location -LiteralPath $projectRoot
try {
    if (!$Compiler) {
        foreach ($name in @('g++', 'clang++')) {
            $found = Get-Command $name -ErrorAction SilentlyContinue
            if ($found) { $Compiler = $found.Source; break }
        }
    }
    if (!$Compiler -and (Test-Path -LiteralPath 'C:/ghcup/ghc')) {
        $installed = Get-ChildItem -LiteralPath 'C:/ghcup/ghc' -Directory |
            Sort-Object Name -Descending
        foreach ($version in $installed) {
            $candidate = Join-Path $version.FullName 'mingw/bin/clang++.exe'
            if (Test-Path -LiteralPath $candidate) { $Compiler = $candidate; break }
        }
    }
    if (!$Compiler) { throw 'Install a C++17 GCC/MinGW compiler or pass -Compiler with its path.' }
    New-Item -ItemType Directory -Force -Path build | Out-Null
    $lexer = @('src/lexer/Token.cpp', 'src/lexer/Lexer.cpp')
    $parser = $lexer + @('src/parser/Ast.cpp', 'src/parser/AstPrinter.cpp', 'src/parser/Parser.cpp')
    $analyzer = $parser + @('src/analyzer/SemanticAnalyzer.cpp')
    $targets = @(
        @{ Name = 'dump_tokens'; Sources = $lexer + 'src/tools/dump_tokens.cpp' },
        @{ Name = 'dump_ast'; Sources = $parser + 'src/tools/dump_ast.cpp' },
        @{ Name = 'analyze'; Sources = $analyzer + 'src/tools/analyze.cpp' },
        @{ Name = 'lexer_tests'; Sources = $lexer + 'tests/lexer_tests.cpp' },
        @{ Name = 'parser_tests'; Sources = $parser + 'tests/parser_tests.cpp' },
        @{ Name = 'imp_compile'; Sources = $analyzer + @('src/codegen/WasmGenerator.cpp', 'src/tools/compile.cpp') }
    )
    foreach ($target in $targets) {
        Write-Host "Building $($target.Name)"
        & $Compiler -std=c++17 -static -Wall -Wextra -Isrc @($target.Sources) -o "build/$($target.Name).exe"
        if ($LASTEXITCODE -ne 0) { throw "Build failed for $($target.Name)" }
    }
    & ./build/lexer_tests.exe
    if ($LASTEXITCODE -ne 0) { throw 'Lexer checks failed' }
    & ./build/parser_tests.exe
    if ($LASTEXITCODE -ne 0) { throw 'Parser checks failed' }
    & node tests/codegen_tests.js build/imp_compile.exe
    if ($LASTEXITCODE -ne 0) { throw 'Code generation checks failed' }
} finally { Pop-Location }
