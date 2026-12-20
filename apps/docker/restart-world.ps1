# Restarts the live world server the graceful way: players get the countdown, everyone is saved, then it stops.
# With -Binary it also installs a new worldserver, keeping the old one beside it.
#   powershell -NoProfile -File apps/docker/restart-world.ps1 [-Binary <path to worldserver>] [-Container housing-stage]
[CmdletBinding()]
param(
    [string]$Container = 'housing-stage',
    [string]$Binary,
    [int]$StopSeconds = 180
)

$ErrorActionPreference = 'Stop'

function Invoke-Docker {
    & docker @args
    if ($LASTEXITCODE -ne 0) {
        throw "docker $($args[0]) failed (exit $LASTEXITCODE)."
    }
}

if ($Binary -and -not (Test-Path -LiteralPath $Binary -PathType Leaf)) {
    throw "No such file: $Binary"
}

Invoke-Docker stop -t $StopSeconds $Container
$exitCode = [int](& docker inspect -f '{{.State.ExitCode}}' $Container)
if ($exitCode -ne 0) {
    # 137 means it outlived the wait and was killed. Saves may be missing, so leave it down for a look.
    throw "$Container did not stop cleanly (exit $exitCode). Check its log before starting it again."
}

if ($Binary) {
    $target = '/azerothcore/env/dist/bin/worldserver'
    $backup = "$target.$(Get-Date -Format yyyyMMdd-HHmmss)"
    $local = Join-Path ([IO.Path]::GetTempPath()) 'worldserver.previous'
    Invoke-Docker cp "${Container}:$target" $local
    Invoke-Docker cp $local "${Container}:$backup"
    Remove-Item -LiteralPath $local
    Invoke-Docker cp $Binary "${Container}:$target"
    Write-Output "Previous worldserver kept as $backup"
}

Invoke-Docker start $Container

# The social service link shares this container's network, which a restart replaces
if (& docker ps -aq -f 'name=^stage-chat-forward$') {
    Invoke-Docker restart stage-chat-forward
}
