/*
 * File: string.c
 * Description: Implements the string functions declared in string.h.
 *
 * Future features:
 *   - Splitting text into words, for reading the kernel command line
 *   - Converting text to numbers
 */

#include "string.h"

size_t strlen(const char *s)
{
    size_t length = 0;

    while (s[length]) {
        length++;
    }
    return length;
}

size_t strnlen(const char *s, size_t max)
{
    size_t length = 0;

    while (length < max && s[length]) {
        length++;
    }
    return length;
}

int strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (unsigned char)*a - (unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t max)
{
    for (; max > 0; max--, a++, b++) {
        if (*a != *b || !*a) {
            return (unsigned char)*a - (unsigned char)*b;
        }
    }
    return 0;
}

char *strchr(const char *s, int c)
{
    for (;; s++) {
        if (*s == (char)c) {
            return (char *)s;
        }
        if (!*s) {
            return NULL;
        }
    }
}

size_t strlcpy(char *restrict to, const char *restrict from, size_t size)
{
    size_t length = strlen(from);

    if (size > 0) {
        size_t copied = length < size ? length : size - 1;

        memcpy(to, from, copied);
        to[copied] = '\0';
    }
    return length;
}

bool has_word(const char *text, const char *word)
{
    const size_t length = strlen(word);

    while (*text) {
        const char *end = strchr(text, ' ');
        const size_t found = end ? (size_t)(end - text) : strlen(text);

        if (found > 0 && found == length && memcmp(text, word, length) == 0) {
            return true;
        }
        text += end ? found + 1 : found;
    }
    return false;
}
