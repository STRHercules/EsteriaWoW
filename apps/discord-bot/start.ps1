# Builds the Discord bot and (re)starts it beside the world server. Settings, including the token, stay in -EnvFile,
# outside the repo. See README.md.
#   powershell -NoProfile -File apps/discord-bot/start.ps1
[CmdletBinding()]
param(
    [string]$EnvFile = 'G:\housing-build\stage\discord-bot\bot.env',
    [string]$Network = 'esteriawow_ac-network'
)

$ErrorActionPreference = 'Stop'
if (-not (Select-String -LiteralPath $EnvFile -Pattern '^DISCORD_TOKEN=\S' -Quiet)) {
    throw "Put the bot token after DISCORD_TOKEN= in $EnvFile first."
}

& docker build -q -t esteria-discord-bot $PSScriptRoot
if ($LASTEXITCODE -ne 0) { throw 'Build failed.' }
if (& docker ps -aq -f 'name=^esteria-discord-bot$') { & docker rm -f esteria-discord-bot | Out-Null }
& docker run -d --name esteria-discord-bot --restart unless-stopped --network $Network --env-file $EnvFile `
    --log-opt max-size=5m --log-opt max-file=2 esteria-discord-bot
if ($LASTEXITCODE -ne 0) { throw 'Start failed.' }
