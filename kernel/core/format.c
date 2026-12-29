/*
 * File: format.c
 * Description: Implements the text formatting declared in format.h.
 *
 * Future features:
 *   - Print a symbol name in place of an address
 *   - Print sizes in readable units such as MiB
 */

#include "format.h"

#include "string.h"

#include <stdbool.h>
#include <stdint.h>

#define MAX_DIGITS 20   // Number of digits of the largest 64-bit number in decimal

struct output {
    void (*put)(void *context, char c);
    void *context;
    int length;
};

// One % item from the pattern.
struct spec {
    bool left;     // Pad on the right instead of the left
    bool zeros;    // Pad with zeros instead of spaces
    int width;     // Pad to at least this many characters
    int precision; // Print at most this many, or -1 for no limit
    char size;     // 'l', 'z', or 0 for int
};

static void put(struct output *out, char c)
{
    out->put(out->context, c);
    out->length++;
}

static void put_repeated(struct output *out, char c, int count)
{
    for (; count > 0; count--) {
        put(out, c);
    }
}

// Print a prefix such as "-" or "0x", then the text, padded to the width.
static void put_padded(struct output *out, const struct spec *spec, const char *prefix,
                       const char *text, size_t length)
{
    int padding = spec->width - (int)strlen(prefix) - (int)length;

    if (!spec->left && !spec->zeros) {
        put_repeated(out, ' ', padding);
    }
    for (; *prefix; prefix++) {
        put(out, *prefix);
    }
    if (!spec->left && spec->zeros) {
        put_repeated(out, '0', padding);
    }
    for (size_t i = 0; i < length; i++) {
        put(out, text[i]);
    }
    if (spec->left) {
        put_repeated(out, ' ', padding);
    }
}

static void put_number(struct output *out, const struct spec *spec, const char *prefix,
                       uint64_t value, unsigned int base, bool capitals)
{
    const char *digits = capitals ? "0123456789ABCDEF" : "0123456789abcdef";
    char text[MAX_DIGITS];
    size_t start = MAX_DIGITS;

    do {
        text[--start] = digits[value % base];
        value /= base;
    } while (value);
    put_padded(out, spec, prefix, text + start, MAX_DIGITS - start);
}

static void put_string(struct output *out, struct spec *spec, const char *s)
{
    if (!s) {
        s = "(null)";
    }
    spec->zeros = false;
    put_padded(out, spec, "", s, spec->precision < 0 ? strlen(s) : strnlen(s, spec->precision));
}

static int read_number(const char **p)
{
    int value = 0;

    for (; **p >= '0' && **p <= '9'; (*p)++) {
        if (value < 10000) { // enough for any sensible pattern, and cannot overflow
            value = value * 10 + (**p - '0');
        }
    }
    return value;
}

// The caller's va_list, wrapped so that a pointer to it can be passed around.
struct arguments {
    va_list list;
};

// Read everything between the % and the letter that ends it.
static struct spec read_spec(const char **p, struct arguments *args)
{
    struct spec spec = {.precision = -1};

    for (;; (*p)++) {
        if (**p == '-') {
            spec.left = true;
        } else if (**p == '0') {
            spec.zeros = true;
        } else {
            break;
        }
    }
    if (**p == '*') {
        (*p)++;
        spec.width = va_arg(args->list, int);
        if (spec.width < 0) {
            spec.left = true;
            spec.width = spec.width == INT32_MIN ? 0 : -spec.width;
        }
    } else {
        spec.width = read_number(p);
    }
    if (**p == '.') {
        (*p)++;
        if (**p == '*') {
            (*p)++;
            spec.precision = va_arg(args->list, int);
        } else {
            spec.precision = read_number(p);
        }
    }
    // long and long long are both 64 bits here, so %l and %ll are the same.
    while (**p == 'l' || **p == 'z') {
        spec.size = **p;
        (*p)++;
    }
    return spec;
}

int format_to(void (*put_char)(void *context, char c), void *context, const char *pattern,
              va_list list)
{
    struct output out = {.put = put_char, .context = context};
    struct arguments args;
    const char *p = pattern;

    va_copy(args.list, list);
    while (*p) {
        const char *start = p;
        struct spec spec;

        if (*p != '%') {
            put(&out, *p++);
            continue;
        }
        p++;
        spec = read_spec(&p, &args);

        switch (*p) {
        case 'd':
        case 'i': {
            int64_t value = spec.size ? va_arg(args.list, int64_t) : va_arg(args.list, int);
            // Negating as unsigned also works for the lowest possible number.
            uint64_t size = value < 0 ? -(uint64_t)value : (uint64_t)value;

            put_number(&out, &spec, value < 0 ? "-" : "", size, 10, false);
            break;
        }
        case 'u':
        case 'x':
        case 'X': {
            uint64_t value =
                spec.size ? va_arg(args.list, uint64_t) : va_arg(args.list, unsigned int);

            put_number(&out, &spec, "", value, *p == 'u' ? 10 : 16, *p == 'X');
            break;
        }
        case 'p':
            spec = (struct spec){.zeros = true, .width = 18};
            put_number(&out, &spec, "0x", (uint64_t)va_arg(args.list, void *), 16, false);
            break;
        case 's':
            put_string(&out, &spec, va_arg(args.list, const char *));
            break;
        case 'c': {
            char c = (char)va_arg(args.list, int);

            spec.zeros = false;
            put_padded(&out, &spec, "", &c, 1);
            break;
        }
        case '%':
            put(&out, '%');
            break;
        default:
            /*
             * Not supported, so its argument has an unknown type and nothing
             * after it can be read safely. Print the rest as it is.
             */
            for (p = start; *p; p++) {
                put(&out, *p);
            }
            continue;
        }
        p++;
    }
    va_end(args.list);
    return out.length;
}

struct buffer {
    char *to;
    size_t size;
    size_t used;
};

static void put_in_buffer(void *context, char c)
{
    struct buffer *buffer = context;

    if (buffer->used + 1 < buffer->size) {
        buffer->to[buffer->used++] = c;
    }
}

int vsnprintf(char *to, size_t size, const char *pattern, va_list args)
{
    struct buffer buffer = {.to = to, .size = size};
    int length = format_to(put_in_buffer, &buffer, pattern, args);

    if (size > 0) {
        to[buffer.used] = '\0';
    }
    return length;
}

int snprintf(char *to, size_t size, const char *pattern, ...)
{
    va_list args;
    int length;

    va_start(args, pattern);
    length = vsnprintf(to, size, pattern, args);
    va_end(args);
    return length;
}
