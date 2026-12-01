# Loads optional gitignored local server/NAS configuration (tools/nas_local.psd1).
# Keeps private IPs, usernames, and server paths out of the public repository.

function LoadNasConfig {
    $path = Join-Path $PSScriptRoot 'nas_local.psd1'
    if (-not (Test-Path $path)) {
        return @{}
    }
    $data = Import-PowerShellDataFile -Path $path
    if ($null -eq $data) { return @{} }
    return $data
}

function ValueOrConfig([string]$paramVal, [hashtable]$config, [string]$key, [string]$default = '') {
    if ($paramVal -ne '') { return $paramVal }
    if ($config.ContainsKey($key) -and $null -ne $config[$key] -and [string]$config[$key] -ne '') {
        return [string]$config[$key]
    }
    return $default
}

function IntOrConfig([int]$paramVal, [hashtable]$config, [string]$key, [int]$default) {
    if ($paramVal -gt 0) { return $paramVal }
    if ($config.ContainsKey($key) -and $null -ne $config[$key] -and [int]$config[$key] -gt 0) {
        return [int]$config[$key]
    }
    return $default
}
