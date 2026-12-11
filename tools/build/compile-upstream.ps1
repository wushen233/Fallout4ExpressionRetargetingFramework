param(
    [string]$DependencyRoot = (Join-Path ([System.IO.Path]::GetTempPath()) "FERF-commonlibf4-0a06cb76"),
    [switch]$StageCandidate
)

$ErrorActionPreference = "Stop"
$PSNativeCommandUseErrorActionPreference = $true
$revision = "0a06cb76c87db1c7b994772327b0b453899e7531"
$sharedRevision = "5408d22adf937cc00e0ccd4bdeef66021172884d"
$uiRevision = "acabd633c9d3b9c774247c635b6fe2a22f9807ea"
$origin = "https://github.com/Dear-Modding-FO4/commonlibf4.git"
$project = (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path
if (-not (Test-Path $DependencyRoot)) {
    git clone $origin $DependencyRoot
}
$DependencyRoot = (Resolve-Path $DependencyRoot).Path
if ((git -C $DependencyRoot remote get-url origin).Trim() -ne $origin) {
    throw "Unexpected CommonLibF4 remote; select a fresh dependency directory."
}
if (@(git -C $DependencyRoot status --porcelain --ignore-submodules=none).Count -ne 0) {
    throw "Dependency checkout is dirty."
}
git -C $DependencyRoot fetch --no-tags origin $revision
git -C $DependencyRoot checkout --detach $revision
git -C $DependencyRoot submodule update --init --recursive
if ((git -C $DependencyRoot rev-parse HEAD).Trim() -ne $revision -or
    (git -C (Join-Path $DependencyRoot "lib/commonlib-shared") rev-parse HEAD).Trim() -ne $sharedRevision -or
    (git -C (Join-Path $DependencyRoot "lib/dearmoddingui-api") rev-parse HEAD).Trim() -ne $uiRevision) {
    throw "Dependency identity mismatch."
}
$submodules = git -C $DependencyRoot submodule status --recursive
$submodules | Write-Host
if ($submodules | Where-Object { $_ -match '^[-+U]' }) {
    throw "Uninitialized or mismatched recursive dependency."
}
if (@(git -C $DependencyRoot status --porcelain --ignore-submodules=none).Count -ne 0) {
    throw "Dependency checkout changed during preparation."
}
$env:FERF_COMMONLIBF4_ROOT = $DependencyRoot
Push-Location $project
try {
    if (@(git status --porcelain --ignore-submodules=none).Count -ne 0) { throw "FERF checkout must be clean." }
    $commit = (git rev-parse HEAD).Trim()
    # A fresh configuration uses the pinned upstream's false defaults for
    # commonlib_ini/json/toml/xbyak/random. Do not pass subproject options
    # before xmake has loaded their definitions.
    xmake f -c -y -m releasedbg -a x64 --toolchain=msvc --ferf_build_plugin=y
    $inventory = Join-Path $project "build/ferf-target-inventory.txt"
    New-Item -ItemType Directory -Force (Split-Path $inventory) | Out-Null
    Remove-Item $inventory -ErrorAction SilentlyContinue
    foreach ($target in @("FERF", "commonlibf4", "commonlib-shared", "dearmoddingui-api", "ferf_core")) {
        xmake show -t $target | Tee-Object -FilePath $inventory -Append
    }
    xmake build -y FERF
    $dll = Join-Path $project "data/F4SE/Plugins/FERF.dll"
    if (-not (Test-Path $dll -PathType Leaf)) { throw "FERF.dll not produced." }
    $bytes = [IO.File]::ReadAllBytes($dll)
    if ($bytes.Length -lt 64 -or $bytes[0] -ne 0x4D -or $bytes[1] -ne 0x5A) {
        throw "Not a PE image."
    }
    $pe = [BitConverter]::ToInt32($bytes, 0x3C)
    if ($pe -lt 0 -or $pe -gt ($bytes.Length - 26) -or
        [BitConverter]::ToUInt32($bytes, $pe) -ne 0x4550 -or
        [BitConverter]::ToUInt16($bytes, ($pe + 4)) -ne 0x8664 -or
        [BitConverter]::ToUInt16($bytes, ($pe + 24)) -ne 0x20B) {
        throw "Expected AMD64 PE32+."
    }
    if (-not [Text.Encoding]::ASCII.GetString($bytes).Contains($commit)) {
        throw "Built DLL lacks the clean source commit identity."
    }
    $hash = (Get-FileHash $dll -Algorithm SHA256).Hash
    Write-Host "FERF commit=$commit"
    Write-Host "CommonLibF4 commit=$revision"
    Write-Host "FERF.dll SHA256=$hash bytes=$($bytes.Length)"
    Write-Host "Compile/link validation only; no live game test."
    if ($StageCandidate) {
        # Locate the repository actually populated by xmake on this fresh CI runner.
        xmake repo -l
        $roots = @()
        if ($env:LOCALAPPDATA) { $roots += (Join-Path $env:LOCALAPPDATA ".xmake") }
        if ($env:USERPROFILE) { $roots += (Join-Path $env:USERPROFILE ".xmake") }
        if ($env:XMAKE_GLOBALDIR) {
            $roots += $env:XMAKE_GLOBALDIR
            $roots += (Join-Path $env:XMAKE_GLOBALDIR ".xmake")
        }
        $recipeRoots = @(
            foreach ($root in ($roots | Select-Object -Unique)) {
                $repositories = Join-Path $root "repositories"
                if (Test-Path $repositories) {
                    Get-ChildItem $repositories -Directory | Where-Object {
                        Test-Path (Join-Path $_.FullName "packages/s/spdlog/xmake.lua")
                    } | ForEach-Object { $_.FullName }
                }
            }
        ) | Sort-Object -Unique
        if (@($recipeRoots).Count -ne 1) {
            throw "Could not uniquely identify the actual spdlog recipe checkout."
        }
        $archive = Join-Path $project "build/spdlog-v1.16.0.zip"
        Invoke-WebRequest -Uri "https://github.com/gabime/spdlog/archive/refs/tags/v1.16.0.zip" -OutFile $archive
        # The package recipe and archive SHA are checked again by the staging tool.
        $output = Join-Path $project "build/FERF-0.3.10-OG-Shadow-$($commit.Substring(0,8)).zip"
        python tools/distribution/stage_candidate.py --project $project --dependency-root $DependencyRoot --recipe-root $recipeRoots --spdlog-archive $archive --dll $dll --target-inventory $inventory --output $output
    }
} finally {
    Pop-Location
}
