# Laedt die optionale, von Git ignorierte lokale Server-/NAS-Konfiguration (werkzeuge\nas_lokal.psd1).
# So bleiben private IPs, Benutzernamen und Server-Pfade sauber ausserhalb des oeffentlichen Repositories.

function LadeNasKonfig {
    $pfad = Join-Path $PSScriptRoot 'nas_lokal.psd1'
    if (-not (Test-Path $pfad)) {
        return @{}
    }
    $daten = Import-PowerShellDataFile -Path $pfad
    if ($null -eq $daten) { return @{} }
    return $daten
}

function WertOderKonfig([string]$paramWert, [hashtable]$konfig, [string]$schluessel, [string]$standard = '') {
    if ($paramWert -ne '') { return $paramWert }
    if ($konfig.ContainsKey($schluessel) -and $null -ne $konfig[$schluessel] -and [string]$konfig[$schluessel] -ne '') {
        return [string]$konfig[$schluessel]
    }
    return $standard
}

function ZahlOderKonfig([int]$paramWert, [hashtable]$konfig, [string]$schluessel, [int]$standard) {
    if ($paramWert -gt 0) { return $paramWert }
    if ($konfig.ContainsKey($schluessel) -and $null -ne $konfig[$schluessel] -and [int]$konfig[$schluessel] -gt 0) {
        return [int]$konfig[$schluessel]
    }
    return $standard
}
