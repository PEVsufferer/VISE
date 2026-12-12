@echo off
setlocal EnableExtensions DisableDelayedExpansion
title VISE - VI Script Extender 1-Click Installer
set "VISE_SCRIPT_PATH=%~f0"
set "VISE_BUNDLE_DIR=%~dp0"
set "VISE_ARG1=%~1"
set "VISE_ARG2=%~2"
set "VISE_ARG3=%~3"
set "VISE_NONINTERACTIVE=0"
if /I "%~1"=="/install" set "VISE_NONINTERACTIVE=1"
if /I "%~1"=="--install" set "VISE_NONINTERACTIVE=1"
if /I "%~1"=="-install" set "VISE_NONINTERACTIVE=1"
if /I "%~1"=="/uninstall" set "VISE_NONINTERACTIVE=1"
if /I "%~1"=="--uninstall" set "VISE_NONINTERACTIVE=1"
if /I "%~1"=="-uninstall" set "VISE_NONINTERACTIVE=1"
if /I "%~1"=="/help" set "VISE_NONINTERACTIVE=1"
if /I "%~1"=="--help" set "VISE_NONINTERACTIVE=1"
if /I "%~1"=="-h" set "VISE_NONINTERACTIVE=1"
if "%~1"=="/?" set "VISE_NONINTERACTIVE=1"
set "PS_EXE=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"
if not exist "%PS_EXE%" set "PS_EXE=powershell.exe"
rem Clear PSModulePath so Windows PowerShell 5.1 never loads incompatible PowerShell 7 modules when launched from pwsh.
set "PSModulePath="
"%PS_EXE%" -NoProfile -ExecutionPolicy Bypass -Command "$ErrorActionPreference='Stop'; $p=$env:VISE_SCRIPT_PATH; $src=[System.IO.File]::ReadAllText($p); $m='#__VISE_'+'PS_START__'; $i=$src.IndexOf($m); if($i -lt 0){throw 'Installer payload marker not found.'}; $code=$src.Substring($i+$m.Length); & ([scriptblock]::Create($code))"
set "VISE_EXIT=%ERRORLEVEL%"
if not "%VISE_EXIT%"=="0" (
    if "%VISE_NONINTERACTIVE%"=="0" (
        echo.
        echo [ERROR] VISE Installer exited with code %VISE_EXIT%.
        pause
    )
)
exit /b %VISE_EXIT%
#__VISE_PS_START__

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# ---------------------------------------------------------------------------
# Constants & Configuration
# ---------------------------------------------------------------------------
$FLUXER_URL    = 'https://fluxer.gg/qVj9nZUv'
$NATIVE_DB_URL = 'https://letilav0.github.io/VISE/'

$RUNNER_PATTERNS = @(
    'larp*.exe',
    'scarlett*.exe',
    'thanos*.exe',
    'kittygasm*.exe',
    'dilih*.exe',
    'jaxe*.exe',
    'vodka*.exe',
    'gimzzy*.exe',
    'minixs*.exe',
    'darner*.exe',
    'victory*.exe',
    'oceandrive*.exe',
    'vesper.exe',
    'revictory.exe',
    'foxhound.exe',
    'ditto.exe',
    'xmem.exe',
    'xmem-win.exe',
    'vice.exe'
)
$RUNNER_PROCS = @($RUNNER_PATTERNS | ForEach-Object { [System.IO.Path]::GetFileNameWithoutExtension($_) })
$TRAINER_PLUGIN = 'plugins/vise-menu.asi'

$MANIFEST_NAME = '.vise-install-manifest.json'
$CLI_MANIFEST_NAME = '.vise-manage-manifest.json'
$UTF8_NO_BOM   = [System.Text.UTF8Encoding]::new($false)

# User config files inside plugins/ that must NEVER be overwritten on upgrade or removed on uninstall.
$PRESERVED_PLUGIN_FILES = @(
    'plugins/vise-menu-settings.json',
    'plugins/vise-mnk.ini'
)

$DEFAULT_VISE_INI = @(
    '[vise]'
    'tick_hz = 60'
    'log_level = info'
    'enable_luau_watch = true'
    'enable_overlay = true'
    ''
    '[luau]'
    'max_scripts = 32'
) -join "`n"
$DEFAULT_VISE_INI += "`n"

$DEFAULT_MODS_README = "Drop loose override files into subfolders matching RAGE mounts:`r`n" +
    "  mods/common/data/handling.meta  ->  common:/data/handling.meta`r`n" +
    "  mods/platform/data/...          ->  platform:/data/...`r`n" +
    "  mods/g/common.rpf               ->  g:/common.rpf`r`n`r`n" +
    "For single-file streaming overrides and brand-new add-on assets (zero .rpf copying), drop files into mods/stream/ (see mods/stream/README.txt).`r`n"

$DEFAULT_STREAM_README = "VISE Layer 2 Streaming Overrides & Add-Ons (mods/stream/)`r`n" +
    "=========================================================`r`n" +
    "Drop individual RAGE9 streaming files (.zft, .zdr, .ztd, .zcd, .zdd, .zbn, .zmap, .ztyp, .zmt, etc.) directly into this folder (or any subfolder) to override stock streaming assets or register brand-new add-on assets without copying .rpf archives.`r`n`r`n" +
    "Examples:`r`n" +
    "  mods/stream/adder.zdr              -> overrides existing streaming drawable`r`n" +
    "  mods/stream/my_pack/custom.ztd     -> registers brand-new add-on texture dictionary`r`n`r`n" +
    "Notes:`r`n" +
    "- Subfolders are scanned recursively.`r`n" +
    "- README.txt, .txt, .md, and .ini files are ignored.`r`n" +
    "- Symlinks, '..' traversal, and paths longer than 250 bytes are rejected.`r`n"

# Resolve bundle directory from %~dp0 so CWD never matters.
$BundleDir = [System.IO.Path]::GetFullPath($env:VISE_BUNDLE_DIR).TrimEnd('\')
if ($BundleDir -match '^[A-Za-z]:$') {
    $BundleDir += '\'
}
$BundleFolderName = Split-Path -Leaf $BundleDir

# ---------------------------------------------------------------------------
# Console & UI Helpers
# ---------------------------------------------------------------------------
function Test-IsInteractiveConsole {
    try {
        return (-not [Console]::IsInputRedirected) -and (-not [Console]::IsOutputRedirected)
    } catch {
        return $false
    }
}

function Clear-ScreenSafe {
    if (Test-IsInteractiveConsole) {
        try { Clear-Host } catch {}
    }
}

function Read-PromptLine {
    param([string]$PromptText)
    Write-Host -NoNewline $PromptText -ForegroundColor White
    try {
        $line = [Console]::ReadLine()
        return $line
    } catch {
        return $null
    }
}

function Wait-ForEnter {
    param([string]$Message = 'Press Enter to return to the menu...')
    Write-Host ''
    $null = Read-PromptLine "  $Message"
}

function Show-Banner {
    Clear-ScreenSafe
    try { $Host.UI.RawUI.WindowTitle = 'VISE - VI Script Extender 1-Click Installer' } catch {}
    Write-Host ''
    Write-Host '  ======================================================================' -ForegroundColor Cyan
    Write-Host '   __      __  _____   _____   ______' -ForegroundColor Cyan
    Write-Host '   \ \    / / |_   _| / ____| |  ____|' -ForegroundColor Cyan
    Write-Host '    \ \  / /    | |  | (___   | |__' -ForegroundColor Cyan
    Write-Host '     \ \/ /     | |   \___ \  |  __|' -ForegroundColor Cyan
    Write-Host '      \  /     _| |_  ____) | | |____' -ForegroundColor Cyan
    Write-Host '       \/     |_____||_____/  |______|' -ForegroundColor Cyan
    Write-Host ''
    Write-Host '         VISE - VI Script Extender 1-Click Installer' -ForegroundColor White
    Write-Host '  ======================================================================' -ForegroundColor Cyan
    Write-Host "  Bundle : $BundleDir" -ForegroundColor DarkGray
    Write-Host '  Fluxer : https://fluxer.gg/qVj9nZUv   |   Docs: letilav0.github.io/VISE' -ForegroundColor DarkGray
    Write-Host ''
}

function Write-Info {
    param([string]$Text)
    Write-Host "  [*] $Text" -ForegroundColor Cyan
}

function Write-Ok {
    param([string]$Text)
    Write-Host "  [OK] $Text" -ForegroundColor Green
}

function Write-Warn {
    param([string]$Text)
    Write-Host "  [!] $Text" -ForegroundColor Yellow
}

function Write-Err {
    param([string]$Text)
    Write-Host "  [ERROR] $Text" -ForegroundColor Red
}

function Open-UrlSafe {
    param(
        [Parameter(Mandatory = $true)][string]$Url,
        [Parameter(Mandatory = $true)][string]$Label
    )
    Write-Info "Opening $Label ($Url)..."
    try {
        Start-Process $Url | Out-Null
        Write-Ok 'Opened in your default browser.'
    } catch {
        Write-Warn 'Could not launch browser automatically. Open this link manually:'
        Write-Host "      $Url" -ForegroundColor White
    }
}

# ---------------------------------------------------------------------------
# Path & File Helpers (wildcard-safe for spaces, parens, brackets, &, !)
# ---------------------------------------------------------------------------
function Normalize-DirPath {
    param([string]$Path)
    if ([string]::IsNullOrWhiteSpace($Path)) { return '' }
    try {
        $full = [System.IO.Path]::GetFullPath($Path)
        $trimmed = $full.TrimEnd('\')
        if ($trimmed -match '^[A-Za-z]:$') {
            return ($trimmed + '\')
        }
        return $trimmed
    } catch {
        return ''
    }
}

function Ensure-Directory {
    param([Parameter(Mandatory = $true)][string]$DirPath)
    if (-not [System.IO.Directory]::Exists($DirPath)) {
        [void][System.IO.Directory]::CreateDirectory($DirPath)
    }
}

# Stage each file beside its destination. Replace keeps the original in
# the same directory until the install manifest has committed.
function Write-InstallFile {
    param(
        [Parameter(Mandatory = $true)][string]$Destination,
        [Parameter(Mandatory = $true, ParameterSetName = 'File')][string]$Source,
        [Parameter(Mandatory = $true, ParameterSetName = 'Text')][AllowEmptyString()][string]$Text,
        [Parameter(Mandatory = $true)][AllowEmptyCollection()][System.Collections.Stack]$Journal
    )
    $parent = [System.IO.Path]::GetDirectoryName($Destination)
    Ensure-Directory -DirPath $parent
    if ([System.IO.Directory]::Exists($Destination)) {
        throw [System.UnauthorizedAccessException]::new("Destination is a directory: $Destination")
    }
    $temp = Join-Path $parent ('.vise-new-' + [System.IO.Path]::GetRandomFileName())
    $backup = $null
    try {
        if ($PSCmdlet.ParameterSetName -eq 'File') {
            [System.IO.File]::Copy($Source, $temp, $false)
        } else {
            [System.IO.File]::WriteAllText($temp, $Text, $UTF8_NO_BOM)
        }
        if ([System.IO.File]::Exists($Destination)) {
            $backup = Join-Path $parent ('.vise-old-' + [System.IO.Path]::GetRandomFileName())
            [System.IO.File]::Replace($temp, $Destination, $backup)
        } else {
            [System.IO.File]::Move($temp, $Destination)
        }
        $Journal.Push(@{ Path = $Destination; Backup = $backup })
    } finally {
        if ([System.IO.File]::Exists($temp)) { [System.IO.File]::Delete($temp) }
    }
}

function Complete-InstallJournal {
    param(
        [Parameter(Mandatory = $true)][AllowEmptyCollection()][System.Collections.Stack]$Journal,
        [Parameter(Mandatory = $true)][bool]$Committed
    )
    if (-not $Committed -and $Journal.Count) { Write-Warn 'Rolling back installer changes.' }
    while ($Journal.Count) {
        $entry = $Journal.Pop()
        try {
            if ($Committed) {
                if ($entry.Backup) { [System.IO.File]::Delete($entry.Backup) }
            } elseif ($entry.ContainsKey('MovedTo')) {
                [System.IO.File]::Move($entry.MovedTo, $entry.Path)
            } elseif (-not $entry.Backup) {
                [System.IO.File]::Delete($entry.Path)
            } elseif ([System.IO.File]::Exists($entry.Path)) {
                [System.IO.File]::Replace($entry.Backup, $entry.Path, [NullString]::Value)
            } else {
                [System.IO.File]::Move($entry.Backup, $entry.Path)
            }
        } catch {
            Write-Warn "Could not finish recovery for $($entry.Path): $($_.Exception.Message)"
            if ($entry.Backup -and [System.IO.File]::Exists($entry.Backup)) {
                Write-Warn "Original retained at $($entry.Backup)"
            }
        }
    }
}

function Sanitize-UserPath {
    param([string]$Raw)
    if ([string]::IsNullOrWhiteSpace($Raw)) { return '' }
    $p = $Raw.Trim()
    # Handle terminals that paste "& 'C:\path'" on drag-and-drop.
    if ($p.StartsWith('& ')) {
        $p = $p.Substring(2).Trim()
    }
    while ($p.Length -ge 2 -and (
        ($p.StartsWith('"') -and $p.EndsWith('"')) -or
        ($p.StartsWith("'") -and $p.EndsWith("'"))
    )) {
        $p = $p.Substring(1, $p.Length - 2).Trim()
    }
    $p = $p.Trim('"', "'").Trim()
    return $p
}

function Test-BundleReady {
    $xinputPath = Join-Path $BundleDir 'xinput1_4.dll'
    $corePath   = Join-Path $BundleDir 'vise_core.dll'
    return ([System.IO.File]::Exists($xinputPath)) -and ([System.IO.File]::Exists($corePath))
}

function Test-LooksLikeTempZip {
    return ($BundleDir -match '\\Temp[0-9A-Za-z_]*_.*\.zip(\\|$)')
}

function Show-MissingPayloadMessage {
    Write-Err 'Required VISE files (xinput1_4.dll / vise_core.dll) were not found next to Install-VISE.cmd!'
    Write-Host ''
    if (Test-LooksLikeTempZip) {
        Write-Host '  It looks like you double-clicked Install-VISE.cmd directly inside the ZIP archive.' -ForegroundColor Yellow
    } else {
        Write-Host '  Did you double-click Install-VISE.cmd directly inside the ZIP archive,' -ForegroundColor Yellow
        Write-Host '  or move Install-VISE.cmd away from the rest of the extracted files?' -ForegroundColor Yellow
    }
    Write-Host '  Please right-click the ZIP file -> "Extract All...", open the extracted' -ForegroundColor Yellow
    Write-Host '  folder, and run Install-VISE.cmd from there.' -ForegroundColor Yellow
}

function Get-RunnerExesInDir {
    param([Parameter(Mandatory = $true)][string]$Dir)
    if (-not [System.IO.Directory]::Exists($Dir)) { return }
    foreach ($exe in Get-ChildItem -LiteralPath $Dir -Filter '*.exe' -File -ErrorAction SilentlyContinue) {
        foreach ($pattern in $RUNNER_PATTERNS) {
            if ($exe.Name -like $pattern) {
                $exe.Name
                break
            }
        }
    }
}

function Test-IsPureGameDataFolder {
    param([Parameter(Mandatory = $true)][string]$Dir)
    return ([System.IO.Directory]::Exists((Join-Path $Dir 'bin')) -or
        [System.IO.File]::Exists((Join-Path $Dir 'game_scarlett_master.exe')) -or
        @(Get-ChildItem -LiteralPath $Dir -Filter '*.rpf' -File -ErrorAction SilentlyContinue |
            Select-Object -First 1).Count -gt 0)
}

function Write-GameDataTargetError {
    param([string]$Dir)
    Write-Err "Raw GTA VI game data folder selected: $Dir"
    Write-Host '      Select the runner folder containing vodka.exe, larp*.exe, dilih.exe,' -ForegroundColor Yellow
    Write-Host '      jaxe.exe, or kittygasm.exe.' -ForegroundColor Yellow
}

function Set-BundleIniDefaults {
    param([string]$Text)
    $defaults = @{ '[vise]' = 'enable_overlay = true'; '[luau]' = 'max_scripts = 32' }
    $lines = @(foreach ($line in ($Text.TrimEnd([char[]]"`r`n") -split '\r?\n')) {
        if ($line -match '^\s*(enable_overlay|max_scripts)\s*=') { continue }
        $line
        if ($line -match '^\s*(\[(?:vise|luau)\])\s*(?:[#;].*)?$') {
            $section = $Matches[1]
            if ($defaults.ContainsKey($section)) {
                $defaults[$section]
                $defaults.Remove($section)
            }
        }
    })
    foreach ($section in @('[vise]', '[luau]')) {
        if ($defaults.ContainsKey($section)) { $lines += @('', $section, $defaults[$section]) }
    }
    return ($lines -join "`n") + "`n"
}

function Test-HasViseInstalled {
    param([Parameter(Mandatory = $true)][string]$Dir)
    if (-not [System.IO.Directory]::Exists($Dir)) {
        return $false
    }
    return (
        [System.IO.File]::Exists((Join-Path $Dir 'vise_core.dll')) -or
        [System.IO.File]::Exists((Join-Path $Dir $MANIFEST_NAME))
    )
}

function Get-FileSha256Lower {
    param([Parameter(Mandatory = $true)][string]$LiteralPath)
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        $fs = [System.IO.File]::OpenRead($LiteralPath)
        try {
            $hashBytes = $sha.ComputeHash($fs)
            return ([System.BitConverter]::ToString($hashBytes)).Replace('-', '').ToLowerInvariant()
        } finally {
            $fs.Dispose()
        }
    } finally {
        $sha.Dispose()
    }
}

# What the last install wrote: its file list and the SHA-256 of each file (absent in older manifests).
function Read-InstallRecord {
    param([Parameter(Mandatory = $true)][string]$Dir)
    $record = @{ Found = $false; Files = @(); Hashes = @{}; HasCli = $false }
    $path = Join-Path $Dir $MANIFEST_NAME
    if ([System.IO.File]::Exists($path)) {
        try {
            $data = [System.IO.File]::ReadAllText($path) | ConvertFrom-Json
            if ($data.PSObject.Properties['installed_files']) {
                $record.Files = @($data.installed_files | Where-Object { -not [string]::IsNullOrWhiteSpace($_) } | ForEach-Object { $_ -replace '\\', '/' })
            }
            if ($data.PSObject.Properties['file_hashes']) {
                foreach ($prop in $data.file_hashes.PSObject.Properties) { $record.Hashes[$prop.Name] = [string]$prop.Value }
            }
            $record.Found = $true
        } catch {
            Write-Warn "Could not parse $MANIFEST_NAME; falling back to standard VISE file list."
        }
    }

    # The latest installer owns overlapping paths. Keep older hashes for files
    # the CLI does not ship, including the bundled tools and README files.
    $cliPath = Join-Path $Dir $CLI_MANIFEST_NAME
    if ([System.IO.File]::Exists($cliPath)) {
        try {
            $cli = [System.IO.File]::ReadAllText($cliPath) | ConvertFrom-Json
            if ($cli.schema -cne 'vise.manage-manifest.v1' -or $cli.platform -cne 'windows') {
                return $record
            }
            $hashes = @{}
            foreach ($entry in $cli.files) {
                $rel = [string]$entry.path
                if (-not (Test-ManagedPayload -Rel $rel) -or $hashes.ContainsKey($rel) -or
                    $entry.sha256 -notmatch '^[0-9a-f]{64}$') { throw 'Invalid CLI file entry' }
                $hashes[$rel] = $entry.sha256.ToLowerInvariant()
            }
            if (-not $hashes['vise_core.dll']) { throw 'Missing CLI core hash' }
            $latest = -not $record.Found -or
                [System.IO.File]::GetLastWriteTimeUtc($cliPath) -ge [System.IO.File]::GetLastWriteTimeUtc($path)
            foreach ($rel in $hashes.Keys) {
                if ($latest -or -not $record.Hashes[$rel]) { $record.Hashes[$rel] = $hashes[$rel] }
            }
            $record.Files = @($record.Files) + @($hashes.Keys)
            $record.HasCli = $true
            $record.Found = $true
        } catch {
            Write-Warn "Could not parse $CLI_MANIFEST_NAME; ignoring the CLI record."
        }
    }
    return $record
}

# Treat checksum names as lookup keys only, never as paths to open.
function Read-BundleChecksums {
    $list = Join-Path $BundleDir 'SHA256SUMS.txt'
    $expected = @{}
    if (-not [System.IO.File]::Exists($list)) { return $expected }
    foreach ($line in [System.IO.File]::ReadLines($list)) {
        if ([string]::IsNullOrWhiteSpace($line)) { continue }
        if ($line -notmatch '^([0-9a-fA-F]{64}) [ *](.+)$') {
            throw 'Invalid entry in SHA256SUMS.txt'
        }
        $rel = $Matches[2] -replace '\\', '/'
        if ($expected.ContainsKey($rel)) { throw "Duplicate SHA256SUMS.txt entry for $rel" }
        $expected[$rel] = $Matches[1].ToLowerInvariant()
    }
    return $expected
}

function Assert-BundleChecksums {
    if (-not [System.IO.File]::Exists((Join-Path $BundleDir 'SHA256SUMS.txt'))) { return }
    $expected = Read-BundleChecksums
    foreach ($file in Get-ChildItem -LiteralPath $BundleDir -File -Recurse -Force -ErrorAction Stop) {
        $rel = $file.FullName.Substring($BundleDir.Length).TrimStart('\', '/') -replace '\\', '/'
        if ($rel -ieq 'SHA256SUMS.txt') { continue }
        if ($expected.ContainsKey($rel)) {
            if ((Get-FileSha256Lower -LiteralPath $file.FullName) -ine $expected[$rel]) {
                throw "SHA256SUMS.txt mismatch for $rel"
            }
            $expected.Remove($rel)
        } elseif ($rel -match '^(xinput1_4\.dll$|vise_core\.dll$|vise\.ini$|vise-bundle\.json$|(profiles|plugins|scripts|mods|tools)/)') {
            throw "SHA256SUMS.txt has no checksum for $rel"
        }
    }
    if ($expected.Count) { throw "Missing files from SHA256SUMS.txt: $($expected.Keys -join ', ')" }
    Write-Ok 'Verified bundle SHA-256 checksums'
}

# Where a file lives now: a plugin or script the user moved into .disabled/ stays there.
function Resolve-DisabledRel {
    param(
        [Parameter(Mandatory = $true)][string]$Dir,
        [Parameter(Mandatory = $true)][string]$Rel
    )
    if ($Rel -ieq 'xinput1_4.dll' -and [System.IO.File]::Exists((Join-Path $Dir 'xinput1_4.dll.off')) -and
        -not [System.IO.File]::Exists((Join-Path $Dir $Rel))) {
        return 'xinput1_4.dll.off'
    }
    if ($Rel -match '^(plugins|scripts)/([^/]+)$') {
        $disabled = "$($Matches[1])/.disabled/$($Matches[2])"
        if ([System.IO.File]::Exists((Join-Path $Dir $disabled)) -and -not [System.IO.File]::Exists((Join-Path $Dir $Rel))) {
            return $disabled
        }
    }
    return $Rel
}

# Copies a file to <name>.pre-vise.bak[-N], never replacing a different earlier backup. Returns the backup name.
function Backup-PreVise {
    param([Parameter(Mandatory = $true)][string]$LiteralPath)
    $base = "$LiteralPath.pre-vise.bak"
    $hash = Get-FileSha256Lower -LiteralPath $LiteralPath
    $candidate = $base
    $n = 2
    while ([System.IO.File]::Exists($candidate)) {
        if ((Get-FileSha256Lower -LiteralPath $candidate) -ceq $hash) { return (Split-Path -Leaf $candidate) }
        $candidate = "$base-$n"
        $n++
    }
    [System.IO.File]::Copy($LiteralPath, $candidate, $false)
    if ((Get-FileSha256Lower -LiteralPath $candidate) -cne $hash -or
        (Get-FileSha256Lower -LiteralPath $LiteralPath) -cne $hash) {
        throw "File changed while backing up $LiteralPath"
    }
    return (Split-Path -Leaf $candidate)
}

function Get-RunningRunners {
    param([switch]$IncludeGame)
    $processNames = if ($IncludeGame) { $RUNNER_PROCS + 'game_scarlett_master' } else { $RUNNER_PROCS }
    $results = [System.Collections.Generic.List[object]]::new()
    $procs = @(Get-Process -Name $processNames -ErrorAction SilentlyContinue | Sort-Object Id -Unique)
    foreach ($proc in $procs) {
        $exePath = $null
        try { $exePath = $proc.Path } catch {}
        if ([string]::IsNullOrWhiteSpace($exePath)) {
            try {
                $cim = Get-CimInstance -ClassName Win32_Process -Filter "ProcessId=$($proc.Id)" -ErrorAction SilentlyContinue
                if ($null -ne $cim -and -not [string]::IsNullOrWhiteSpace($cim.ExecutablePath)) {
                    $exePath = $cim.ExecutablePath
                }
            } catch {}
        }
        $dirPath = if (-not [string]::IsNullOrWhiteSpace($exePath)) {
            Normalize-DirPath (Split-Path -Parent $exePath)
        } else {
            ''
        }
        $results.Add([PSCustomObject]@{
            Name    = $proc.ProcessName + '.exe'
            Pid     = $proc.Id
            ExePath = $exePath
            DirPath = $dirPath
        })
    }
    return @($results)
}

function Resolve-SubfolderRedirect {
    param(
        [Parameter(Mandatory = $true)][string]$Dir,
        [Parameter(Mandatory = $true)][string]$Mode # 'install' or 'uninstall'
    )

    $primaryHere = @(Get-RunnerExesInDir -Dir $Dir)
    if ($primaryHere.Count -gt 0) {
        return [PSCustomObject]@{
            DirPath    = $Dir
            RunnerExes = $primaryHere
            Redirected = $false
        }
    }

    # CRITICAL CNF-Larp / GIMZZY / Ignition rule: auto-redirect <root> -> <root>\bin\ when bin\ has a runner exe.
    $binDir = Join-Path $Dir 'bin'
    if ([System.IO.Directory]::Exists($binDir)) {
        $binExes = @(Get-RunnerExesInDir -Dir $binDir)
        if ($binExes.Count -gt 0) {
            $normBin = Normalize-DirPath $binDir
            $verb = if ($Mode -eq 'uninstall') { 'uninstalling from' } else { 'installing into' }
            Write-Info "Detected CNF-Larp/GIMZZY bin\ folder -> $verb $normBin"
            return [PSCustomObject]@{
                DirPath    = $normBin
                RunnerExes = $binExes
                Redirected = $true
            }
        }
    }

    # Ignition / fork root folders: auto-redirect <root> -> <root>\<fork>\bin\ when present.
    foreach ($sub in @('larp\bin', 'vodka\bin', 'minixs\bin', 'jaxe\bin', 'dilih\bin')) {
        $forkBinDir = Join-Path $Dir $sub
        if ([System.IO.Directory]::Exists($forkBinDir)) {
            $forkBinExes = @(Get-RunnerExesInDir -Dir $forkBinDir)
            if ($forkBinExes.Count -gt 0) {
                $normForkBin = Normalize-DirPath $forkBinDir
                $verb = if ($Mode -eq 'uninstall') { 'uninstalling from' } else { 'installing into' }
                Write-Info "Detected runner $sub\ folder -> $verb $normForkBin"
                return [PSCustomObject]@{
                    DirPath    = $normForkBin
                    RunnerExes = $forkBinExes
                    Redirected = $true
                }
            }
        }
    }

    # Rust runner repo roots (e.g. VIctory / ReVIctory): auto-redirect to target\release or target\diag.
    foreach ($sub in @('target\release', 'target\diag')) {
        $subDir = Join-Path $Dir $sub
        if ([System.IO.Directory]::Exists($subDir)) {
            $subExes = @(Get-RunnerExesInDir -Dir $subDir)
            if ($subExes.Count -gt 0) {
                $normSub = Normalize-DirPath $subDir
                $verb = if ($Mode -eq 'uninstall') { 'uninstalling from' } else { 'installing into' }
                Write-Info "Detected runner in $sub\ -> $verb $normSub"
                return [PSCustomObject]@{
                    DirPath    = $normSub
                    RunnerExes = $subExes
                    Redirected = $true
                }
            }
        }
    }

    return [PSCustomObject]@{
        DirPath    = $Dir
        RunnerExes = @()
        Redirected = $false
    }
}

function Find-CandidateRunnerFolders {
    $seen = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    $candidates = [System.Collections.Generic.List[object]]::new()
    $sw = [System.Diagnostics.Stopwatch]::StartNew()

    $addCandidate = {
        param([string]$Dir, [string]$ExeName, [bool]$IsRunning, [string]$Source)
        $norm = Normalize-DirPath $Dir
        if ([string]::IsNullOrWhiteSpace($norm)) { return }
        if (-not [System.IO.Directory]::Exists($norm)) { return }
        if ($seen.Add($norm)) {
            $candidates.Add([PSCustomObject]@{
                DirPath       = $norm
                ExeName       = $ExeName
                IsRunning     = $IsRunning
                ViseInstalled = (Test-HasViseInstalled -Dir $norm)
                Source        = $Source
            })
        }
    }

    $inspectDir = {
        param([string]$Dir, [string]$Source)
        if ([string]::IsNullOrWhiteSpace($Dir)) { return }
        if (-not [System.IO.Directory]::Exists($Dir)) { return }
        $exes = @(Get-RunnerExesInDir -Dir $Dir)
        if ($exes.Count -gt 0) {
            & $addCandidate $Dir $exes[0] $false $Source
        }
        # Check CNF-Larp/GIMZZY/fork bin\, Ignition <fork>\bin\, and Rust target\ folders.
        foreach ($sub in @('bin', 'larp\bin', 'vodka\bin', 'minixs\bin', 'jaxe\bin', 'dilih\bin', 'target\release', 'target\diag')) {
            $subDir = Join-Path $Dir $sub
            if ([System.IO.Directory]::Exists($subDir)) {
                $subExes = @(Get-RunnerExesInDir -Dir $subDir)
                if ($subExes.Count -gt 0) {
                    & $addCandidate $subDir $subExes[0] $false $Source
                }
            }
        }
    }

    # 1. Running runner processes first (highest priority).
    foreach ($rr in @(Get-RunningRunners)) {
        if (-not [string]::IsNullOrWhiteSpace($rr.DirPath)) {
            & $addCandidate $rr.DirPath $rr.Name $true 'running process'
        }
    }

    # 2. Known default runner/launcher locations (%LOCALAPPDATA%\cnf-larp, Ignition, etc.).
    $localApp = $env:LOCALAPPDATA
    if (-not [string]::IsNullOrWhiteSpace($localApp)) {
        foreach ($knownRel in @('cnf-larp', 'cnf-larp\bin', 'vodka', 'vodka\bin', 'minixs', 'minixs\bin', 'jaxe', 'jaxe\bin', 'Ignition', 'Ignition\larp', 'Ignition\larp\bin', 'Ignition\vodka', 'Ignition\vodka\bin', 'Ignition\minixs', 'Ignition\minixs\bin', 'Ignition\jaxe', 'Ignition\jaxe\bin')) {
            & $inspectDir (Join-Path $localApp $knownRel) 'LocalAppData'
        }
        $sources = Join-Path $localApp 'AmericasLauncher\sources'
        foreach ($source in Get-ChildItem -LiteralPath $sources -Directory -ErrorAction SilentlyContinue) {
            & $inspectDir (Join-Path $source.FullName 'target\release') 'AmericasLauncher'
        }
        $ignRoot = Join-Path $localApp 'Ignition'
        if ([System.IO.Directory]::Exists($ignRoot)) {
            try {
                foreach ($ignSub in @(Get-ChildItem -LiteralPath $ignRoot -Directory -ErrorAction SilentlyContinue | Select-Object -First 25)) {
                    & $inspectDir $ignSub.FullName 'Ignition'
                }
            } catch {}
        }
    }
    $roamingApp = $env:APPDATA
    if (-not [string]::IsNullOrWhiteSpace($roamingApp)) {
        & $inspectDir (Join-Path $roamingApp 'Ignition') 'AppData'
    }

    # 3. Bundle directory, its parent, and sibling directories.
    & $inspectDir $BundleDir 'bundle folder'
    $bundleParent = Split-Path -Parent $BundleDir
    if (-not [string]::IsNullOrWhiteSpace($bundleParent) -and [System.IO.Directory]::Exists($bundleParent)) {
        & $inspectDir $bundleParent 'parent folder'
        try {
            $siblings = @(Get-ChildItem -LiteralPath $bundleParent -Directory -ErrorAction SilentlyContinue | Select-Object -First 40)
            foreach ($sib in $siblings) {
                if ($sw.ElapsedMilliseconds -gt 1800) { break }
                & $inspectDir $sib.FullName 'nearby folder'
            }
        } catch {}
    }

    # 4. Common user folders (Desktop, Downloads, Documents).
    $userRoots = @(
        [Environment]::GetFolderPath('Desktop'),
        (Join-Path $env:USERPROFILE 'Downloads'),
        [Environment]::GetFolderPath('MyDocuments')
    )
    foreach ($root in $userRoots) {
        if ($sw.ElapsedMilliseconds -gt 1800) { break }
        if ([string]::IsNullOrWhiteSpace($root) -or -not [System.IO.Directory]::Exists($root)) { continue }
        & $inspectDir $root 'user folder'
        try {
            $subDirs = @(Get-ChildItem -LiteralPath $root -Directory -ErrorAction SilentlyContinue | Select-Object -First 60)
            foreach ($sd in $subDirs) {
                if ($sw.ElapsedMilliseconds -gt 1800) { break }
                & $inspectDir $sd.FullName 'user folder'
            }
        } catch {}
    }

    # 5. Fixed drives: targeted scan of common runner / Games folders.
    $namePatterns = @(
        '*larp*', '*cnf*', '*gimzzy*', '*ignition*', '*vodka*', '*minixs*', '*jaxe*', '*dilih*', '*ditto*',
        '*vesper*', '*victory*', '*thanos*', '*kittygasm*', '*scarlett*', '*foxhound*', '*darner*', '*oceandrive*', '*xmem*',
        '*runner*', '*gta*', '*vise*'
    )
    try {
        $drives = @([System.IO.DriveInfo]::GetDrives() | Where-Object { $_.DriveType -eq [System.IO.DriveType]::Fixed -and $_.IsReady })
        foreach ($drv in $drives) {
            if ($sw.ElapsedMilliseconds -gt 2000) { break }
            $driveRoot = $drv.RootDirectory.FullName
            $topDirs = @()
            try {
                $topDirs = @(Get-ChildItem -LiteralPath $driveRoot -Directory -ErrorAction SilentlyContinue)
            } catch {}
            foreach ($td in $topDirs) {
                if ($sw.ElapsedMilliseconds -gt 2000) { break }
                $matchTop = $false
                foreach ($pat in $namePatterns) {
                    if ($td.Name -like $pat) { $matchTop = $true; break }
                }
                if ($matchTop) {
                    & $inspectDir $td.FullName 'drive scan'
                    try {
                        $nested = @(Get-ChildItem -LiteralPath $td.FullName -Directory -ErrorAction SilentlyContinue | Select-Object -First 25)
                        foreach ($nd in $nested) {
                            if ($sw.ElapsedMilliseconds -gt 2000) { break }
                            & $inspectDir $nd.FullName 'drive scan'
                        }
                    } catch {}
                } elseif ($td.Name -ieq 'Games' -or $td.Name -ieq 'Modding' -or $td.Name -ieq 'Emulators') {
                    try {
                        $gameDirs = @(Get-ChildItem -LiteralPath $td.FullName -Directory -ErrorAction SilentlyContinue | Select-Object -First 35)
                        foreach ($gd in $gameDirs) {
                            if ($sw.ElapsedMilliseconds -gt 2000) { break }
                            & $inspectDir $gd.FullName 'Games folder'
                        }
                    } catch {}
                }
            }
        }
    } catch {}

    return @($candidates)
}

function Show-FolderBrowserDialog {
    param([string]$Description = 'Select your runner folder (containing larp.exe, vodka.exe, minixs.exe, jaxe.exe, vesper.exe, victory.exe, or another fork .exe)')
    try {
        Add-Type -AssemblyName System.Windows.Forms -ErrorAction Stop
        $owner = New-Object System.Windows.Forms.Form
        $owner.TopMost = $true
        $owner.StartPosition = [System.Windows.Forms.FormStartPosition]::CenterScreen
        $owner.Opacity = 0
        $owner.ShowInTaskbar = $false

        $dlg = New-Object System.Windows.Forms.FolderBrowserDialog
        $dlg.Description = $Description
        $dlg.ShowNewFolderButton = $false
        try {
            $res = $dlg.ShowDialog($owner)
            if ($res -eq [System.Windows.Forms.DialogResult]::OK -and -not [string]::IsNullOrWhiteSpace($dlg.SelectedPath)) {
                return $dlg.SelectedPath
            }
        } finally {
            $dlg.Dispose()
            $owner.Dispose()
        }
    } catch {
        Write-Warn 'Folder picker dialog is unavailable in this session. Paste or drag-and-drop the folder path instead.'
    }
    return ''
}

function Resolve-ExplicitTargetPath {
    param(
        [Parameter(Mandatory = $true)][string]$RawPath,
        [Parameter(Mandatory = $true)][string]$Mode
    )

    $cleaned = Sanitize-UserPath $RawPath
    if ([string]::IsNullOrWhiteSpace($cleaned)) {
        Write-Err 'Target path is empty.'
        return $null
    }

    if ([System.IO.File]::Exists($cleaned)) {
        $leafName = Split-Path -Leaf $cleaned
        $parentDir = Split-Path -Parent $cleaned
        Write-Info "File '$leafName' detected -> using its folder: $parentDir"
        $cleaned = $parentDir
    }

    $targetDir = Normalize-DirPath $cleaned
    if ([string]::IsNullOrWhiteSpace($targetDir) -or -not [System.IO.Directory]::Exists($targetDir)) {
        Write-Err "Target folder does not exist: $RawPath"
        return $null
    }

    $resolved = Resolve-SubfolderRedirect -Dir $targetDir -Mode $Mode
    $targetDir = $resolved.DirPath
    $runnerExes = @($resolved.RunnerExes)

    if ($runnerExes.Count -eq 0 -and $Mode -eq 'install' -and (Test-IsPureGameDataFolder -Dir $targetDir)) {
        Write-GameDataTargetError -Dir $targetDir
        return $null
    }

    if ($runnerExes.Count -gt 0) {
        Write-Ok "Runner verified: $($runnerExes -join ', ') in $targetDir"
    } elseif ($Mode -eq 'uninstall' -and (Test-HasViseInstalled -Dir $targetDir)) {
        Write-Ok "Existing VISE installation detected in $targetDir"
    } else {
        Write-Warn "No known runner executable found in '$targetDir'; proceeding with explicit target."
    }

    return [PSCustomObject]@{
        DirPath    = $targetDir
        RunnerExes = $runnerExes
    }
}

function Resolve-TargetRunnerFolder {
    param(
        [Parameter(Mandatory = $true)][string]$Mode # 'install' or 'uninstall'
    )

    Write-Info 'Scanning for runner folders, including AmericasLauncher builds...'
    $detected = @(Find-CandidateRunnerFolders)

    while ($true) {
        Write-Host ''
        if ($detected.Count -gt 0) {
            Write-Host '  Detected runner folder(s):' -ForegroundColor White
            for ($i = 0; $i -lt $detected.Count; $i++) {
                $item = $detected[$i]
                $tags = [System.Collections.Generic.List[string]]::new()
                $tags.Add($item.ExeName)
                if ($item.IsRunning) { $tags.Add('RUNNING') }
                if ($item.ViseInstalled) { $tags.Add('VISE installed') }
                $tagText = "[$($tags -join ' | ')]"
                $color = if ($item.IsRunning) { 'Yellow' } elseif ($item.ViseInstalled) { 'Green' } else { 'Cyan' }
                Write-Host ("    [{0}] {1}  " -f ($i + 1), $item.DirPath) -NoNewline -ForegroundColor White
                Write-Host $tagText -ForegroundColor $color
            }
            Write-Host ''
            Write-Host '  Enter a number above, paste/drag-and-drop a folder (or runner .exe),' -ForegroundColor Gray
            Write-Host '  type B to open Folder Browser, or press Enter / 0 to cancel.' -ForegroundColor Gray
        } else {
            Write-Warn 'No runner folders were auto-detected.'
            Write-Host ''
            Write-Host '  Paste or drag-and-drop your runner folder (or runner .exe) below,' -ForegroundColor Gray
            Write-Host '  type B to open Folder Browser, or press Enter / 0 to cancel.' -ForegroundColor Gray
        }
        Write-Host ''

        $rawInput = Read-PromptLine '  Target folder > '
        if ($null -eq $rawInput) { return $null }
        $trimmed = $rawInput.Trim()
        if ([string]::IsNullOrWhiteSpace($trimmed) -or $trimmed -eq '0' -or $trimmed -ieq 'q' -or $trimmed -ieq 'cancel') {
            return $null
        }

        $chosenPath = ''
        if ($trimmed -ieq 'b' -or $trimmed -ieq 'browse') {
            $chosenPath = Show-FolderBrowserDialog
            if ([string]::IsNullOrWhiteSpace($chosenPath)) {
                continue
            }
        } elseif ($trimmed -match '^\d+$') {
            $idx = [int]$trimmed - 1
            if ($idx -ge 0 -and $idx -lt $detected.Count) {
                $chosenPath = $detected[$idx].DirPath
            } else {
                Write-Warn "Invalid selection '$trimmed'. Pick 1..$($detected.Count) or paste a folder path."
                continue
            }
        } else {
            $chosenPath = Sanitize-UserPath $trimmed
        }

        if ([string]::IsNullOrWhiteSpace($chosenPath)) {
            Write-Warn 'Empty path. Please try again.'
            continue
        }

        # If the user dragged or pasted the runner .exe itself, use its parent folder cleanly.
        if ([System.IO.File]::Exists($chosenPath)) {
            $leafName = Split-Path -Leaf $chosenPath
            $parentDir = Split-Path -Parent $chosenPath
            Write-Info "File '$leafName' detected -> using its folder: $parentDir"
            $chosenPath = $parentDir
        }

        $targetDir = Normalize-DirPath $chosenPath
        if ([string]::IsNullOrWhiteSpace($targetDir) -or -not [System.IO.Directory]::Exists($targetDir)) {
            Write-Err "Folder does not exist: $chosenPath"
            continue
        }

        # Auto-redirect CNF-Larp/GIMZZY bin\, Ignition larp\bin\, or Rust target\release.
        $resolved = Resolve-SubfolderRedirect -Dir $targetDir -Mode $Mode
        $targetDir = $resolved.DirPath
        $runnerExes = @($resolved.RunnerExes)

        if ($runnerExes.Count -eq 0 -and $Mode -eq 'install' -and (Test-IsPureGameDataFolder -Dir $targetDir)) {
            Write-GameDataTargetError -Dir $targetDir
            continue
        }

        if ($runnerExes.Count -gt 0) {
            Write-Ok "Runner verified: $($runnerExes -join ', ') in $targetDir"
            return [PSCustomObject]@{
                DirPath    = $targetDir
                RunnerExes = $runnerExes
            }
        }

        # For uninstall, allow proceeding if VISE files are already present even without a known exe.
        if ($Mode -eq 'uninstall' -and (Test-HasViseInstalled -Dir $targetDir)) {
            Write-Ok "Existing VISE installation detected in $targetDir"
            return [PSCustomObject]@{
                DirPath    = $targetDir
                RunnerExes = @()
            }
        }

        # Neither a known runner nor game folder -> warn clearly and require explicit confirmation.
        Write-Host ''
        Write-Warn "No supported runner executable ($($RUNNER_PATTERNS -join ', ')) was found in:"
        Write-Host "      $targetDir" -ForegroundColor White
        $otherExes = @()
        try {
            $otherExes = @(Get-ChildItem -LiteralPath $targetDir -Filter '*.exe' -File -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Name -First 8)
        } catch {}
        if ($otherExes.Count -gt 0) {
            Write-Host "      Other .exe files here: $($otherExes -join ', ')" -ForegroundColor DarkGray
        } else {
            Write-Host '      No .exe files were found in this folder at all.' -ForegroundColor DarkGray
        }
        $confirm = Read-PromptLine '  Continue with this folder anyway (custom/renamed runner)? [y/N]: '
        if ($null -ne $confirm -and $confirm.Trim() -match '^[Yy]') {
            return [PSCustomObject]@{
                DirPath    = $targetDir
                RunnerExes = $otherExes
            }
        }
    }
}

function Wait-ForRunnerClosed {
    param(
        [Parameter(Mandatory = $true)][string]$TargetDir,
        [bool]$Interactive = $true
    )
    while ($true) {
        $runningHere = @(Get-RunningRunners -IncludeGame | Where-Object {
            -not [string]::IsNullOrWhiteSpace($_.DirPath) -and ($_.DirPath -ieq $TargetDir)
        })
        if ($runningHere.Count -eq 0) {
            return $true
        }
        $names = ($runningHere | ForEach-Object { "$($_.Name) (PID $($_.Pid))" }) -join ', '
        Write-Host ''
        Write-Warn "Runner is currently running from this folder: $names"
        Write-Host '      Please close the runner before installing/uninstalling so DLLs are not locked.' -ForegroundColor Yellow
        if (-not $Interactive) {
            return $false
        }
        $ans = Read-PromptLine '  Press Enter to re-check after closing, or type C to cancel: '
        if ($null -eq $ans -or $ans.Trim() -ieq 'c' -or $ans.Trim() -ieq 'cancel') {
            return $false
        }
    }
}

# Old in-place installs could record unrelated runner files. Apply the same
# payload boundaries on install and uninstall, even to a recorded path.
function Test-ManagedPayload {
    param([Parameter(Mandatory = $true)][string]$Rel)
    if ($Rel -match '[:\x00-\x1f]|(^|/)(\.{1,2}|\.data)(/|$)|//|[. ](/|$)' -or
        [System.IO.Path]::IsPathRooted($Rel)) { return $false }
    return (
        $Rel -in @('xinput1_4.dll', 'vise_core.dll', 'vise-bundle.json', 'vise.ini', 'vise.log',
                   'mods/README.txt', 'mods/stream/README.txt') -or
        $Rel -match '^plugins/(\.disabled/)?[^/]+\.asi$' -or
        $Rel -match '^profiles/[^/]+\.json$' -or
        $Rel -match '^tools/[^/]+\.(py|ps1|sh|json)$' -or
        $Rel -match '^scripts/.+\.(luau|png|wav)$'
    )
}

function Copy-DirectoryRecursiveTracked {
    param(
        [Parameter(Mandatory = $true)][string]$SourceDir,
        [Parameter(Mandatory = $true)][string]$DestRoot,
        [Parameter(Mandatory = $true)][string]$RelRoot,
        [Parameter(Mandatory = $true)][System.Collections.Generic.List[string]]$TrackedFiles,
        [Parameter(Mandatory = $true)][bool]$SameFolder,
        [Parameter(Mandatory = $true)][hashtable]$OldHashes,
        [Parameter(Mandatory = $true)][System.Collections.IDictionary]$NewHashes,
        [Parameter(Mandatory = $true)][AllowEmptyCollection()][System.Collections.Stack]$Journal,
        [string[]]$PreserveIfExists = @(),
        [string]$SkipFile = ''
    )
    $normSrc = Normalize-DirPath $SourceDir
    if ([string]::IsNullOrWhiteSpace($normSrc) -or -not [System.IO.Directory]::Exists($normSrc)) {
        return 0
    }
    $destBase = Join-Path $DestRoot $RelRoot
    Ensure-Directory -DirPath $destBase

    $preserveSet = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    foreach ($pf in $PreserveIfExists) {
        [void]$preserveSet.Add(($pf -replace '\\', '/'))
    }

    $count = 0
    $files = @(Get-ChildItem -LiteralPath $normSrc -File -Recurse -ErrorAction Stop)
    foreach ($f in $files) {
        $relInside = $f.FullName.Substring($normSrc.Length).TrimStart('\', '/')
        $relTarget = ($RelRoot + '/' + ($relInside -replace '\\', '/'))
        if (-not (Test-ManagedPayload -Rel $relTarget)) { continue }
        if ($relTarget -ieq $SkipFile) { continue }
        if ($SameFolder -and -not $OldHashes[$relTarget]) { continue }
        $destRel   = Resolve-DisabledRel -Dir $DestRoot -Rel $relTarget
        $destFile  = Join-Path $DestRoot ($destRel -replace '/', '\')
        if ($preserveSet.Contains($relTarget) -and [System.IO.File]::Exists($destFile)) {
            Write-Info "Preserved existing $relTarget"
            continue
        }
        $srcHash = Get-FileSha256Lower -LiteralPath $f.FullName
        $oldHash = $OldHashes[$relTarget]
        if ($SameFolder) {
            # Nothing is copied, so keep the earlier record: a differing file then counts as edited.
            $NewHashes[$relTarget] = $oldHash
        } else {
            $plugin = $relTarget -like 'plugins/*.asi'
            if (($plugin -or $relTarget -like 'scripts/*') -and [System.IO.File]::Exists($destFile)) {
                $current = Get-FileSha256Lower -LiteralPath $destFile
                if ($current -cne $srcHash) {
                    if (-not $oldHash -or ($plugin -and $current -cne $oldHash)) {
                        $bak = Backup-PreVise -LiteralPath $destFile
                        Write-Info "Backed up $destRel to $bak"
                    } elseif ($current -cne $oldHash) {
                        Write-Warn "Kept your edited $destRel (delete it and reinstall to get the new version)"
                        $NewHashes[$relTarget] = $oldHash
                        $TrackedFiles.Add($relTarget)
                        continue
                    }
                }
            }
            Write-InstallFile -Source $f.FullName -Destination $destFile -Journal $journal
            $NewHashes[$relTarget] = $srcHash
        }
        $TrackedFiles.Add($relTarget)
        $count++
    }
    return $count
}

# ---------------------------------------------------------------------------
# Core Install / Upgrade Implementation (returns integer exit code)
# ---------------------------------------------------------------------------
function Invoke-InstallCore {
    param(
        [Parameter(Mandatory = $true)][string]$TargetDir,
        [string[]]$RunnerExes = @(),
        [bool]$Interactive = $true,
        [bool]$InstallTrainer = $true
    )

    if (-not (Test-BundleReady)) {
        Show-MissingPayloadMessage
        return 2
    }

    $sameFolder = ($TargetDir -ieq $BundleDir)

    if (-not (Wait-ForRunnerClosed -TargetDir $TargetDir -Interactive $Interactive)) {
        Write-Err 'Runner process is still running from the target folder; close it and try again.'
        return 3
    }

    Write-Host ''
    Write-Info "Installing VISE into: $TargetDir"
    if ($sameFolder) {
        Write-Info 'Bundle is already extracted directly inside the runner folder; verifying layout in place.'
    }

    $trackedFiles = [System.Collections.Generic.List[string]]::new()
    $iniStatus = 'created'
    $journal = [System.Collections.Stack]::new()
    $committed = $false

    try {
        if (-not $sameFolder) { Assert-BundleChecksums }
        $record = Read-InstallRecord -Dir $TargetDir
        $listed = @{}
        if ($sameFolder) {
            # An extracted bundle can share its tree with personal scripts,
            # plugins and saves. Never infer ownership from presence alone.
            $listed = Read-BundleChecksums
            foreach ($rel in $listed.Keys) {
                if ($rel -ieq 'vise.ini' -and $record.Hashes[$rel]) { continue }
                $record.Hashes[$rel] = $listed[$rel]
            }
        }
        $newHashes = [ordered]@{}

        # 1. Preserve third-party proxies and local core builds before replacing either DLL.
        $xinputBak = Join-Path $TargetDir 'xinput1_4.dll.pre-vise.bak'
        foreach ($dll in @('xinput1_4.dll', 'vise_core.dll')) {
            $liveDll = Resolve-DisabledRel -Dir $TargetDir -Rel $dll
            $dst = Join-Path $TargetDir $liveDll
            if ($sameFolder -or -not [System.IO.File]::Exists($dst)) { continue }
            $current = Get-FileSha256Lower -LiteralPath $dst
            if ($current -cne $record.Hashes[$dll] -and
                $current -cne (Get-FileSha256Lower -LiteralPath (Join-Path $BundleDir $dll))) {
                $bak = Backup-PreVise -LiteralPath $dst
                Write-Info "Backed up pre-existing $liveDll to $bak"
            }
        }
        $hasXinputBackup = [System.IO.File]::Exists($xinputBak)

        # 2. Core runtime DLLs.
        foreach ($dll in @('xinput1_4.dll', 'vise_core.dll')) {
            $src = Join-Path $BundleDir $dll
            $liveDll = Resolve-DisabledRel -Dir $TargetDir -Rel $dll
            $dst = Join-Path $TargetDir $liveDll
            if (-not $sameFolder) {
                Write-InstallFile -Source $src -Destination $dst -Journal $journal
            }
            if ($sameFolder -and -not $record.Hashes[$dll]) { continue }
            $trackedFiles.Add($dll)
            $newHashes[$dll] = if ($sameFolder) { $record.Hashes[$dll] } else { Get-FileSha256Lower -LiteralPath $src }
            Write-Ok "Installed $liveDll"
        }

        # 2b. Machine-readable bundle manifest (when present in bundle).
        $srcBundleManifest = Join-Path $BundleDir 'vise-bundle.json'
        if ([System.IO.File]::Exists($srcBundleManifest)) {
            $dstBundleManifest = Join-Path $TargetDir 'vise-bundle.json'
            if (-not $sameFolder) {
                Write-InstallFile -Source $srcBundleManifest -Destination $dstBundleManifest -Journal $journal
            }
            if (-not $sameFolder -or $record.Hashes['vise-bundle.json']) {
                $trackedFiles.Add('vise-bundle.json')
                $newHashes['vise-bundle.json'] = if ($sameFolder) { $record.Hashes['vise-bundle.json'] } else { Get-FileSha256Lower -LiteralPath $srcBundleManifest }
            }
            Write-Ok 'Installed vise-bundle.json'
        }

        # Apply defaults to a new config or a verified, freshly extracted bundle config.
        $bundleIni = Join-Path $BundleDir 'vise.ini'
        $targetIni = Join-Path $TargetDir 'vise.ini'
        $hasTargetIni = [System.IO.File]::Exists($targetIni)
        $freshBundleIni = $sameFolder -and -not $record.Found -and $hasTargetIni -and
            $listed['vise.ini'] -and (Get-FileSha256Lower -LiteralPath $targetIni) -ceq $listed['vise.ini']

        if ($hasTargetIni -and -not $freshBundleIni) {
            $iniStatus = 'preserved (existing config kept)'
            # Carry the original digest through upgrades. An existing config
            # with no digest was never ours to delete.
            if ($record.Hashes['vise.ini']) { $newHashes['vise.ini'] = $record.Hashes['vise.ini'] }
            Write-Ok 'Preserved existing vise.ini'
        } else {
            $bundleIniText = if ([System.IO.File]::Exists($bundleIni)) {
                Set-BundleIniDefaults -Text ([System.IO.File]::ReadAllText($bundleIni))
            } else {
                $DEFAULT_VISE_INI
            }
            Write-InstallFile -Destination $targetIni -Text $bundleIniText -Journal $journal
            $iniStatus = 'defaults applied'
            $newHashes['vise.ini'] = Get-FileSha256Lower -LiteralPath $targetIni
            Write-Ok 'Applied default vise.ini settings'
        }
        if ($newHashes['vise.ini']) { $trackedFiles.Add('vise.ini') }

        # 4. Copy profiles/, plugins/ (preserving user plugin configs), scripts/ (preserving user scripts), tools/.
        $profilesCount = Copy-DirectoryRecursiveTracked -SourceDir (Join-Path $BundleDir 'profiles') -DestRoot $TargetDir -RelRoot 'profiles' -TrackedFiles $trackedFiles -SameFolder $sameFolder -OldHashes $record.Hashes -NewHashes $newHashes -Journal $journal
        Write-Ok "Installed profiles/ ($profilesCount file(s))"

        $skipPlugin = if ($InstallTrainer) { '' } else { $TRAINER_PLUGIN }
        if (-not $InstallTrainer -and $record.Hashes[$TRAINER_PLUGIN]) {
            $newHashes[$TRAINER_PLUGIN] = $record.Hashes[$TRAINER_PLUGIN]
            $trackedFiles.Add($TRAINER_PLUGIN)
        }
        if (-not $InstallTrainer -and $sameFolder) {
            $activeTrainer = Join-Path $TargetDir $TRAINER_PLUGIN
            if ([System.IO.File]::Exists($activeTrainer)) {
                $disabledTrainer = Join-Path $TargetDir 'plugins/.disabled/vise-menu.asi'
                if ([System.IO.File]::Exists($disabledTrainer)) {
                    throw 'Both active and disabled copies of vise-menu.asi exist. Move one copy before opting out.'
                }
                Ensure-Directory -DirPath (Split-Path -Parent $disabledTrainer)
                [System.IO.File]::Move($activeTrainer, $disabledTrainer)
                $journal.Push(@{ Path = $activeTrainer; Backup = $null; MovedTo = $disabledTrainer })
                Write-Ok 'Moved the bundled trainer to plugins/.disabled/vise-menu.asi'
            }
        }
        $pluginsCount = Copy-DirectoryRecursiveTracked -SourceDir (Join-Path $BundleDir 'plugins') -DestRoot $TargetDir -RelRoot 'plugins' -TrackedFiles $trackedFiles -SameFolder $sameFolder -OldHashes $record.Hashes -NewHashes $newHashes -Journal $journal -PreserveIfExists $PRESERVED_PLUGIN_FILES -SkipFile $skipPlugin
        Write-Ok "Installed plugins/ ($pluginsCount file(s))"

        $scriptsCount = Copy-DirectoryRecursiveTracked -SourceDir (Join-Path $BundleDir 'scripts') -DestRoot $TargetDir -RelRoot 'scripts' -TrackedFiles $trackedFiles -SameFolder $sameFolder -OldHashes $record.Hashes -NewHashes $newHashes -Journal $journal
        Write-Ok "Installed scripts/ ($scriptsCount file(s))"

        # Clean up legacy pre-v0.4 active starter files that were moved into
        # plugins/.disabled/ or scripts/examples/ so upgrades do not keep old hotkeys active.
        $retiredDefaults = @(
            @{ Active = 'plugins\hello.asi';        Moved = 'plugins\.disabled\hello.asi' }
            @{ Active = 'scripts\vise_trainer.luau'; Moved = 'scripts\examples\vise_trainer.luau' }
            @{ Active = 'scripts\reminder.luau';     Moved = 'scripts\examples\reminder.luau' }
        )
        foreach ($item in $retiredDefaults) {
            $oldFile   = Join-Path $TargetDir $item.Active
            $movedFile = Join-Path $TargetDir $item.Moved
            $activeRel = $item.Active -replace '\\', '/'
            # A manifest that does not list the active path means the user put the file there.
            $userAdded = $record.Found -and ($record.Files -notcontains $activeRel)
            if (-not $sameFolder -and -not $userAdded -and [System.IO.File]::Exists($oldFile) -and [System.IO.File]::Exists($movedFile)) {
                try {
                    if ($activeRel -like 'scripts/*') {
                        $current = Get-FileSha256Lower -LiteralPath $oldFile
                        $oldHash = $record.Hashes[$activeRel]
                        if ($oldHash -and $current -cne $oldHash) {
                            Write-Warn "Kept your edited $($item.Active)"
                            continue
                        }
                        if (-not $oldHash -and $current -cne (Get-FileSha256Lower -LiteralPath $movedFile)) {
                            $bak = Backup-PreVise -LiteralPath $oldFile
                            Write-Info "Backed up $($item.Active) to $bak"
                        }
                    }
                    $retired = Join-Path (Split-Path -Parent $oldFile) ('.vise-old-' + [System.IO.Path]::GetRandomFileName())
                    [System.IO.File]::Move($oldFile, $retired)
                    $journal.Push(@{ Path = $oldFile; Backup = $retired })
                    Write-Ok "Removed retired starter '$($item.Active)' (now in $($item.Moved))"
                } catch {}
            }
        }

        $bundleToolsDir = Join-Path $BundleDir 'tools'
        if ([System.IO.Directory]::Exists($bundleToolsDir)) {
            $toolsCount = Copy-DirectoryRecursiveTracked -SourceDir $bundleToolsDir -DestRoot $TargetDir -RelRoot 'tools' -TrackedFiles $trackedFiles -SameFolder $sameFolder -OldHashes $record.Hashes -NewHashes $newHashes -Journal $journal
            Write-Ok "Installed tools/ ($toolsCount file(s))"
        }

        # 5. Prepare mods/ and mods/stream/ (preserving any user mods!).
        $modsDir   = Join-Path $TargetDir 'mods'
        $streamDir = Join-Path $modsDir 'stream'
        Ensure-Directory -DirPath $modsDir
        Ensure-Directory -DirPath $streamDir

        # Only seed missing guides. A runner's mods tree is never a payload.
        foreach ($rel in @('mods/README.txt', 'mods/stream/README.txt')) {
            $dst = Join-Path $TargetDir $rel
            $src = Join-Path $BundleDir $rel
            if ([System.IO.File]::Exists($dst)) {
                if (-not $record.Hashes[$rel]) { continue }
                $newHashes[$rel] = $record.Hashes[$rel]
            } else {
                if ([System.IO.File]::Exists($src)) {
                    Write-InstallFile -Source $src -Destination $dst -Journal $journal
                } else {
                    $guide = if ($rel -eq 'mods/README.txt') { $DEFAULT_MODS_README } else { $DEFAULT_STREAM_README }
                    Write-InstallFile -Text $guide -Destination $dst -Journal $journal
                }
                $newHashes[$rel] = Get-FileSha256Lower -LiteralPath $dst
            }
            $trackedFiles.Add($rel)
        }
        Write-Ok 'Prepared mods/ and mods/stream/ (existing user mods preserved)'

        # 6. Save clean install manifest for reliable future uninstall.
        $uniqueTracked = @($trackedFiles | Select-Object -Unique | Sort-Object)
        $manifestObj = [ordered]@{
            schema                    = 'vise.installer_manifest.v1'
            installed_at_utc          = [DateTime]::UtcNow.ToString('o')
            bundle_name               = $BundleFolderName
            runner_exes               = @($RunnerExes)
            backed_up_existing_xinput = $hasXinputBackup
            installed_files           = $uniqueTracked
            file_hashes               = $newHashes
        }
        $manifestPath = Join-Path $TargetDir $MANIFEST_NAME
        $manifestJson = ($manifestObj | ConvertTo-Json -Depth 4) + "`n"
        Write-InstallFile -Destination $manifestPath -Text $manifestJson -Journal $journal

        $committed = $true

        # 7. Summary banner.
        $installedPlugins = @()
        try {
            $installedPlugins = @(Get-ChildItem -LiteralPath (Join-Path $TargetDir 'plugins') -Filter '*.asi' -File -ErrorAction SilentlyContinue | Sort-Object Name | Select-Object -ExpandProperty Name)
        } catch {}

        Write-Host ''
        Write-Host '  ====================================================================' -ForegroundColor Green
        Write-Host '   VISE INSTALLED SUCCESSFULLY!' -ForegroundColor Green
        Write-Host '  ====================================================================' -ForegroundColor Green
        Write-Host "  Target folder : $TargetDir" -ForegroundColor White
        if ($RunnerExes.Count -gt 0) {
            Write-Host "  Runner        : $($RunnerExes -join ', ')" -ForegroundColor White
        }
        Write-Host "  Plugins       : $($installedPlugins -join ', ')" -ForegroundColor White
        Write-Host "  Config        : vise.ini ($iniStatus)" -ForegroundColor White
        Write-Host ''
        Write-Host '  Next steps:' -ForegroundColor Cyan
        Write-Host '    1. Launch your runner as usual -- VISE loads automatically.' -ForegroundColor Gray
        if ($installedPlugins -contains 'vise-menu.asi') {
            Write-Host '    2. Press F4 in-game to open the VISE Trainer Menu.' -ForegroundColor Gray
        }
        if ($installedPlugins -contains 'vise-mnk.asi') {
            Write-Host '    3. PC Mouse & Keyboard (vise-mnk.asi) is active by default (F2 = Mouse Look).' -ForegroundColor Gray
        }
        Write-Host "    Drop .asi mods into $(Join-Path $TargetDir 'plugins')\" -ForegroundColor Gray
        Write-Host "    Drop .luau scripts into $(Join-Path $TargetDir 'scripts')\" -ForegroundColor Gray
        Write-Warn "Keep VISE's xinput1_4.dll in place. Another loader's xinput1_4.dll would replace it."
        Write-Host '    Asset overrides and add-ons go into mods/ or mods/stream/.' -ForegroundColor Gray
        Write-Host '    Need help or want mods? Join Fluxer: https://fluxer.gg/qVj9nZUv' -ForegroundColor Gray
        Write-Host ''
        return 0
    } catch [System.UnauthorizedAccessException] {
        Write-Host ''
        Write-Err "Permission denied while writing to '$TargetDir'."
        Write-Host '      Try right-clicking Install-VISE.cmd -> "Run as administrator",' -ForegroundColor Yellow
        Write-Host '      or move your runner folder outside Program Files.' -ForegroundColor Yellow
        return 1
    } catch [System.IO.IOException] {
        Write-Host ''
        Write-Err "File copy failed (file may be locked by a running runner): $($_.Exception.Message)"
        Write-Host '      Close your runner completely and run Install-VISE.cmd again.' -ForegroundColor Yellow
        return 3
    } catch {
        Write-Host ''
        Write-Err "Install failed: $($_.Exception.Message)"
        return 1
    } finally {
        Complete-InstallJournal -Journal $journal -Committed $committed
    }
}

# ---------------------------------------------------------------------------
# Core Uninstall Implementation (returns integer exit code)
# ---------------------------------------------------------------------------
function Invoke-UninstallCore {
    param(
        [Parameter(Mandatory = $true)][string]$TargetDir,
        [bool]$Interactive = $true
    )

    if (-not (Wait-ForRunnerClosed -TargetDir $TargetDir -Interactive $Interactive)) {
        Write-Err 'Runner process is still running from the target folder; close it and try again.'
        return 3
    }

    # Gather files to remove (manifest + known VISE files).
    $manifestPath = Join-Path $TargetDir $MANIFEST_NAME
    $filesToRemove = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)

    $record = Read-InstallRecord -Dir $TargetDir
    foreach ($rf in $record.Files) {
        [void]$filesToRemove.Add($rf)
    }

    # Standard VISE files (covers manual/Ignition installs too; never includes runner exes, SDL3.dll, or user mods/saves).
    $knownViseFiles = @(
        'xinput1_4.dll',
        'vise_core.dll',
        'vise-bundle.json',
        'vise.ini',
        'vise.log',
        'profiles/1.0.2.1.json',
        'profiles/natives.1.0.2.1.json',
        'profiles/natives.example.json',
        'profiles/schema.json',
        'plugins/hello.asi',
        'plugins/.disabled/hello.asi',
        'plugins/vise-luau.asi',
        'plugins/vise-menu.asi',
        'plugins/vise-vfs.asi',
        'plugins/vise-mnk.asi',
        'scripts/reminder.luau',
        'scripts/vise_trainer.luau',
        'mods/README.txt',
        'mods/stream/README.txt',
        'tools/vise-manage.py',
        'tools/vise-manage.ps1',
        'tools/vise-manage.sh'
    )
    foreach ($kf in $knownViseFiles) {
        [void]$filesToRemove.Add($kf)
    }

    # Also include bundle scripts/lib and scripts/examples filenames if bundle is present.
    foreach ($sub in @('scripts\lib', 'scripts\examples')) {
        $srcSub = Join-Path $BundleDir $sub
        if ([System.IO.Directory]::Exists($srcSub)) {
            foreach ($bf in @(Get-ChildItem -LiteralPath $srcSub -Filter '*.luau' -File -ErrorAction SilentlyContinue)) {
                $rel = ($sub -replace '\\', '/') + '/' + $bf.Name
                [void]$filesToRemove.Add($rel)
            }
        }
    }

    # Protected files that must NEVER be deleted by uninstall.
    $protectedSet = [System.Collections.Generic.HashSet[string]]::new([System.StringComparer]::OrdinalIgnoreCase)
    [void]$protectedSet.Add('SDL3.dll')
    [void]$protectedSet.Add('vise.ini.bak')
    foreach ($pf in $PRESERVED_PLUGIN_FILES) {
        [void]$protectedSet.Add(($pf -replace '\\', '/'))
    }

    # Filter to files that actually exist in TargetDir AND never delete .exe, SDL3.dll, or traversal paths.
    $existingTargets = [System.Collections.Generic.List[string]]::new()
    $keptEdited = [System.Collections.Generic.List[string]]::new()
    $keepProxy = $false
    foreach ($rel in @($filesToRemove | Sort-Object)) {
        $normRel = $rel -replace '\\', '/'
        if (-not (Test-ManagedPayload -Rel $normRel)) { continue }
        if ($protectedSet.Contains($normRel)) { continue }
        $liveRel = Resolve-DisabledRel -Dir $TargetDir -Rel $normRel
        $full = Join-Path $TargetDir ($liveRel -replace '/', '\')
        if (-not [System.IO.File]::Exists($full) -or $existingTargets.Contains($liveRel)) { continue }
        $recorded = $record.Hashes[$normRel]
        if (($normRel -ieq 'vise.ini' -or $normRel -like 'mods/*') -and
            (-not $recorded -or (Get-FileSha256Lower -LiteralPath $full) -cne $recorded)) {
            $keptEdited.Add($liveRel)
            continue
        }
        if ($normRel -match '^(scripts|plugins|tools|profiles)/' -or $normRel -in @('vise_core.dll', 'vise-bundle.json')) {
            # Remove only recorded or byte-identical bundled files. A matching
            # basename alone does not establish that VISE installed a plugin.
            $shipped = @($recorded)
            if (-not $recorded -and $TargetDir -ine $BundleDir) {
                $leaf = Split-Path -Leaf $normRel
                $sources = @((Join-Path $BundleDir $normRel))
                if ($normRel -like 'scripts/*') { $sources += Join-Path $BundleDir "scripts\examples\$leaf" }
                $shipped = @($sources |
                    Where-Object { [System.IO.File]::Exists($_) } |
                    ForEach-Object { Get-FileSha256Lower -LiteralPath $_ })
            }
            if ($shipped -notcontains (Get-FileSha256Lower -LiteralPath $full)) {
                $keptEdited.Add($liveRel)
                continue
            }
        }
        if ($normRel -ieq 'xinput1_4.dll') {
            $current = Get-FileSha256Lower -LiteralPath $full
            $bundled = Join-Path $BundleDir 'xinput1_4.dll'
            if ($current -cne $recorded -and
                -not ($TargetDir -ine $BundleDir -and [System.IO.File]::Exists($bundled) -and $current -ceq (Get-FileSha256Lower -LiteralPath $bundled))) {
                $keepProxy = $true
                continue
            }
        }
        $existingTargets.Add($liveRel)
    }
    $hasManifest = $record.HasCli -or [System.IO.File]::Exists($manifestPath)
    $xinputBak = Join-Path $TargetDir 'xinput1_4.dll.pre-vise.bak'
    $hasBackup = [System.IO.File]::Exists($xinputBak)

    if ($existingTargets.Count -eq 0 -and -not $hasManifest -and -not $hasBackup) {
        Write-Host ''
        Write-Warn "No VISE files were found in: $TargetDir"
        return 4
    }

    Write-Host ''
    Write-Host "  Target folder: $TargetDir" -ForegroundColor White
    Write-Host "  VISE files to remove ($($existingTargets.Count)):" -ForegroundColor Yellow
    foreach ($rel in $existingTargets) {
        Write-Host "    - $rel" -ForegroundColor DarkGray
    }
    if ($keptEdited.Count -gt 0) {
        Write-Host "  Local files to keep: $($keptEdited -join ', ')" -ForegroundColor Cyan
    }
    if ($keepProxy) {
        Write-Warn 'xinput1_4.dll is not the one VISE installed, so it will be kept.'
    } elseif ($hasBackup) {
        Write-Host '  Backup to restore: xinput1_4.dll.pre-vise.bak -> xinput1_4.dll' -ForegroundColor Cyan
    }
    Write-Host ''
    Write-Host '  Your runner .exe, SDL3.dll, game saves, and custom mods/scripts/plugins will NOT be touched.' -ForegroundColor Green

    if ($Interactive) {
        $confirm = Read-PromptLine '  Proceed with uninstalling VISE? [y/N]: '
        if ($null -eq $confirm -or $confirm.Trim() -notmatch '^[Yy]') {
            Write-Info 'Uninstall cancelled.'
            return 0
        }
    }

    $removedCount = 0
    try {
        foreach ($rel in $existingTargets) {
            $full = Join-Path $TargetDir ($rel -replace '/', '\')
            if ([System.IO.File]::Exists($full)) {
                [System.IO.File]::Delete($full)
                $removedCount++
            }
        }
        if ($hasManifest -and [System.IO.File]::Exists($manifestPath)) {
            [System.IO.File]::Delete($manifestPath)
        }

        if ($record.HasCli) {
            [System.IO.File]::Delete((Join-Path $TargetDir $CLI_MANIFEST_NAME))
        }

        # Restore the pre-existing non-VISE xinput1_4.dll, unless another one has since taken its place.
        $targetXinput = Join-Path $TargetDir 'xinput1_4.dll'
        if (-not $keepProxy -and [System.IO.File]::Exists($xinputBak)) {
            if ([System.IO.File]::Exists($targetXinput)) {
                [System.IO.File]::Delete($targetXinput)
            }
            [System.IO.File]::Move($xinputBak, $targetXinput)
            Write-Ok 'Restored pre-existing xinput1_4.dll from xinput1_4.dll.pre-vise.bak'
        }

        # Remove VISE directories ONLY if completely empty (never touch user files!).
        $dirsToPrune = @(
            'mods\stream',
            'mods',
            'scripts\lib',
            'scripts\examples',
            'scripts',
            'plugins',
            'profiles',
            'tools'
        )
        $keptNonEmpty = [System.Collections.Generic.List[string]]::new()
        foreach ($d in $dirsToPrune) {
            $fullDir = Join-Path $TargetDir $d
            if ([System.IO.Directory]::Exists($fullDir)) {
                $children = @(Get-ChildItem -LiteralPath $fullDir -Force -ErrorAction SilentlyContinue)
                if ($children.Count -eq 0) {
                    [System.IO.Directory]::Delete($fullDir, $false)
                } else {
                    $keptNonEmpty.Add($d)
                }
            }
        }

        Write-Host ''
        Write-Host '  ====================================================================' -ForegroundColor Green
        Write-Host "   VISE UNINSTALLED CLEANLY! ($removedCount file(s) removed)" -ForegroundColor Green
        Write-Host '  ====================================================================' -ForegroundColor Green
        if ($keptNonEmpty.Count -gt 0) {
            Write-Info "Kept non-empty folder(s) containing your custom files: $($keptNonEmpty -join ', ')"
        }
        Write-Host '  Runner executable, SDL3.dll, custom mods/scripts, and saves were left untouched.' -ForegroundColor Gray
        return 0
    } catch {
        Write-Host ''
        Write-Err "Uninstall encountered an error: $($_.Exception.Message)"
        Write-Host '      Make sure your runner is closed and try again.' -ForegroundColor Yellow
        return 1
    }
}

# ---------------------------------------------------------------------------
# Interactive Menu Wrappers
# ---------------------------------------------------------------------------
function Invoke-InstallViseInteractive {
    param([string]$PreselectedPath = '')
    Show-Banner
    Write-Host '  --- Install / Update VISE ---' -ForegroundColor White
    Write-Host ''

    if (-not (Test-BundleReady)) {
        Show-MissingPayloadMessage
        Wait-ForEnter
        return
    }

    $selection = if (-not [string]::IsNullOrWhiteSpace($PreselectedPath)) {
        Resolve-ExplicitTargetPath -RawPath $PreselectedPath -Mode 'install'
    } else {
        Resolve-TargetRunnerFolder -Mode 'install'
    }
    if ($null -eq $selection) {
        Write-Info 'Install cancelled.'
        Wait-ForEnter
        return
    }

    $trainerChoice = Read-PromptLine '  [Y/n] Install built-in trainer menu (vise-menu.asi)? '
    $installTrainer = $trainerChoice -notmatch '^\s*n(o)?\s*$'
    $null = Invoke-InstallCore -TargetDir $selection.DirPath -RunnerExes $selection.RunnerExes -Interactive $true -InstallTrainer $installTrainer
    Wait-ForEnter
}

function Invoke-UninstallViseInteractive {
    Show-Banner
    Write-Host '  --- Uninstall VISE ---' -ForegroundColor White
    Write-Host ''

    $selection = Resolve-TargetRunnerFolder -Mode 'uninstall'
    if ($null -eq $selection) {
        Write-Info 'Uninstall cancelled.'
        Wait-ForEnter
        return
    }

    $null = Invoke-UninstallCore -TargetDir $selection.DirPath -Interactive $true
    Wait-ForEnter
}

function Show-CliUsage {
    Write-Host 'VISE 1-Click Installer CLI Usage:' -ForegroundColor Cyan
    Write-Host '  Install-VISE.cmd                           Launch interactive installer menu'
    Write-Host '  Install-VISE.cmd /install   "<runner_dir>" [--no-trainer] Install / upgrade'
    Write-Host '  Install-VISE.cmd /uninstall "<runner_dir>" Non-interactive clean uninstall'
    Write-Host '  Install-VISE.cmd /help                     Show this help text'
    Write-Host ''
    Write-Host 'Exit codes: 0=OK, 1=Error/Bad args, 2=Missing bundle DLLs, 3=Runner running/locked, 4=Nothing to uninstall'
}

# ---------------------------------------------------------------------------
# Entry Point: CLI Mode vs Interactive Menu
# ---------------------------------------------------------------------------
$arg1 = if ($null -ne $env:VISE_ARG1) { $env:VISE_ARG1.Trim() } else { '' }
$arg2 = if ($null -ne $env:VISE_ARG2) { $env:VISE_ARG2.Trim() } else { '' }

if (-not [string]::IsNullOrWhiteSpace($arg1)) {
    switch -Regex ($arg1.ToLowerInvariant()) {
        '^(/|\-\-?)install$' {
            if (-not (Test-BundleReady)) {
                Show-MissingPayloadMessage
                exit 2
            }
            if ([string]::IsNullOrWhiteSpace($arg2)) {
                Write-Err 'Missing target folder for /install.'
                Show-CliUsage
                exit 1
            }
            $trainerFlag = $env:VISE_ARG3
            if ($trainerFlag -and $trainerFlag -notin @('--no-trainer', '--without-menu')) {
                Write-Err "Unknown install option: $trainerFlag"
                exit 1
            }
            $sel = Resolve-ExplicitTargetPath -RawPath $arg2 -Mode 'install'
            if ($null -eq $sel) {
                exit 1
            }
            $code = Invoke-InstallCore -TargetDir $sel.DirPath -RunnerExes $sel.RunnerExes -Interactive $false -InstallTrainer (-not $trainerFlag)
            exit $code
        }
        '^(/|\-\-?)uninstall$' {
            if ([string]::IsNullOrWhiteSpace($arg2)) {
                Write-Err 'Missing target folder for /uninstall.'
                Show-CliUsage
                exit 1
            }
            $sel = Resolve-ExplicitTargetPath -RawPath $arg2 -Mode 'uninstall'
            if ($null -eq $sel) {
                exit 1
            }
            $code = Invoke-UninstallCore -TargetDir $sel.DirPath -Interactive $false
            exit $code
        }
        '^(/(\?|help)|\-\-?help|\-h)$' {
            Show-CliUsage
            exit 0
        }
        default {
            # Dragging a runner folder or .exe directly onto Install-VISE.cmd in Windows Explorer.
            if ($arg1.StartsWith('/') -or $arg1.StartsWith('-')) {
                Write-Err "Unknown argument: $arg1"
                Show-CliUsage
                exit 1
            }
            Invoke-InstallViseInteractive -PreselectedPath $arg1
            exit 0
        }
    }
}

# Interactive Main Menu Loop
while ($true) {
    Show-Banner

    if (-not (Test-BundleReady)) {
        Write-Warn 'Bundle DLLs (xinput1_4.dll / vise_core.dll) not found next to Install-VISE.cmd.'
        Write-Host '      Extract the ENTIRE ZIP archive before choosing [1] Install.' -ForegroundColor Yellow
        Write-Host ''
    }

    Write-Host '  What would you like to do?' -ForegroundColor White
    Write-Host ''
    Write-Host '    [1] Install / Update VISE        (1-Click setup into your runner folder)' -ForegroundColor Green
    Write-Host '    [2] Uninstall VISE               (Clean removal; keeps runner & saves)' -ForegroundColor Yellow
    Write-Host '    [3] Open VISE Fluxer Community   (https://fluxer.gg/qVj9nZUv)' -ForegroundColor Cyan
    Write-Host '    [4] Open VISE Native DB          (https://letilav0.github.io/VISE/)' -ForegroundColor Cyan
    Write-Host '    [0] Exit' -ForegroundColor DarkGray
    Write-Host ''

    $choice = Read-PromptLine '  Select an option [1-4, 0 to exit]: '
    if ($null -eq $choice) {
        break
    }

    switch ($choice.Trim()) {
        '1' { Invoke-InstallViseInteractive }
        '2' { Invoke-UninstallViseInteractive }
        '3' {
            Open-UrlSafe -Url $FLUXER_URL -Label 'VISE Fluxer Community'
            Wait-ForEnter
        }
        '4' {
            Open-UrlSafe -Url $NATIVE_DB_URL -Label 'VISE Native DB'
            Wait-ForEnter
        }
        '0' { break }
        'q' { break }
        'Q' { break }
        default {
            Write-Warn "Unknown option '$choice'. Please enter 1, 2, 3, 4, or 0."
            Start-Sleep -Milliseconds 900
        }
    }

    if ($choice.Trim() -in @('0', 'q', 'Q')) {
        break
    }
}
exit 0
