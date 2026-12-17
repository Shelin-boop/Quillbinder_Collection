#!/usr/bin/env bash
# The Windows runner's screen is 1024 x 768, smaller than the windows of many checks and system test cases (1400 x 950):
# an attempt at 1920 x 1080 (ChangeDisplaySettings, works on the runners); the line says what the screen is afterwards.
# Used by packaging/windows/win-tests.sh (the suites) and packaging/windows/win-run-crashsafe.sh (the system test).
#
#   packaging/windows/win-screen.sh
set -u
ps1=$(mktemp --suffix=.ps1)
trap 'rm -f "$ps1"' EXIT
cat > "$ps1" <<'PS'
Add-Type -TypeDefinition @'
using System; using System.Runtime.InteropServices;
public static class D {
  [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
  public struct DEVMODE {
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string dmDeviceName;
    public short dmSpecVersion, dmDriverVersion, dmSize, dmDriverExtra; public int dmFields;
    public int dmPositionX, dmPositionY, dmDisplayOrientation, dmDisplayFixedOutput;
    public short dmColor, dmDuplex, dmYResolution, dmTTOption, dmCollate;
    [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 32)] public string dmFormName;
    public short dmLogPixels; public int dmBitsPerPel, dmPelsWidth, dmPelsHeight, dmDisplayFlags, dmDisplayFrequency;
    public int dmICMMethod, dmICMIntent, dmMediaType, dmDitherType, dmReserved1, dmReserved2, dmPanningWidth, dmPanningHeight;
  }
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern bool EnumDisplaySettings(string d, int m, ref DEVMODE dm);
  [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int ChangeDisplaySettings(ref DEVMODE dm, int f);
}
'@
$dm = New-Object D+DEVMODE
$dm.dmSize = [System.Runtime.InteropServices.Marshal]::SizeOf($dm)
[void][D]::EnumDisplaySettings($null, -1, [ref]$dm)
$before = "$($dm.dmPelsWidth) x $($dm.dmPelsHeight)"
$dm.dmPelsWidth = 1920; $dm.dmPelsHeight = 1080; $dm.dmFields = 0x180000
$rc = [D]::ChangeDisplaySettings([ref]$dm, 0)
[void][D]::EnumDisplaySettings($null, -1, [ref]$dm)
"screen: $before -> $($dm.dmPelsWidth) x $($dm.dmPelsHeight) (ChangeDisplaySettings $rc)"
PS
powershell -NoProfile -ExecutionPolicy Bypass -File "$(cygpath -w "$ps1")" 2>&1 | tr -d '\r' | tail -3
