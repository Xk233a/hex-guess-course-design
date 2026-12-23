/* Timed line input for --plain. A blocking fgets would let an unanswered
   prompt run indefinitely. Do not start a second reader on stdin. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include <stdio.h>
#include "game.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "tui_terminal.h"
#else
#include <sys/select.h>
#include <unistd.h>
#endif

uint64_t sprint_clock(void)
{
#ifdef _WIN32
    return tc_now();
#else
    struct timespec time;
    clock_gettime(CLOCK_MONOTONIC, &time);
    return (uint64_t)time.tv_sec * 1000u + (uint64_t)time.tv_nsec / 1000000u;
#endif
}

void plain_prepare_input(void)
{
#ifdef _WIN32
    if (GetFileType(GetStdHandle(STD_INPUT_HANDLE)) != FILE_TYPE_PIPE) { return; }
#endif
    /* Readiness is checked on the OS handle. Keep later lines out of stdio. */
    setvbuf(stdin, NULL, _IONBF, 0);
}

/* 0 on EOF/timeout, -1 if line too long, 1 for an on-time line. */
int sprint_input(const Sprint *s, char out[LINE_LEN])
{
    int n = 0, overflow = 0, last = -1;
#ifdef _WIN32
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode, count;
    int console = GetConsoleMode(in, &mode) != 0;
    int pipe = GetFileType(in) == FILE_TYPE_PIPE;
#endif
#ifdef _WIN32
    if (!console)
#endif
    {
        printf("剩余 %d 秒 > ", sprint_remaining(s, sprint_clock()));
        fflush(stdout);
    }
    for (;;) {
        int ch;
        uint64_t now = sprint_clock();
        int remaining = sprint_remaining(s, now);
        if (!remaining) { return 0; }
#ifdef _WIN32
        if (console) {
            INPUT_RECORD record;
            if (last != remaining) {
                printf("\r[%02d 秒] > %.*s", remaining, n, out);
                fflush(stdout);
                last = remaining;
            }
            if (WaitForSingleObject(in, 50) == WAIT_TIMEOUT) { continue; }
            if (!ReadConsoleInputW(in, &record, 1, &count) || !count) { return 0; }
            if (record.EventType != KEY_EVENT || !record.Event.KeyEvent.bKeyDown) { continue; }
            ch = record.Event.KeyEvent.uChar.UnicodeChar;
            if (ch == '\b') {
                if (n) { n--; fputs("\b \b", stdout); fflush(stdout); }
                continue;
            }
            if (ch == 27) { puts(""); return 0; }
            if (ch == '\r') { ch = '\n'; }
            if (ch != '\n' && (ch < 32 || ch > 126)) { continue; }
            if (ch == '\n' || n < LINE_LEN - 1) { putchar(ch); fflush(stdout); }
        } else {
            if (pipe) {
                if (!PeekNamedPipe(in, NULL, 0, NULL, &count, NULL)) { return 0; }
                if (!count) { Sleep(10); continue; }
            }
            ch = getchar();
        }
#else
        fd_set read_set;
        struct timeval timeout = { 0, 100000 };
        int ready;
        (void)last;
        FD_ZERO(&read_set);
        FD_SET(STDIN_FILENO, &read_set);
        ready = select(STDIN_FILENO + 1, &read_set, NULL, NULL, &timeout);
        if (ready < 0) { return 0; }
        if (!ready) { continue; }
        ch = getchar();
#endif
        if (ch == EOF || sprint_clock() >= s->deadline) { return 0; }
        if (ch == '\n') { out[n] = 0; return overflow ? -1 : 1; }
        if (n < LINE_LEN - 1) { out[n++] = (char)ch; }
        else { overflow = 1; }
    }
}
