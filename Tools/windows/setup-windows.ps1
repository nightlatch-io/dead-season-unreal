<#
Checks, and if you ask sets up, a Windows PC to build Dead Season with Unreal 5.9.

  Check only. Changes nothing and needs no administrator rights:

      powershell -ExecutionPolicy Bypass -File setup-windows.ps1

  Install only what the check found missing (as administrator):

      powershell -ExecutionPolicy Bypass -File setup-windows.ps1 -Install

  Let ONE computer start builds here over SSH (as administrator). It turns on
  Windows' OpenSSH server, allows key sign-in only, and opens port 22 only to
  that computer's Tailscale address. The key can run commands as you.

      powershell -ExecutionPolicy Bypass -File setup-windows.ps1 -RemoteAccess -PublicKey "ssh-ed25519 ..." -AllowFrom 100.x.y.z

  Undo that:

      powershell -ExecutionPolicy Bypass -File setup-windows.ps1 -RemoveRemoteAccess
#>
param(
    [switch]$Install,
    [switch]$RemoteAccess,
    [string]$PublicKey,
    [string]$AllowFrom,
    [switch]$RemoveRemoteAccess
)
$ErrorActionPreference = 'Stop'
$RuleName = 'DeadSeason-SSH-Tailscale'
$Marker = 'dead-season-build'
$SshDir = Join-Path $env:ProgramData 'ssh'
$KeyFile = Join-Path $SshDir 'administrators_authorized_keys'
$Config = Join-Path $SshDir 'sshd_config'

function Test-Admin {
    $me = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
    return $me.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

function Find-Vs([string]$Range, [string]$Toolset) {
    $where = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $where)) { return $null }
    $need = @()
    if ($Toolset) { $need = '-requires', $Toolset, 'Microsoft.VisualStudio.Workload.NativeGame' }
    return & $where -products * -version $Range @need -property installationPath | Select-Object -First 1
}

function Test-WindowsSdk {
    $inc = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\Include'
    return [bool](Get-ChildItem $inc -Directory -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match '^10\.0\.(\d+)\.' -and [int]$Matches[1] -ge 22621 -and (Test-Path (Join-Path $_.FullName 'um\Windows.h')) })
}

# Unreal 5.9 accepts Visual Studio 2022 (17.14+) or 2026, each with its long-term toolset.
function Get-VsWithTools {
    if (-not (Test-WindowsSdk)) { return $null }
    $vs = Find-Vs '[17.14,18.0)' 'Microsoft.VisualStudio.Component.VC.14.44.17.14.x86.x64'
    if (-not $vs) { $vs = Find-Vs '[18.0,19.0)' 'Microsoft.VisualStudio.Component.VC.14.50.18.0.x86.x64' }
    if (-not $vs) {
        # The same compiler can also come in as the "latest" toolset.
        foreach ($p in (Find-Vs '[17.14,18.0)' ''), (Find-Vs '[18.0,19.0)' '')) {
            if (-not $p) { continue }
            $ok = Get-ChildItem (Join-Path "$p" 'VC\Tools\MSVC') -Directory -ErrorAction SilentlyContinue | Where-Object {
                $v = [version]$_.Name
                ($v -ge [version]'14.44.35211' -and $v -lt [version]'14.45') -or ($v -ge [version]'14.50.35723' -and $v -lt [version]'14.51') }
            if ($ok) { return "$p" }
        }
    }
    return $vs
}

function Get-Unreal {
    $dirs = @()
    foreach ($k in 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.9') {
        $r = Get-ItemProperty $k -ErrorAction SilentlyContinue
        if ($r.InstalledDirectory) { $dirs += $r.InstalledDirectory }
    }
    $dirs += Join-Path $env:ProgramFiles 'Epic Games\UE_5.9'
    foreach ($d in $dirs) {
        $f = Join-Path $d 'Engine\Build\Build.version'
        if (Test-Path $f) {
            $v = Get-Content $f -Raw | ConvertFrom-Json
            if ($v.MajorVersion -eq 5 -and $v.MinorVersion -eq 9) { return [pscustomobject]@{ Path = $d; Version = "5.9.$($v.PatchVersion)" } }
        }
    }
}

function Test-Launcher {
    foreach ($k in 'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*', 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*') {
        if (Get-ItemProperty $k -ErrorAction SilentlyContinue | Where-Object { $_.DisplayName -eq 'Epic Games Launcher' }) { return $true }
    }
    return $false
}

function Show-Check {
    $ue = Get-Unreal; $vs = Get-VsWithTools; $launcher = Test-Launcher; $todo = @()
    if ($ue) {
        Write-Host "[ok]      Unreal Engine $($ue.Version) in $($ue.Path)"
        $src = Test-Path (Join-Path $ue.Path 'Engine\Source\Runtime\Engine\Classes\Engine\World.h')
        if ($src) { Write-Host '[ok]      Unreal "Engine Source" files' }
        else {
            Write-Host '[missing] Unreal "Engine Source" files'
            $todo += 'In the Epic Games Launcher: Library > the 3 dots next to Launch on 5.9 > "Manage modules and plugins" > turn on "Engine Source".'
        }
    } else {
        Write-Host '[missing] Unreal Engine 5.9'
        $todo += 'In the Epic Games Launcher: Unreal Engine > Library > + > pick 5.9 > Install. Another version will not do.'
    }
    if ($vs) { Write-Host "[ok]      Visual Studio with the game C++ tools in $vs" } else { Write-Host '[missing] Visual Studio 2022 or 2026 with the C++ tools Unreal 5.9 needs' }
    if ($launcher) { Write-Host '[ok]      Epic Games Launcher' } else { Write-Host '[missing] Epic Games Launcher' }
    if (-not $vs -or -not $launcher) { $todo = @('Run this script again with -Install, in PowerShell opened as administrator.') + $todo }
    foreach ($d in Get-PSDrive -PSProvider FileSystem | Where-Object { $_.Free -gt 0 }) { Write-Host ("Free space on {0}: {1} GB" -f $d.Name, [math]::Round($d.Free / 1GB)) }
    Write-Host ''
    if ($todo) { Write-Host 'To do:'; $todo | ForEach-Object { Write-Host " - $_" } } else { Write-Host 'Everything needed to build is here.' }
}

function Install-Tools {
    if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
        throw 'winget is missing. Install "App Installer" from the Microsoft Store, then run this again.'
    }
    $free = [math]::Round((Get-PSDrive -Name $env:SystemDrive.TrimEnd(':')).Free / 1GB)
    Write-Host "Free space on ${env:SystemDrive} $free GB"
    if ($free -lt 60) { Write-Warning 'That may be too little for Visual Studio. Unreal can go on another drive.' }

    if (Get-VsWithTools) {
        Write-Host 'Visual Studio already has what Unreal needs.'
    } else {
        # These IDs come from Unreal 5.9's Engine\Config\Windows\Windows_SDK.json.
        $ids = 'Microsoft.VisualStudio.Workload.NativeDesktop', 'Microsoft.VisualStudio.Workload.NativeGame',
               'Microsoft.VisualStudio.Component.VC.14.44.17.14.x86.x64', 'Microsoft.VisualStudio.Component.VC.14.44.17.14.ATL',
               'Microsoft.VisualStudio.Component.Windows11SDK.26100', 'Microsoft.Net.Component.4.8.TargetingPack'
        $setup = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\setup.exe'
        $where = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
        $existing = if (Test-Path $where) { & $where -products * -version '[17.0,18.0)' -property installationPath | Select-Object -First 1 }
        $add = ($ids | ForEach-Object { "--add $_" }) -join ' '
        if ($existing) {
            Write-Host "Adding the missing parts to $existing (this can take a while)..."
            $u = Start-Process $setup -ArgumentList "update --installPath `"$existing`" --passive --norestart" -Wait -PassThru
            $p = Start-Process $setup -ArgumentList "modify --installPath `"$existing`" $add --passive --norestart" -Wait -PassThru
            Write-Host "Visual Studio installer finished (update $($u.ExitCode), modify $($p.ExitCode); 3010 means restart Windows)."
        } else {
            Write-Host 'Installing Visual Studio 2022 Community (this can take a while)...'
            winget install --id Microsoft.VisualStudio.2022.Community --exact --source winget --override "--passive --wait --norestart $add"
        }
        if (-not (Get-VsWithTools)) { throw 'Visual Studio does not have everything Unreal needs yet. Restart Windows and run this again.' }
        Write-Host 'Visual Studio 2022 is ready.'
    }

    if (Test-Launcher) { Write-Host 'Epic Games Launcher is already installed.' }
    else {
        winget install --id EpicGames.EpicGamesLauncher --exact --source winget
        if ($LASTEXITCODE -ne 0) { throw 'The Epic Games Launcher did not install.' }
    }
    Write-Host ''
    Show-Check
}

function Enable-RemoteAccess {
    if ($PublicKey -notmatch '^ssh-ed25519 [A-Za-z0-9+/=]+( [\w.@-]+)?$') { throw 'Pass the build key with -PublicKey "ssh-ed25519 ...".' }
    $ip = $null
    if (-not [Net.IPAddress]::TryParse($AllowFrom, [ref]$ip) -or $AllowFrom -notmatch '^100\.(6[4-9]|[7-9]\d|1[01]\d|12[0-7])\.') {
        throw 'Pass the Tailscale address (100.x.y.z) of the one computer to allow with -AllowFrom.'
    }
    if ((Get-Service sshd -ErrorAction SilentlyContinue) -and -not (Get-NetFirewallRule -Name $RuleName -ErrorAction SilentlyContinue)) {
        throw 'This PC already has an SSH server set up. Stopping so its settings are not changed.'
    }
    # The firewall comes first, so the port is never open to other computers.
    if (-not (Get-NetFirewallRule -Name $RuleName -ErrorAction SilentlyContinue)) {
        New-NetFirewallRule -Name $RuleName -DisplayName 'Dead Season builds (SSH from one Tailscale computer)' `
            -Direction Inbound -Protocol TCP -LocalPort 22 -RemoteAddress $AllowFrom -Action Allow | Out-Null
    } else { Set-NetFirewallRule -Name $RuleName -RemoteAddress $AllowFrom }
    Add-WindowsCapability -Online -Name 'OpenSSH.Server~~~~0.0.1.0' | Out-Null
    Get-NetFirewallRule -Name 'OpenSSH-Server-In-TCP' -ErrorAction SilentlyContinue | Disable-NetFirewallRule
    if (-not (Test-Path $Config)) { Start-Service sshd; Stop-Service sshd }   # the first start writes the default settings
    $text = Get-Content $Config -Raw
    if ($text -notmatch $Marker) {
        Copy-Item $Config "$Config.before-dead-season"
        # sshd uses the first value it reads, so these go on top.
        "# $Marker`r`nPasswordAuthentication no`r`nKbdInteractiveAuthentication no`r`nPubkeyAuthentication yes`r`n" + $text | Set-Content $Config -Encoding ascii
    }
    $line = "from=`"$AllowFrom`" $(($PublicKey -split ' ')[0..1] -join ' ') $Marker"
    $keep = if (Test-Path $KeyFile) { @(Get-Content $KeyFile | Where-Object { $_ -and $_ -notmatch "$Marker$" }) } else { @() }
    $keep + $line | Set-Content $KeyFile -Encoding ascii
    icacls $KeyFile /inheritance:r /grant '*S-1-5-32-544:F' /grant '*S-1-5-18:F' | Out-Null
    & "$env:SystemRoot\System32\OpenSSH\sshd.exe" -t
    if ($LASTEXITCODE -ne 0) { throw 'The SSH settings are not valid, so the server was not started.' }
    Set-Service sshd -StartupType Automatic
    Restart-Service sshd
    Write-Host "Ready. Only $AllowFrom can connect, and only with the build key. Windows account: $env:USERNAME"
}

function Disable-RemoteAccess {
    if (-not (Get-NetFirewallRule -Name $RuleName -ErrorAction SilentlyContinue)) { Write-Host 'Remote access was not set up by this script.'; return }
    Stop-Service sshd -ErrorAction SilentlyContinue
    Set-Service sshd -StartupType Disabled -ErrorAction SilentlyContinue
    Remove-NetFirewallRule -Name $RuleName
    if (Test-Path $KeyFile) {
        $keep = @(Get-Content $KeyFile | Where-Object { $_ -and $_ -notmatch "$Marker$" })
        Set-Content $KeyFile -Value $keep -Encoding ascii
    }
    Write-Host 'Remote access is off and the build key is removed.'
}

if (-not ($Install -or $RemoteAccess -or $RemoveRemoteAccess)) { Show-Check; return }
if (-not (Test-Admin)) { throw 'Open PowerShell with "Run as administrator" and run this again.' }
if ($RemoveRemoteAccess) { Disable-RemoteAccess }
elseif ($RemoteAccess) { Enable-RemoteAccess }
else { Install-Tools }
