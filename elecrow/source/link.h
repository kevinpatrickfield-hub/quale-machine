/* One message is one line: the words, a *, and a check value made from every character before it. */
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
inline int check(const char *s, const char *end) { int c = 0; while (s < end) c ^= (unsigned char)*s++; return c; }
inline void seal(const char *s, char *to, size_t n) { snprintf(to, n, "%s*%02x\n", s, check(s, s + strlen(s))); }
inline bool unseal(char *s) { char *e = strrchr(s, '*'); if (!e || strlen(e) < 3 || check(s, e) != strtol(e + 1, nullptr, 16)) return false; *e = 0; return true; }
