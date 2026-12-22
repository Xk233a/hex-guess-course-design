#ifndef HEXGUESS_CLASSIC_HOOK_H
#define HEXGUESS_CLASSIC_HOOK_H

/* Force-included when building base.o. Import stdio declarations before
 * routing the two calls from base.c to the console adapter. */
#include <stdio.h>
int hexguess_base_printf(const char *format, ...);
int hexguess_base_scanf(const char *format, ...);
#define printf hexguess_base_printf
#define scanf hexguess_base_scanf

#endif
