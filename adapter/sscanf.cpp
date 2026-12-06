// sscanf() for the compiler, without newlib's FILE machinery: newlib's
// reads the string through ungetc() and fflush(), which bring its file I/O
// (_read, _write, _lseek, _close) a module cannot import. The compiler's
// formats are few: literal text and blanks, %d %i %u %x (with h/hh/l), %f,
// %s and %[...] with a width, %c, %n, and * to skip one. Numbers go through
// newlib's strtol()/strtoul()/strtod(), as its scanf does, so %d stops at
// INT32_MAX the same way.
#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// One %[...] set: true for the characters it matches. *f is past its ']'.
static bool inSet(const char **f, unsigned char c)
{
    const char *p = *f;
    bool negate = false;
    if (*p == '^')
    {
        negate = true;
        p++;
    }
    bool found = false;
    bool first = true;
    while (*p && (*p != ']' || first))
    {
        if (p[1] == '-' && p[2] && p[2] != ']')
        {
            if (c >= (unsigned char)p[0] && c <= (unsigned char)p[2])
                found = true;
            p += 3;
        }
        else
        {
            if (c == (unsigned char)*p)
                found = true;
            p++;
        }
        first = false;
    }
    (void)f;
    return negate ? !found : found;
}

static const char *setEnd(const char *p)
{
    if (*p == '^')
        p++;
    if (*p == ']')
        p++;
    while (*p && *p != ']')
        p++;
    return *p ? p + 1 : p;
}

extern "C" int vsscanf(const char *in, const char *f, va_list args)
{
    const char *start = in;
    int assigned = 0;
    while (*f)
    {
        if (isspace((unsigned char)*f))
        {
            while (isspace((unsigned char)*f))
                f++;
            while (isspace((unsigned char)*in))
                in++;
            continue;
        }
        if (*f != '%' || f[1] == '%')
        {
            if (*f == '%')
                f++;
            if (*in != *f)
                return assigned > 0 || *in ? assigned : -1;
            in++;
            f++;
            continue;
        }
        f++;
        bool skip = false;
        if (*f == '*')
        {
            skip = true;
            f++;
        }
        int width = 0;
        while (isdigit((unsigned char)*f))
            width = width * 10 + (*f++ - '0');
        int size = 0; // -2 hh, -1 h, 0, 1 l
        if (*f == 'h')
        {
            size = -1;
            f++;
            if (*f == 'h')
            {
                size = -2;
                f++;
            }
        }
        else if (*f == 'l')
        {
            size = 1;
            f++;
        }
        char conv = *f++;
        if (conv == 'n')
        {
            if (!skip)
                *va_arg(args, int *) = (int)(in - start);
            continue;
        }
        if (conv != 'c' && conv != '[')
            while (isspace((unsigned char)*in))
                in++;
        if (*in == 0)
            return assigned > 0 ? assigned : -1;
        switch (conv)
        {
        case 'd':
        case 'i':
        case 'u':
        case 'x':
        case 'X':
        {
            char *end;
            int base = conv == 'd' || conv == 'u' ? 10 : conv == 'i' ? 0 : 16;
            unsigned long long v = conv == 'd' || conv == 'i' ? (unsigned long long)(long long)strtol(in, &end, base)
                                                              : (unsigned long long)strtoul(in, &end, base);
            if (end == in)
                return assigned;
            in = end;
            if (skip)
                break;
            if (size == -2)
                *va_arg(args, unsigned char *) = (unsigned char)v;
            else if (size == -1)
                *va_arg(args, unsigned short *) = (unsigned short)v;
            else if (size == 1)
                *va_arg(args, unsigned long *) = (unsigned long)v;
            else
                *va_arg(args, unsigned int *) = (unsigned int)v;
            assigned++;
            break;
        }
        case 'f':
        case 'e':
        case 'g':
        {
            char *end;
            double v = strtod(in, &end);
            if (end == in)
                return assigned;
            in = end;
            if (skip)
                break;
            if (size == 1)
                *va_arg(args, double *) = v;
            else
                *va_arg(args, float *) = (float)v;
            assigned++;
            break;
        }
        case 's':
        case '[':
        case 'c':
        {
            const char *set = f;
            if (conv == '[')
                f = setEnd(f);
            char *out = skip ? NULL : va_arg(args, char *);
            int limit = width > 0 ? width : conv == 'c' ? 1 : 0x7fffffff;
            int n = 0;
            while (*in && n < limit)
            {
                unsigned char c = (unsigned char)*in;
                if (conv == 's' && isspace(c))
                    break;
                if (conv == '[')
                {
                    const char *p = set;
                    if (!inSet(&p, c))
                        break;
                }
                if (out != NULL)
                    out[n] = (char)c;
                n++;
                in++;
            }
            if (n == 0)
                return assigned;
            if (out != NULL)
            {
                if (conv != 'c')
                    out[n] = 0;
                assigned++;
            }
            break;
        }
        default:
            return assigned;
        }
    }
    return assigned;
}

extern "C" int sscanf(const char *in, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int n = vsscanf(in, format, args);
    va_end(args);
    return n;
}
