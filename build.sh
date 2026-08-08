#!/bin/bash
# --------------------
# build.sh
# NLang Project
# Copyright(C) 2026 NLang Developer kljj04

CYAN="\033[36m"
GREEN="\033[32m"
RED="\033[31m"
YELLOW="\033[33m"
RESET="\033[0m"


PROJECT_ROOT="$(cd "$(dirname "$0")" && pwd)"
cd "$PROJECT_ROOT" || exit 1

TARGET_DIR="$PROJECT_ROOT/NLang/interpreter"
TARGET="$TARGET_DIR/nlang"

Cleanup()
{
    local status=$?
    if [ $status -ne 0 ] && [ $status -ne 130 ]; then
        echo -e "${RED}[-] Process terminated with exit code $status.${RESET}"
    fi
}
trap Cleanup EXIT INT TERM

printf "\n"
echo -e "${YELLOW}NLang Builder v1.0.0${RESET}"

mkdir -p "$TARGET_DIR"

echo -e "${CYAN}[*] Compiling...${RESET}"
make

if [ $? -ne 0 ]; then
    echo -e "${RED}    [-] Build failed.${RESET}"
    exit 1
fi

if [ ! -f "$TARGET" ]; then
    echo -e "${RED}    [-] Executable binary not found: $TARGET${RESET}"
    exit 1
fi

if grep -q "alias nlang=" ~/.bashrc 2>/dev/null; then
    sed -i "s|^alias nlang=.*|alias nlang='$TARGET'|" ~/.bashrc
else
    echo "alias nlang='$TARGET'" >> ~/.bashrc
    echo -e "${GREEN}    [+] Registered 'nlang' alias to ~/.bashrc${RESET}"
fi

echo -e "${GREEN}[+] Build successful.${RESET}"
echo -e "${CYAN}━━━[Build Complete]━━━${RESET}\n"
