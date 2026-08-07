// main.c
// NLang Project
// Copyright (C) 2026 NLang Developer kljj04

#include <stdio.h>
#include <stdlib.h>
#include <tokens.h>
#include <types.h>
#include <lexer.h>

INT32 NMain(INT32 **dd)
{
    UINT32 low, high;

    ASM("rdtsc" : "=a"(low), "=d"(high));

    UINT64 TSC = ((UINT64)high << 32) | low;

    printf("TSC Clock Cycle: %llu\n", (unsigned long long)TSC);

    exit(EXIT_SUCCESS);
}