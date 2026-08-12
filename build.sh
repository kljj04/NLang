#!/bin/bash
# build.sh
# N Bootstrap Project
# Copyright(C) 2026 NLang Developer kljj04

CYAN="\033[36m"
GREEN="\033[32m"
RED="\033[31m"
YELLOW="\033[33m"
RESET="\033[0m"

PROJECT_ROOT="$(cd "$(dirname "$0")" && pwd)"
cd "$PROJECT_ROOT" || exit 1

Cleanup()
{
    local status=$?
    if [ $status -ne 0 ] && [ $status -ne 130 ]; then
        echo -e "${RED}[-] Process terminated with exit code $status.${RESET}"
    fi
}
trap Cleanup EXIT INT TERM

printf "\n"
echo -e "${YELLOW}N Bootstrap Builder v0.1.0${RESET}"

if ! command -v nlang >/dev/null 2>&1 && [ ! -x "$PROJECT_ROOT/../NLang/NLang/interpreter/nlang" ]; then
    echo -e "${RED}[-] nlang command not found.${RESET}"
    exit 1
fi

echo -e "${CYAN}[*] Building bootstrap source...${RESET}"
make build

if [ $? -ne 0 ]; then
    echo -e "${RED}    [-] Build failed.${RESET}"
    exit 1
fi

echo -e "${GREEN}[+] Build successful.${RESET}"
echo -e "${CYAN}━━━[Build Complete]━━━${RESET}\n"
