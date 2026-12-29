/*
 * File: string.h
 * Description: Declares the memory and string functions the kernel uses in place of a C library.
 *
 * Future features:
 *   - Converting text to numbers
 */

#ifndef MILESOS_STRING_H
#define MILESOS_STRING_H

#include <stdbool.h>
#include <stddef.h>

// GCC calls these four by itself, so they must exist under these names.
void *memcpy(void *restrict to, const void *restrict from, size_t size);
void *memmove(void *to, const void *from, size_t size); // the areas may overlap
void *memset(void *to, int value, size_t size);
int memcmp(const void *a, const void *b, size_t size);

size_t strlen(const char *s);
size_t strnlen(const char *s, size_t max);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t max);
char *strchr(const char *s, int c);

// Whether 'word' is one of the words in 'text', which are separated by spaces.
bool has_word(const char *text, const char *word);

/*
 * Copy as much as fits in 'size' bytes. The result always ends in a zero byte,
 * unless size is 0. Returns the length of 'from', so a return value of 'size'
 * or more means the text was cut short.
 */
size_t strlcpy(char *restrict to, const char *restrict from, size_t size);

#endif
