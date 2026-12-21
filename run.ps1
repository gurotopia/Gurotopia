#requires -Version 5.0
[Diagnostics.CodeAnalysis.SuppressMessageAttribute('PSAvoidUsingWriteHost', '', Justification = 'Interactive console script; Write-Host provides colored prompts and status output.')]
param()
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

$Repo = 'Gurotopia/LoginGurotopiaDev'
$DefaultLocalLoginUrl = 'www.growtopia1.com:8443'
$GuroLoginListen = '127.0.0.1:8443'

$Root = $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($Root)) {
    $Root = Split-Path -Parent $MyInvocation.MyCommand.Path
}
Set-Location -LiteralPath $Root

function Add-MsysRuntimeToPath {
    $candidates = @()
    if (-not [string]::IsNullOrWhiteSpace($env:MSYS2_ROOT)) {
        $candidates += (Join-Path $env:MSYS2_ROOT 'ucrt64\bin')
        $candidates += (Join-Path $env:MSYS2_ROOT 'usr\bin')
    }
    $candidates += 'C:\msys64\ucrt64\bin'
    $candidates += 'C:\msys64\usr\bin'

    $existing = @()
    if (-not [string]::IsNullOrEmpty($env:PATH)) {
        $existing = @($env:PATH -split ';' | Where-Object { -not [string]::IsNullOrWhiteSpace($_) })
    }
    $existingNormalized = @($existing | ForEach-Object { $_.TrimEnd('\').ToLowerInvariant() })

    $toPrepend = @()
    foreach ($dir in $candidates) {
        if (-not (Test-Path -LiteralPath $dir -PathType Container)) { continue }
        $norm = $dir.TrimEnd('\').ToLowerInvariant()
        if ($existingNormalized -contains $norm) { continue }
        $existingNormalized += $norm
        $toPrepend += $dir
    }

    if ($toPrepend.Count -gt 0) {
        $env:PATH = (($toPrepend + $existing) -join ';')
    }
}

function Assert-NoRunningGurotopia {
    param([string]$MainExePath)
    $normalizedTarget = [System.IO.Path]::GetFullPath($MainExePath).ToLowerInvariant()
    $running = @(Get-Process -Name 'main' -ErrorAction SilentlyContinue)
    foreach ($proc in $running) {
        $procPath = ''
        try {
            $procPath = [string]$proc.Path
        } catch {
            $procPath = ''
        }
        if (-not [string]::IsNullOrWhiteSpace($procPath)) {
            $normalizedProc = [System.IO.Path]::GetFullPath($procPath).ToLowerInvariant()
            if ($normalizedProc -eq $normalizedTarget) {
                throw "Gurotopia (main.exe, PID $($proc.Id)) is already running (for example, started by build.bat). Close that window first, then run run.bat again."
            }
        }
    }
}

function Invoke-GurotopiaMain {
    param([string]$MainExePath)
    Add-MsysRuntimeToPath
    Write-Host "Starting Gurotopia..."
    & $MainExePath
    $code = 0
    if ($null -ne $LASTEXITCODE) { $code = [int]$LASTEXITCODE }
    if ($code -ne 0) {
        $hex = ('0x{0:X8}' -f ([BitConverter]::ToUInt32([BitConverter]::GetBytes($code), 0)))
        if ($hex -eq '0xC0000135') {
            Write-Host "Error: Gurotopia (main.exe) exited with code $code ($hex) because a required DLL was not found (for example libstdc++-6.dll or libssl-3-x64.dll from C:\msys64\ucrt64\bin, or libmariadb.dll). Install MSYS2 UCRT64 or set MSYS2_ROOT." -ForegroundColor Red
        } else {
            Write-Host "Error: Gurotopia (main.exe) exited with code $code ($hex). If another instance is using port 17091 or 443, close it and try again." -ForegroundColor Red
        }
    }
    return $code
}

function Get-LoginUrl {
    param([string]$Path)
    if (-not (Test-Path -LiteralPath $Path)) { return '' }
    $content = [System.IO.File]::ReadAllText($Path)
    $m = [regex]::Match($content, '(?m)^loginurl\|([^\r\n]*)')
    if ($m.Success) { return $m.Groups[1].Value.Trim() }
    return ''
}

function Set-LoginUrl {
    [CmdletBinding(SupportsShouldProcess = $true)]
    param([string]$Path, [string]$Url)
    if (-not $PSCmdlet.ShouldProcess($Path, "Set loginurl to $Url")) { return }
    $newLine = "`n"
    if (-not (Test-Path -LiteralPath $Path)) {
        $content = @(
            'server|127.0.0.1',
            'port|17091',
            'type|1',
            'type2|1',
            '#maint|Server under maintenance. Please try again later.',
            'loginurl|' + $Url,
            'meta|gurotopia',
            'RTENDMARKERBS1001'
        ) -join $newLine
        $content += $newLine
    } else {
        $content = [System.IO.File]::ReadAllText($Path)
        if ($content.Contains("`r`n")) { $newLine = "`r`n" }
        if ([regex]::IsMatch($content, '(?m)^loginurl\|')) {
            $replacement = ('loginurl|' + $Url).Replace('$', '$$')
            $content = [regex]::Replace($content, '(?m)^loginurl\|[^\r\n]*', $replacement)
        } elseif ([regex]::IsMatch($content, '(?m)^RTENDMARKERBS1001')) {
            $line = ('loginurl|' + $Url + $newLine + 'RTENDMARKERBS1001').Replace('$', '$$')
            $content = [regex]::Replace($content, '(?m)^RTENDMARKERBS1001', $line)
        } else {
            if ($content.Length -gt 0 -and -not $content.EndsWith("`n")) { $content += $newLine }
            $content += 'loginurl|' + $Url + $newLine
        }
    }
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    [System.IO.File]::WriteAllText($Path, $content, $utf8NoBom)
}

function Install-GuroLogin {
    $exe = Join-Path $Root 'guro-login.exe'
    if (Test-Path -LiteralPath $exe) {
        Write-Host "Using existing GuroLogin at $exe (delete it to re-download)." -ForegroundColor Green
        return
    }

    try {
        [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12
    } catch {
        Write-Verbose "Could not enable TLS 1.2: $($_.Exception.Message)"
    }

    $apiUrl = "https://api.github.com/repos/$Repo/releases/latest"
    Write-Host "Looking up the latest GuroLogin release..." -ForegroundColor Cyan
    $headers = @{ 'User-Agent' = 'Gurotopia-RunScript'; 'Accept' = 'application/vnd.github+json' }
    $release = Invoke-RestMethod -Uri $apiUrl -Headers $headers
    $tag = [string]$release.tag_name
    if ([string]::IsNullOrWhiteSpace($tag)) {
        throw "Could not determine the latest GuroLogin release tag."
    }

    $asset = $release.assets | Where-Object { $_.name -eq ("guro-login-$tag-windows-amd64.zip") } | Select-Object -First 1
    if ($null -eq $asset) {
        $asset = $release.assets | Where-Object { $_.name -like '*-windows-amd64.zip' } | Select-Object -First 1
    }
    if ($null -eq $asset) {
        throw "No Windows amd64 GuroLogin archive was found in release $tag."
    }

    $assetUrl = [string]$asset.browser_download_url
    $tmpDir = Join-Path ([System.IO.Path]::GetTempPath()) ('guro-login-' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $tmpDir -Force | Out-Null
    try {
        $archive = Join-Path $tmpDir 'guro-login.zip'
        Write-Host "Downloading GuroLogin $tag..." -ForegroundColor Cyan
        Invoke-WebRequest -Uri $assetUrl -OutFile $archive
        Write-Host "Extracting GuroLogin into $Root..."
        Expand-Archive -LiteralPath $archive -DestinationPath $Root -Force
    } finally {
        if (Test-Path -LiteralPath $tmpDir) {
            Remove-Item -LiteralPath $tmpDir -Recurse -Force -ErrorAction SilentlyContinue
        }
    }

    if (-not (Test-Path -LiteralPath $exe)) {
        throw "GuroLogin extraction failed: guro-login.exe was not found."
    }
    Write-Host "Installed GuroLogin $tag." -ForegroundColor Green
}

$mainExe = Join-Path $Root 'main.exe'
$serverData = Join-Path $Root 'server_data.php'

try {
    if (-not (Test-Path -LiteralPath $mainExe)) {
        throw "main.exe was not found in $Root. Build Gurotopia first (run build.bat or make)."
    }
    Assert-NoRunningGurotopia -MainExePath $mainExe

    Write-Host ""
    Write-Host "Select a login URL:" -ForegroundColor Cyan
    Write-Host "  1. LoginGurotopia Dev (recommended for local development)"
    Write-Host "  2. Self-hosted login URL"
    $choice = ''
    while ($true) {
        $choice = [string](Read-Host 'Select option [1]')
        $choice = $choice.Trim()
        if ([string]::IsNullOrWhiteSpace($choice)) { $choice = '1' }
        if ($choice -eq '1' -or $choice -eq '2') { break }
        Write-Host "Please enter 1 or 2." -ForegroundColor Yellow
    }

    if ($choice -eq '1') {
        Install-GuroLogin

        $current = Get-LoginUrl -Path $serverData
        if ($current -ne $DefaultLocalLoginUrl) {
            Set-LoginUrl -Path $serverData -Url $DefaultLocalLoginUrl
            Write-Host "Updated server_data.php loginurl to $DefaultLocalLoginUrl"
        } else {
            Write-Host "server_data.php loginurl is already $DefaultLocalLoginUrl"
        }

        $guroLoginExe = Join-Path $Root 'guro-login.exe'
        Write-Host "Starting GuroLogin (https://$GuroLoginListen)..."
        $guroLogin = Start-Process -FilePath $guroLoginExe -ArgumentList @('--tls', '--listen', $GuroLoginListen) -WorkingDirectory $Root -PassThru -NoNewWindow
        $exitCode = 0
        try {
            Start-Sleep -Milliseconds 1000
            $guroLogin.Refresh()
            if ($guroLogin.HasExited) {
                throw "GuroLogin exited immediately (exit code $($guroLogin.ExitCode))."
            }
            $exitCode = Invoke-GurotopiaMain -MainExePath $mainExe
        } finally {
            if ($null -ne $guroLogin) {
                try { $guroLogin.Refresh() } catch { Write-Verbose "Could not refresh GuroLogin process state: $($_.Exception.Message)" }
                if (-not $guroLogin.HasExited) {
                    Stop-Process -Id $guroLogin.Id -Force -ErrorAction SilentlyContinue
                }
            }
        }
        exit $exitCode
    }

    $current = Get-LoginUrl -Path $serverData
    $loginUrl = ''
    while ($true) {
        if ([string]::IsNullOrWhiteSpace($current)) {
            $loginUrl = [string](Read-Host 'Login URL')
        } else {
            $loginUrl = [string](Read-Host "Login URL [$current]")
        }
        $loginUrl = $loginUrl.Trim()
        if ([string]::IsNullOrWhiteSpace($loginUrl)) { $loginUrl = $current }
        if (-not [string]::IsNullOrWhiteSpace($loginUrl)) { break }
        Write-Host "Login URL cannot be empty." -ForegroundColor Yellow
    }

    $existing = Get-LoginUrl -Path $serverData
    if ($existing -ne $loginUrl) {
        Set-LoginUrl -Path $serverData -Url $loginUrl
        Write-Host "Updated server_data.php loginurl to $loginUrl"
    } else {
        Write-Host "server_data.php loginurl is already $loginUrl"
    }

    $code = Invoke-GurotopiaMain -MainExePath $mainExe
    exit $code
} catch {
    Write-Host ""
    Write-Host "Error: $($_.Exception.Message)" -ForegroundColor Red
    exit 1
}
