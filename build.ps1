# build.ps1
# NLang Project
# Copyright(C) 2026 NLang Developer kljj04

$ESC = [char]27

$CYAN   = "$ESC[36m"
$GREEN  = "$ESC[32m"
$RED    = "$ESC[31m"
$YELLOW = "$ESC[33m"
$RESET  = "$ESC[0m"

$PROJECT_ROOT = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $PROJECT_ROOT

$TARGET_DIR = Join-Path $PROJECT_ROOT "NLang\interpreter"
$TARGET = Join-Path $TARGET_DIR "nlang.exe"

Write-Host ""
Write-Host "${YELLOW}NLang Builder v1.0.0${RESET}"

New-Item -ItemType Directory -Force -Path $TARGET_DIR | Out-Null

Write-Host "${CYAN}[*] Compiling...${RESET}"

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
    Write-Host "${RED}    [-] GNU Make not found.${RESET}"
    exit 1
}

& $MAKE

if ($LASTEXITCODE -ne 0)
{
    Write-Host "${RED}    [-] Build failed.${RESET}"
    exit 1
}

if (!(Test-Path $TARGET))
{
    Write-Host "${RED}    [-] Executable binary not found: $TARGET${RESET}"
    exit 1
}

$PROFILE_DIR = Split-Path -Parent $PROFILE

if (!(Test-Path $PROFILE_DIR))
{
    New-Item -ItemType Directory -Force -Path $PROFILE_DIR | Out-Null
}

if (!(Test-Path $PROFILE))
{
    New-Item -ItemType File -Force -Path $PROFILE | Out-Null
}

$PROFILE_CONTENT = Get-Content $PROFILE -Raw -ErrorAction SilentlyContinue

if ($PROFILE_CONTENT -notmatch "function nlang")
{
    Add-Content $PROFILE ""
    Add-Content $PROFILE "function nlang { & '$TARGET' @args }"

    Write-Host "${GREEN}    [+] Registered 'nlang' command to PowerShell profile${RESET}"
}

Write-Host "${GREEN}[+] Build successful.${RESET}"
Write-Host "${CYAN}━━━[Build Complete]━━━${RESET}"
Write-Host ""
