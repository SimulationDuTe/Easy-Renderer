<#
  交错复测（A/B 对比专用）
  顺序测“1线程跑5次、2线程跑5次……”会让机器越跑越热，后面的配置天然吃亏。
  本脚本每一轮都把全部配置各跑一次，使温度/频率漂移均匀作用到每个配置上。
  共 4 轮，每项配置取最小值。

  用法：& thesis\benchmark\run_ab.ps1
#>
param([int]$Rounds = 4)

$ErrorActionPreference = "Continue"
$HERE = Split-Path -Parent $MyInvocation.MyCommand.Path
$ROOT = (Resolve-Path (Join-Path $HERE "..\..")).Path
Set-Location $ROOT

$B     = Join-Path $HERE "bench.exe"
$NS    = Join-Path $HERE "bench_nosimd.exe"
$MULTI = "thesis/benchmark/scenes/multi.txt"

$log = New-Object System.Collections.Generic.List[string]
function Emit([string]$l) { $log.Add($l); Write-Output $l }

function One([string]$exe, [string]$scene, [int]$threads, [int]$frames,
             [int]$mip = 1, [int]$normal = 1, [int]$ao = 1, [int]$gamma = 1) {
    $r = & $exe --scene $scene --w 1200 --h 720 --frames $frames --threads $threads `
                --mip $mip --normal $normal --ao $ao --gamma $gamma 2>&1
    if ($r -match "avgMs=([0-9.]+)") { return [double]$Matches[1] }
    return $null
}

function Summarize($acc, $order) {
    foreach ($k in $order) {
        $s = $acc[$k] | Sort-Object
        if ($s.Count -eq 0) { Emit ("{0}`tFAILED" -f $k); continue }
        Emit ("{0}`tbestMs={1:F2}`tfps={2:F2}`tall={3}" -f $k, $s[0], (1000.0 / $s[0]), ($s -join "/"))
    }
}

# ---------- A. 渲染特性开关 ----------
$cfg = @(
    @{ n = "E0_all_on";  mip = 1; nm = 1; ao = 1; g = 1 },
    @{ n = "E1_mip_off"; mip = 0; nm = 1; ao = 1; g = 1 },
    @{ n = "E2_normal_off"; mip = 1; nm = 0; ao = 1; g = 1 },
    @{ n = "E3_ao_off";  mip = 1; nm = 1; ao = 0; g = 1 },
    @{ n = "E4_gamma_off"; mip = 1; nm = 1; ao = 1; g = 0 }
)
$acc = @{}
foreach ($c in $cfg) { $acc[$c.n] = @() }
for ($r = 1; $r -le $Rounds; $r++) {
    foreach ($c in $cfg) {
        $v = One $B $MULTI 32 15 $c.mip $c.nm $c.ao $c.g
        if ($null -ne $v) { $acc[$c.n] += $v }
    }
}
Emit "=== A. 渲染特性开销（场景4，32 线程，$Rounds 轮交错）==="
Summarize $acc ($cfg | ForEach-Object { $_.n })
Emit ""

# ---------- B/C. 线程扩展性 ----------
$ts = @(1, 2, 4, 8, 16, 32)
$accB = @{}; $accC = @{}
foreach ($t in $ts) { $accB["B$t"] = @(); $accC["C$t"] = @() }
for ($r = 1; $r -le $Rounds; $r++) {
    foreach ($t in $ts) {
        $v = One $B $MULTI $t $(if ($t -le 2) { 6 } else { 12 })
        if ($null -ne $v) { $accB["B$t"] += $v }
    }
    foreach ($t in $ts) {
        $v = One $B "scenes/scene5.txt" $t $(if ($t -le 2) { 3 } else { 5 })
        if ($null -ne $v) { $accC["C$t"] += $v }
    }
}
Emit "=== B. 场景4 线程扩展性（$Rounds 轮交错）==="
Summarize $accB ($ts | ForEach-Object { "B$_" })
Emit ""
Emit "=== C. 场景5 线程扩展性（$Rounds 轮交错）==="
Summarize $accC ($ts | ForEach-Object { "C$_" })
Emit ""

# ---------- D. SIMD 对照 ----------
$accD = @{}
foreach ($k in @("D1_multi_simd", "D2_multi_nosimd", "D3_scene5_simd", "D4_scene5_nosimd")) { $accD[$k] = @() }
for ($r = 1; $r -le $Rounds; $r++) {
    $v = One $B  $MULTI 1 6;               if ($null -ne $v) { $accD["D1_multi_simd"] += $v }
    $v = One $NS $MULTI 1 6;               if ($null -ne $v) { $accD["D2_multi_nosimd"] += $v }
    $v = One $B  "scenes/scene5.txt" 1 3;  if ($null -ne $v) { $accD["D3_scene5_simd"] += $v }
    $v = One $NS "scenes/scene5.txt" 1 3;  if ($null -ne $v) { $accD["D4_scene5_nosimd"] += $v }
}
Emit "=== D. SIMD 开关对照（单线程，$Rounds 轮交错）==="
Summarize $accD @("D1_multi_simd", "D2_multi_nosimd", "D3_scene5_simd", "D4_scene5_nosimd")
Emit ""
Emit "ALL DONE"

$out = Join-Path $HERE ("ab_result_" + (Get-Date -Format "yyyyMMdd_HHmmss") + ".txt")
[System.IO.File]::WriteAllLines($out, $log, (New-Object System.Text.UTF8Encoding($false)))
Write-Output "结果已写入: $out"
