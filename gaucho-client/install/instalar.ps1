# Instala gaucho.dll en ETS2 y escribe gaucho.ini. Lo ejecuta instalar.bat.
param([string]$Server, [string]$Name, [string]$Game, [string]$ConfigHome = "$env:LOCALAPPDATA\Gaucho", [switch]$SkipConnection)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$relative = 'steamapps\common\Euro Truck Simulator 2'

if (-not $Game) {
    $steam = (Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath
    $libraries = @($steam)
    if ($steam -and (Test-Path "$steam\steamapps\libraryfolders.vdf")) {
        $libraries += Select-String -Path "$steam\steamapps\libraryfolders.vdf" -Pattern '"path"\s+"(.+)"' |
            ForEach-Object { $_.Matches[0].Groups[1].Value -replace '\\\\', '\' }
    }
    $Game = $libraries | Where-Object { $_ } | ForEach-Object { Join-Path $_ $relative } |
        Where-Object { Test-Path "$_\bin\win_x64\eurotrucks2.exe" } | Select-Object -First 1
}
if (-not $Game -or -not (Test-Path "$Game\bin\win_x64\eurotrucks2.exe")) { throw 'No encontre ETS2. Espera a que Steam termine de instalarlo.' }
if (Get-Process eurotrucks2 -ErrorAction SilentlyContinue) { throw 'Cerra ETS2 y volve a intentar.' }

if (-not $Server) { $Server = (Get-Content "$here\servidor.txt" -TotalCount 1).Trim() }
while (-not $Name) { $Name = (Read-Host 'Nombre del jugador (distinto al de la otra PC)').Trim() }

$plugins = "$Game\bin\win_x64\plugins"
New-Item -ItemType Directory -Force $plugins, $ConfigHome | Out-Null
Copy-Item "$here\gaucho.dll" $plugins -Force
# Experimentos anteriores que chocan con esta version
Remove-Item "$plugins\gaucho-aparicion.dll", "$plugins\gaucho-observador.dll" -ErrorAction SilentlyContinue
$ini = "$ConfigHome\gaucho.ini"
if (Test-Path $ini) { Copy-Item $ini "$ini.anterior" -Force }
# UTF-8 sin BOM: el plugin envia el nombre tal cual y el protocolo usa UTF-8
[IO.File]::WriteAllText($ini, "[gaucho]`r`nserver=$Server`r`nport=4700`r`nname=$Name`r`noverlay=1`r`nfov=80.8`r`n", (New-Object Text.UTF8Encoding $false))
Write-Host "Plugin instalado en $plugins"
Write-Host "Servidor: $Server   Nombre: $Name"

if (-not $SkipConnection) {
    try {
        Invoke-WebRequest "http://${Server}:4701/players" -UseBasicParsing -TimeoutSec 5 | Out-Null
        Write-Host 'Conexion con el servidor: OK' -ForegroundColor Green
    } catch {
        Write-Host 'No llego al servidor. Revisa que este prendido y que las dos PCs usen la misma red.' -ForegroundColor Yellow
    }
}
