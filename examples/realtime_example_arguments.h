#pragma once
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <string.h>

static inline int parse_positive_decimal(const char* text, uint64_t* value)
{
    if (!text || *text < '0' || *text > '9') return 0;
    errno = 0;
    char* end = NULL;
    const uintmax_t n = strtoumax(text, &end, 10);
    if (errno || *end || !n || n > UINT64_MAX) return 0;
    *value = (uint64_t)n;
    return 1;
}

static inline int parse_residence_argument(const char* text, uint32_t* value)
{
    static const char prefix[] = "--maximum-wire-residence-ms=";
    uint64_t n;
    if (strncmp(text, prefix, sizeof(prefix) - 1) ||
        !parse_positive_decimal(text + sizeof(prefix) - 1, &n) || n > UINT32_MAX)
        return 0;
    *value = (uint32_t)n;
    return 1;
}
