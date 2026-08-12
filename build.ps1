# build.ps1
# N Bootstrap Project
# Copyright(C) 2026 NLang Developer kljj04

$ESC = [char]27

$CYAN   = "$ESC[36m"
$GREEN  = "$ESC[32m"
$RED    = "$ESC[31m"
$YELLOW = "$ESC[33m"
$RESET  = "$ESC[0m"

$PROJECT_ROOT = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $PROJECT_ROOT

Write-Host ""
Write-Host "${YELLOW}N Bootstrap Builder v0.1.0${RESET}"

$FALLBACK_NLANG = Join-Path $PROJECT_ROOT "..\NLang\NLang\interpreter\nlang.exe"
if (!(Get-Command nlang -ErrorAction SilentlyContinue) -and !(Test-Path $FALLBACK_NLANG))
{
    Write-Host "${RED}[-] nlang command not found.${RESET}"
    exit 1
}

$MAKE = $null

if (Get-Command make -ErrorAction SilentlyContinue)
{
    $MAKE = "make"
}
elseif (Get-Command mingw32-make -ErrorAction SilentlyContinue)
{
    $MAKE = "mingw32-make"
}
else
{
    Write-Host "${RED}[-] GNU Make not found.${RESET}"
    exit 1
}

Write-Host "${CYAN}[*] Building bootstrap source...${RESET}"
& $MAKE build

if ($LASTEXITCODE -ne 0)
{
    Write-Host "${RED}    [-] Build failed.${RESET}"
    exit 1
}

Write-Host "${GREEN}[+] Build successful.${RESET}"
Write-Host "${CYAN}━━━[Build Complete]━━━${RESET}"
Write-Host ""
