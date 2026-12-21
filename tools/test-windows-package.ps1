[CmdletBinding()]
param(
    [string]$PackageDir = "",
    [int]$StartupTimeoutSeconds = 20,
    [switch]$KeepWorkspace
)

$ErrorActionPreference = "Stop"
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
$repoRoot = Split-Path -Parent $PSScriptRoot
$loginWindowTitle = [System.Text.Encoding]::UTF8.GetString(
    [System.Convert]::FromBase64String("55m75b2VIC0g5Zu+5Lmm566h55CG57O757uf"))
$initialAdminWindowTitle = [System.Text.Encoding]::UTF8.GetString(
    [System.Convert]::FromBase64String("5Yib5bu65Yid5aeL566h55CG5ZGY"))
if ([string]::IsNullOrWhiteSpace($PackageDir)) {
    $PackageDir = Join-Path $repoRoot "dist\qt-library-management"
}
if (-not (Test-Path -LiteralPath $PackageDir)) {
    throw "Package directory was not found: $PackageDir"
}
$PackageDir = (Resolve-Path -LiteralPath $PackageDir).Path

$requiredFiles = @(
    "qt-library-management.exe",
    "Qt6Core.dll",
    "Qt6Gui.dll",
    "Qt6Widgets.dll",
    "Qt6Sql.dll",
    "Qt6Network.dll",
    "platforms\qwindows.dll",
    "sqldrivers\qsqlite.dll"
)
foreach ($relativePath in $requiredFiles) {
    if (-not (Test-Path -LiteralPath (Join-Path $PackageDir $relativePath))) {
        throw "Required runtime file is missing: $relativePath"
    }
}

$tempRoot = Join-Path ([System.IO.Path]::GetTempPath()) (
    "qt-library-package-smoke-" + [Guid]::NewGuid().ToString("N")
)
New-Item -ItemType Directory -Force -Path $tempRoot | Out-Null
Copy-Item -Path (Join-Path $PackageDir "*") -Destination $tempRoot -Recurse -Force

$exePath = Join-Path $tempRoot "qt-library-management.exe"
$databasePath = Join-Path $tempRoot "smoke-demo.sqlite3"
$normalDatabasePath = Join-Path $tempRoot "smoke-normal.sqlite3"
$oldPath = $env:PATH
$oldPluginPath = $env:QT_PLUGIN_PATH
$oldPlatformPluginPath = $env:QT_QPA_PLATFORM_PLUGIN_PATH
$process = $null

function Wait-ForWindowTitle {
    param(
        [System.Diagnostics.Process]$Process,
        [string]$Title,
        [int]$TimeoutSeconds
    )
    $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
    do {
        Start-Sleep -Milliseconds 200
        $Process.Refresh()
        if ($Process.HasExited) {
            throw "Packaged application exited while waiting for '$Title' with code $($Process.ExitCode)."
        }
        if ($Process.MainWindowTitle.StartsWith($Title, [System.StringComparison]::Ordinal)) {
            return
        }
    } while ((Get-Date) -lt $deadline)
    throw "Window '$Title' was not reached within $TimeoutSeconds seconds (current: '$($Process.MainWindowTitle)')."
}

function Set-DialogEditValue {
    param([System.Diagnostics.Process]$Process, [string]$Value)
    $deadline = (Get-Date).AddSeconds(5)
    $root = $null
    do {
        try {
            $Process.Refresh()
            if ($Process.MainWindowHandle -ne [IntPtr]::Zero) {
                $root = [System.Windows.Automation.AutomationElement]::FromHandle($Process.MainWindowHandle)
            }
        } catch {
            $root = $null
        }
        if ($null -eq $root) {
            Start-Sleep -Milliseconds 150
        }
    } while ($null -eq $root -and (Get-Date) -lt $deadline)
    if ($null -eq $root) {
        throw "The active Qt dialog was not ready."
    }
    $condition = New-Object System.Windows.Automation.PropertyCondition(
        [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
        [System.Windows.Automation.ControlType]::Edit)
    $edit = $root.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $condition)
    if ($null -eq $edit) {
        throw "Input dialog edit control was not found."
    }
    $edit.GetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern).SetValue($Value)
}

function Invoke-DialogButton {
    param([System.Diagnostics.Process]$Process, [string]$Name)
    $deadline = (Get-Date).AddSeconds(5)
    $root = $null
    do {
        try {
            $Process.Refresh()
            if ($Process.MainWindowHandle -ne [IntPtr]::Zero) {
                $root = [System.Windows.Automation.AutomationElement]::FromHandle($Process.MainWindowHandle)
            }
        } catch {
            $root = $null
        }
        if ($null -eq $root) {
            Start-Sleep -Milliseconds 150
        }
    } while ($null -eq $root -and (Get-Date) -lt $deadline)
    if ($null -eq $root) {
        throw "The active Qt dialog was not ready."
    }
    $condition = New-Object System.Windows.Automation.PropertyCondition(
        [System.Windows.Automation.AutomationElement]::NameProperty,
        $Name)
    $button = $root.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $condition)
    if ($null -eq $button) {
        throw "Dialog button '$Name' was not found."
    }
    $button.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
}

try {
    # Keep only Windows system directories so Qt libraries must come from the package.
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    Remove-Item Env:QT_PLUGIN_PATH -ErrorAction SilentlyContinue
    Remove-Item Env:QT_QPA_PLATFORM_PLUGIN_PATH -ErrorAction SilentlyContinue

    $process = Start-Process -FilePath $exePath `
        -ArgumentList @("--demo", "--database", $databasePath) `
        -WorkingDirectory $tempRoot `
        -PassThru

    Wait-ForWindowTitle $process $loginWindowTitle $StartupTimeoutSeconds
    $demoWindowTitle = $process.MainWindowTitle
    if (-not (Test-Path -LiteralPath $databasePath)) {
        throw "Demo database was not created: $databasePath (window: '$($process.MainWindowTitle)')"
    }
    if ((Get-Item -LiteralPath $databasePath).Length -le 0) {
        throw "Demo database is empty."
    }

    Stop-Process -Id $process.Id -Force
    $process.WaitForExit()
    $process = $null
    Remove-Item Env:QT_PLUGIN_PATH -ErrorAction SilentlyContinue
    Remove-Item Env:QT_QPA_PLATFORM_PLUGIN_PATH -ErrorAction SilentlyContinue

    # Normal first-run mode must create an initial administrator before showing login.
    $process = Start-Process -FilePath $exePath `
        -ArgumentList @("--database", $normalDatabasePath) `
        -WorkingDirectory $tempRoot `
        -PassThru
    Wait-ForWindowTitle $process $initialAdminWindowTitle $StartupTimeoutSeconds
    Set-DialogEditValue $process "smoke-admin"
    Invoke-DialogButton $process "OK"
    Start-Sleep -Milliseconds 500
    Set-DialogEditValue $process "SmokeAdmin123"
    Invoke-DialogButton $process "OK"
    Start-Sleep -Milliseconds 500
    Set-DialogEditValue $process "SmokeAdmin123"
    Invoke-DialogButton $process "OK"
    Wait-ForWindowTitle $process $loginWindowTitle $StartupTimeoutSeconds
    if (-not (Test-Path -LiteralPath $normalDatabasePath)) {
        throw "Normal-mode database was not created: $normalDatabasePath"
    }
    $normalDatabaseBytes = (Get-Item -LiteralPath $normalDatabasePath).Length
    if ($normalDatabaseBytes -le 0) {
        throw "Normal-mode database is empty."
    }

    [PSCustomObject]@{
        Result = "Passed"
        DemoWindowTitle = $demoWindowTitle
        DemoDatabaseBytes = (Get-Item -LiteralPath $databasePath).Length
        InitialAdminFlow = "Passed"
        NormalDatabaseBytes = $normalDatabaseBytes
        IsolatedDirectory = $tempRoot
    }
}
finally {
    if ($null -ne $process -and -not $process.HasExited) {
        Stop-Process -Id $process.Id -Force
        $process.WaitForExit()
    }
    $env:PATH = $oldPath
    if ($null -eq $oldPluginPath) {
        Remove-Item Env:QT_PLUGIN_PATH -ErrorAction SilentlyContinue
    } else {
        $env:QT_PLUGIN_PATH = $oldPluginPath
    }
    if ($null -eq $oldPlatformPluginPath) {
        Remove-Item Env:QT_QPA_PLATFORM_PLUGIN_PATH -ErrorAction SilentlyContinue
    } else {
        $env:QT_QPA_PLATFORM_PLUGIN_PATH = $oldPlatformPluginPath
    }
    if (-not $KeepWorkspace -and (Test-Path -LiteralPath $tempRoot)) {
        Remove-Item -LiteralPath $tempRoot -Recurse -Force
    }
}
