param()
$ErrorActionPreference = 'Stop'
$dll = Join-Path $PSScriptRoot 'package/VirtualCameraMediaSource.dll'
if (-not (Test-Path -LiteralPath $dll)) { throw 'The bundled camera source is missing.' }

if (-not ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator)) {
    $shell = (Get-Process -Id $PID).Path
    $child = Start-Process -FilePath $shell -ArgumentList @('-NoProfile','-File', ('"' + $PSCommandPath + '"')) -Verb RunAs -WindowStyle Hidden -Wait -PassThru
    if ($child.ExitCode -ne 0) { throw "Camera source update failed ($($child.ExitCode))." }
    exit 0
}

# Update only an existing Fenn registration. No device manager, ACL or security changes.
$registry = [Microsoft.Win32.RegistryKey]::OpenBaseKey([Microsoft.Win32.RegistryHive]::LocalMachine, [Microsoft.Win32.RegistryView]::Registry64)
try {
    $key = $registry.OpenSubKey('SOFTWARE\Classes\CLSID\{7B89B92E-FE71-42D0-8A41-E137D06EA184}\InprocServer32', $true)
    if (-not $key) { throw 'Install Fenn Virtual Camera before updating its source.' }
    try {
        $directory = Join-Path $env:ProgramFiles 'Fenn/Virtual Camera'
        $previous = [string]$key.GetValue('')
        if (-not $previous -or -not (Test-Path -LiteralPath $previous) -or
            -not [string]::Equals([IO.Path]::GetDirectoryName($previous), [IO.Path]::GetFullPath($directory), [StringComparison]::OrdinalIgnoreCase)) {
            throw 'The current camera source is outside the expected Fenn installation.'
        }
        $hash = (Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash.Substring(0,12)
        $destination = Join-Path $directory "VirtualCameraMediaSource-$hash.dll"
        Copy-Item -LiteralPath $dll -Destination $destination -Force
        $key.SetValue('', $destination, [Microsoft.Win32.RegistryValueKind]::String)
        try {
            # The camera service caches the loaded COM class. Reload the updated DLL.
            $service = Get-Service -Name FrameServer -ErrorAction SilentlyContinue
            if ($service -and $service.Status -eq 'Running') { Restart-Service -Name FrameServer -ErrorAction Stop }
        } catch {
            $key.SetValue('', $previous, [Microsoft.Win32.RegistryValueKind]::String)
            throw
        }
        Write-Host 'Updated the installed Fenn camera source.'
    } finally { $key.Dispose() }
} finally { $registry.Dispose() }
