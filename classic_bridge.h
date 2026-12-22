#ifndef HEXGUESS_CLASSIC_BRIDGE_H
#define HEXGUESS_CLASSIC_BRIDGE_H

typedef struct {
    void (*write)(void *context, const char *message);
    int (*read)(void *context, int hex_mode, char guess[4]);
} ClassicIO;

int classic_run(int hex_mode, const ClassicIO *io, void *context);

#endif
