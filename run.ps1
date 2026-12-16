param(
    [string]$Program = (Join-Path $PSScriptRoot 'examples\01-immediate.yo')
)

$ErrorActionPreference = 'Stop'
$buildDir = Join-Path $PSScriptRoot 'build'
New-Item -ItemType Directory -Path $buildDir -Force | Out-Null
$executable = Join-Path $buildDir 'cpu.exe'

& gcc -std=c11 -Wall -Wextra -Wpedantic -Werror -O2 -o $executable `
    (Join-Path $PSScriptRoot 'cpu.c') (Join-Path $PSScriptRoot 'cpu_common.c')
if ($LASTEXITCODE -ne 0) { throw 'Compilation failed.' }

$json = Get-Content -LiteralPath $Program -Raw | & $executable
if ($LASTEXITCODE -ne 0) { throw 'Simulator failed.' }
$states = ($json -join "`n") | ConvertFrom-Json
$statusNames = @{ 1 = 'AOK'; 2 = 'HLT'; 3 = 'ADR'; 4 = 'INS' }
$step = 0
$states | ForEach-Object {
    $step++
    [pscustomobject]@{
        Step = $step
        PC = $_.PC
        RAX = $_.REG.rax
        RBX = $_.REG.rbx
        Status = $statusNames[[int]$_.STAT]
    }
} | Format-Table -AutoSize
