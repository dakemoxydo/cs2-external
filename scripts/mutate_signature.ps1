# mutate_signature.ps1
# Post-build signature mutation: writes 256 random bytes into the .mutate section
# and patches the PE TimeDateStamp so every build has a unique hash.
# Usage: powershell -File mutate_signature.ps1 -ExePath "path\to\cs2overlay.exe"

param([string]$ExePath)

$ErrorActionPreference = 'Stop'

if (-not $ExePath -or -not (Test-Path -LiteralPath $ExePath -PathType Leaf)) {
    Write-Host "[MUTATE] ERROR: .exe not found: $ExePath"
    exit 1
}

$bytes  = [System.IO.File]::ReadAllBytes($ExePath)
$rng    = [System.Security.Cryptography.RandomNumberGenerator]::Create()

# Basic PE sanity: we need at least the DOS header + e_lfanew field, and the
# PE signature must be reachable within the file. Reading e_lfanew from a file
# shorter than 0x40 bytes throws; validate explicitly instead.
if ($bytes.Length -lt 0x40) {
    Write-Host "[MUTATE] ERROR: file too small to be a PE image ($($bytes.Length) bytes)"
    exit 1
}

# ── 1. Patch TimeDateStamp in COFF header ──────────────────────────────────
# PE header: 'MZ' at 0, e_lfanew at 0x3C (int32 LE)
$e_lfanew = [BitConverter]::ToInt32($bytes, 0x3C)
if ($e_lfanew -lt 0 -or ($e_lfanew + 4 + 20) -gt $bytes.Length) {
    Write-Host "[MUTATE] ERROR: e_lfanew out of bounds: $e_lfanew"
    exit 1
}
# COFF header TimeDateStamp is at e_lfanew + 4 + 4 = e_lfanew + 8
$coffTimestampOffset = $e_lfanew + 8
$randTs = [byte[]]::new(4)
$rng.GetBytes($randTs)
[Array]::Copy($randTs, 0, $bytes, $coffTimestampOffset, 4)

# ── 2. Find .mutate section and fill with random bytes ────────────────────
# Section table starts at: e_lfanew + 4 (sig) + 20 (COFF header) + SizeOfOptionalHeader
# NumberOfSections and SizeOfOptionalHeader are UInt16 fields; ToInt16 is
# signed and would wrap for large values.
$sizeOfOptHeader   = [BitConverter]::ToUInt16($bytes, $e_lfanew + 4 + 16)
$numberOfSections  = [BitConverter]::ToUInt16($bytes, $e_lfanew + 4 + 2)
$sectionTableOffset = $e_lfanew + 4 + 20 + $sizeOfOptHeader
if ($sectionTableOffset + $numberOfSections * 40 -gt $bytes.Length) {
    Write-Host "[MUTATE] ERROR: section table exceeds file bounds"
    exit 1
}

$targetName = [System.Text.Encoding]::ASCII.GetBytes(".mutate")
$foundMutateSection = $false

for ($i = 0; $i -lt $numberOfSections; $i++) {
    $sOff  = $sectionTableOffset + $i * 40
    $sName = $bytes[$sOff..($sOff+7)]

    # Compare the full 8-byte name field so ".mutate2" does not false-positive.
    $match = $targetName.Length -eq 7
    if ($match) {
        for ($c = 0; $c -lt $targetName.Length; $c++) {
            if ($sName[$c] -ne $targetName[$c]) { $match = $false; break }
        }
        if ($sName[7] -ne 0) { $match = $false }
    }
    if (-not $match) { continue }

    $rawOffset = [BitConverter]::ToInt32($bytes, $sOff + 20)
    $rawSize   = [BitConverter]::ToInt32($bytes, $sOff + 16)

    if ($rawOffset -gt 0 -and $rawSize -gt 0 -and
        ($rawOffset + $rawSize) -le $bytes.Length) {
        $randData = [byte[]]::new($rawSize)
        $rng.GetBytes($randData)
        [Array]::Copy($randData, 0, $bytes, $rawOffset, $rawSize)
        $foundMutateSection = $true
        Write-Host "[MUTATE] Filled .mutate section ($rawSize bytes) at offset 0x$($rawOffset.ToString('X'))"
    }
    break
}

# ── 3. No .mutate section? Append seed to PE overlay once ──────────────────
# (Bytes appended past the last section — ignored by loader, changes the hash.)
# Only append when the section is missing; appending on every run would grow
# the file by 256 bytes per invocation.
if (-not $foundMutateSection) {
    $seed = [byte[]]::new(256)
    $rng.GetBytes($seed)
    $bytes = $bytes + $seed
    Write-Host "[MUTATE] Appended a 256-byte random seed to the PE overlay"
}

# ── 4. Write result ───────────────────────────────────────────────────────
[System.IO.File]::WriteAllBytes($ExePath, $bytes)
$sha256 = [System.Security.Cryptography.SHA256]::Create()
try {
    $hash = [BitConverter]::ToString($sha256.ComputeHash($bytes)).Replace('-', '')
    Write-Host "[MUTATE] Done! New SHA256: $hash"
} finally {
    $sha256.Dispose()
}
