param(
    [Parameter(Mandatory=$true)][string]$QtPrefix,
    [Parameter(Mandatory=$true)][string]$CompilerBin,
    [string]$BuildDir
)
$ErrorActionPreference = 'Stop'
$env:PATH = "$CompilerBin;$QtPrefix/bin;" + $env:PATH
$projectRoot = $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($BuildDir)) { $BuildDir = Join-Path $projectRoot 'build' }
# Some MinGW Qt tools cannot write generated files through non-ASCII paths.
# The junction is only an alternate spelling; sources and build files stay here.
if ($projectRoot -match '[^\x00-\x7F]') {
    $pathHasher = [Security.Cryptography.SHA256]::Create()
    try { $hashBytes = $pathHasher.ComputeHash([Text.Encoding]::UTF8.GetBytes($projectRoot)) }
    finally { $pathHasher.Dispose() }
    $identifier = ([BitConverter]::ToString($hashBytes)).Replace('-', '').Substring(0, 12)
    $aliasParent = Join-Path ([IO.Path]::GetTempPath()) 'BottleLabPaths'
    New-Item -ItemType Directory -Path $aliasParent -Force | Out-Null
    $aliasPath = Join-Path $aliasParent $identifier
    if (Test-Path -LiteralPath $aliasPath) {
        $aliasItem = Get-Item -LiteralPath $aliasPath
        if ($aliasItem.LinkType -ne 'Junction' -or @($aliasItem.Target)[0] -ne $projectRoot) {
            throw 'Build path alias is occupied by an unrelated directory'
        }
    } else {
        New-Item -ItemType Junction -Path $aliasPath -Target $projectRoot | Out-Null
    }
    $rootPrefix = $projectRoot.TrimEnd('\','/')
    $buildAbsolute = [IO.Path]::GetFullPath($BuildDir)
    if ($buildAbsolute.StartsWith($rootPrefix + '\', [StringComparison]::OrdinalIgnoreCase)) {
        $BuildDir = Join-Path $aliasPath $buildAbsolute.Substring($rootPrefix.Length + 1)
    } elseif ($buildAbsolute -match '[^\x00-\x7F]') {
        throw 'Use a build directory inside this project, or an ASCII build path'
    }
    $projectRoot = $aliasPath
    Write-Output 'Using an ASCII path alias for the Qt build tools.'
}
cmake -S "$projectRoot/cpp" -B $BuildDir -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$QtPrefix" "-DCMAKE_CXX_COMPILER=$CompilerBin/g++.exe"
if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed' }
cmake --build $BuildDir --parallel 4
if ($LASTEXITCODE -ne 0) { throw 'C++ build failed' }
$deployDir = Join-Path $projectRoot 'bin'
New-Item -ItemType Directory -Force -Path $deployDir | Out-Null
Copy-Item -LiteralPath "$BuildDir/BottleLab.exe" -Destination "$deployDir/BottleLabStudio.exe" -Force
foreach ($test in @('BottleLabTests.exe','BottleLabDatabaseTests.exe','BottleLabRemoteTests.exe')) {
    Copy-Item -LiteralPath (Join-Path $BuildDir $test) -Destination $deployDir -Force
}
& "$QtPrefix/bin/windeployqt.exe" --release --no-translations --no-opengl-sw --no-compiler-runtime "$deployDir/BottleLabStudio.exe"
if ($LASTEXITCODE -ne 0) { throw 'Qt deployment failed' }
New-Item -ItemType Directory -Force -Path "$deployDir/sqldrivers" | Out-Null
Copy-Item -LiteralPath "$QtPrefix/bin/Qt6Sql.dll" -Destination $deployDir -Force
Copy-Item -LiteralPath "$QtPrefix/plugins/sqldrivers/qsqlite.dll" -Destination "$deployDir/sqldrivers" -Force
Copy-Item -LiteralPath "$QtPrefix/bin/Qt6Test.dll" -Destination $deployDir -Force
Copy-Item -LiteralPath "$QtPrefix/plugins/platforms/qoffscreen.dll" -Destination "$deployDir/platforms" -Force
foreach ($dll in @('libstdc++-6.dll','libgcc_s_seh-1.dll','libwinpthread-1.dll')) {
    $target = Join-Path $deployDir $dll
    if (-not (Test-Path -LiteralPath $target) -or (Get-FileHash -LiteralPath "$CompilerBin/$dll").Hash -ne (Get-FileHash -LiteralPath $target).Hash) {
        Copy-Item -LiteralPath "$CompilerBin/$dll" -Destination $deployDir -Force
    }
}
Write-Output "C++ studio executable ready: $PSScriptRoot/bin/BottleLabStudio.exe"
