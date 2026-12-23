param(
    [ValidateSet('demo', 'all', 'clean', 'p1', 'p2', 'p3', 'p4', 'p5', 'p6', 'p7', 'api', 'practice')]
    [string]$Target = 'demo',
    [string]$Distro = 'Ubuntu-20.04'
)
$ErrorActionPreference = 'Stop'
if (-not (Get-Command wsl.exe -ErrorAction SilentlyContinue)) {
    throw 'WSL is required. Use Linux with GCC, Make and POSIX pthreads.'
}
& wsl.exe -d $Distro --cd $PSScriptRoot -- make $Target
if ($LASTEXITCODE -ne 0) {
    throw "Demo/build failed (exit $LASTEXITCODE). Check GCC and Make in WSL."
}
