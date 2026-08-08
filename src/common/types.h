// types.h
// NLang Project
// Copyright (C) 2026 NLang Developer kljj04

#pragma once

#include <stddef.h>
#include <stdint.h>
#include <uchar.h>

typedef uint8_t     UINT8;
typedef uint16_t    UINT16;
typedef uint32_t    UINT32;
typedef uint64_t    UINT64;
typedef __uint128_t UINT128;
typedef uintptr_t   UINTN;
typedef uint8_t     BOOLEAN;
typedef int8_t      INT8;
typedef int16_t     INT16;
typedef int32_t     INT32;
typedef int64_t     INT64;
typedef __int128    INT128;
typedef char        CHAR8;
typedef char16_t    CHAR16;
typedef uint16_t    FLOAT16;
typedef float       FLOAT32;
typedef double      FLOAT64;
typedef __float128  FLOAT128;
typedef void        VOID;

#define PACKED __attribute__((packed))
#define STATIC static
#define CONST const
#define EXTERN extern
#define TRUE ((BOOLEAN)1)
#define FALSE ((BOOLEAN)0)
#define ASM __asm__ volatile
