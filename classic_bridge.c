#include <ctype.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "classic_bridge.h"

extern void guessSingleNumber(void);
extern void guessHexNumber(void);

static const ClassicIO *active_io;
static void *active_context;
static jmp_buf round_cancel;

int hexguess_base_printf(const char *format, ...)
{
    va_list args;
    int result;
    va_start(args, format);
    if (active_io) {
        char message[256];
        result = vsnprintf(message, sizeof(message), format, args);
        if (result >= 0) {
            active_io->write(active_context, message);
        }
    } else {
        result = vprintf(format, args);
    }
    va_end(args);
    return result;
}

/* Bound the original %s conversion to its array and let EOF leave the game. */
int hexguess_base_scanf(const char *format, ...)
{
    int is_hex = strcmp(format, "%s") == 0;
    int result = 0;
    va_list args;
    va_start(args, format);
    if (active_io) {
        char token[4];
        if (active_io->read(active_context, is_hex, token)) {
            if (is_hex) {
                memcpy(va_arg(args, char *), token, sizeof(token));
            } else {
                *va_arg(args, int *) = token[0] - '0';
            }
            result = 1;
        }
    } else if (is_hex) {
        char *guess = va_arg(args, char *);
        for (;;) {
            int c;
            size_t length;
            result = scanf("%9s", guess);
            if (result != 1) { break; }
            c = getchar();
            if (c == EOF || isspace((unsigned char)c)) {
                if (c != EOF) { ungetc(c, stdin); }
                length = strlen(guess);
                if (length < 3) { memset(guess + length, 0, 4 - length); }
                break;
            }
            do { c = getchar(); } while (c != EOF && !isspace((unsigned char)c));
            puts("输入过长，请重新输入三位十六进制数。");
            if (c == EOF) { result = 0; break; }
        }
    } else {
        int *guess = va_arg(args, int *);
        for (;;) {
            int c;
            char token[80];
            result = scanf("%79s", token);
            if (result != 1) { break; }
            c = getchar();
            if (c != EOF) { ungetc(c, stdin); }
            if (token[0] >= '0' && token[0] <= '9' && !token[1] &&
                (c == EOF || isspace((unsigned char)c))) {
                *guess = token[0] - '0';
                break;
            }
            while ((c = getchar()) != EOF && c != '\n') { }
            puts("请输入 0 到 9 之间的单个数字。");
            if (c == EOF) { result = 0; break; }
        }
    }
    va_end(args);
    if (result != 1) {
        /* Neither base function owns resources when waiting for a guess. */
        longjmp(round_cancel, 1);
    }
    return result;
}

int classic_run(int hex_mode, const ClassicIO *io, void *context)
{
    active_io = io;
    active_context = context;
    if (setjmp(round_cancel)) {
        active_io = NULL;
        active_context = NULL;
        return 0;
    }
    if (hex_mode) {
        guessHexNumber();
    } else {
        guessSingleNumber();
    }
    active_io = NULL;
    active_context = NULL;
    return 1;
}
