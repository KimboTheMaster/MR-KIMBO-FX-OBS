param(
    [Parameter(Mandatory)]
    [string]$IsccPath,
    [string]$CMakePath = 'cmake'
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true

Push-Location (Join-Path $PSScriptRoot '..')
try {
    $versionLine = Select-String -LiteralPath 'build_x64/CMakeCache.txt' -Pattern '^CMAKE_PROJECT_VERSION:STATIC=(\d+\.\d+\.\d+)$'
    if (-not $versionLine) { throw 'No se encontró la versión en build_x64/CMakeCache.txt' }
    $version = $versionLine.Matches[0].Groups[1].Value
    $artifactVersion = $version.Replace('.', '_')
    $zip = "MR_KIMBO_FX_${artifactVersion}_WINDOWS.zip"
    $setup = "installer-output/MR_KIMBO_FX_${artifactVersion}_SETUP.exe"

    # Stage this build alone so retries cannot package shaders left by another version.
    $staging = Join-Path $pwd ('.work/package-' + [guid]::NewGuid())
    & $CMakePath --install build_x64 --config Release --prefix $staging
    $plugin = Join-Path $staging 'obs-studio/plugins/mr-kimbo-fx'
    if (-not (Test-Path (Join-Path $plugin 'bin/64bit/mr-kimbo-fx.dll'))) {
        throw 'Falta mr-kimbo-fx.dll en el paquete'
    }
    $shaders = @(Get-ChildItem (Join-Path $plugin 'data/effects') -Filter 'mkfx-*.effect')
    if ($shaders.Count -ne 23) { throw "Se esperaban 23 shaders, hay $($shaders.Count)" }

    Compress-Archive -LiteralPath (Join-Path $staging 'obs-studio') -DestinationPath $zip -Force
    & $IsccPath "/DPluginVersion=$version" "/DPackagePluginDir=$plugin" 'installer/MR_KIMBO_FX.iss'
    if (-not (Test-Path $setup)) { throw 'No se generó el instalador' }
    if ($env:GITHUB_OUTPUT) {
        @("version=$artifactVersion", "setup=$setup", "zip=$zip", "package=$plugin") |
            Add-Content -LiteralPath $env:GITHUB_OUTPUT -Encoding utf8
    }
}
finally {
    Pop-Location
}
