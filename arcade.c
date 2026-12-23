/* Offline challenges. The daily puzzle uses its own integer sequence, leaving
   the seeded generator for ordinary rounds untouched. */
#include <stdio.h>
#include <string.h>
#include "game.h"

static int days_in_month(int year, int month)
{
    static const int length[] = { 0,31,28,31,30,31,30,31,31,30,31,30,31 };
    return length[month] + (month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
}

int daily_valid(int day)
{
    int year = day / 10000, month = day / 100 % 100, d = day % 100;
    return year >= 1 && year <= 9999 && month >= 1 && month <= 12 &&
           d >= 1 && d <= days_in_month(year, month);
}

int daily_today(void)
{
    time_t now = time(NULL);
    struct tm *local = localtime(&now);
    if (!local) { return 0; }
    return (local->tm_year + 1900) * 10000 + (local->tm_mon + 1) * 100 + local->tm_mday;
}

/* Subtract a calendar day, not 86400 seconds, even across a clock change. */
static int yesterday(int day)
{
    int year = day / 10000, month = day / 100 % 100;
    if (day % 100 > 1) { return day - 1; }
    if (!--month) { month = 12; year--; }
    return year * 10000 + month * 100 + days_in_month(year, month);
}

void daily_secret(int day, char secret[4])
{
    uint32_t state = (uint32_t)day;
    char pool[17];
    int i;
    memcpy(pool, HEX_POOL, sizeof(pool));
    for (i = 0; i < 3; ++i) {
        int pick;
        state = state * 1664525u + 1013904223u;
        pick = (int)((state >> 8) % (16u - (unsigned)i));
        secret[i] = pool[pick];
        pool[pick] = pool[15 - i];
    }
    secret[3] = '\0';
}

int daily_streak(const Profile *p, int day)
{
    if (!daily_valid(day)) { return 0; }
    return p->daily_date == day || p->daily_date == yesterday(day) ? p->daily_streak : 0;
}

/* A completed first attempt (win or loss) counts as attendance. Neither
   practice nor moving the system clock backwards replaces a recorded score. */
int daily_finish(Profile *p, int day, const RoundResult *result, int *achievements)
{
    *achievements = 0;
    if (!daily_valid(day) || day <= p->daily_date || result->abandoned || result->restart_requested ||
        (!result->won && result->attempts_used != result->max_attempts)) { return 0; }
    p->daily_streak = daily_streak(p, day) + 1;
    p->daily_date = day;
    p->daily_score = result->score;
    p->daily_won = result->won;
    *achievements = apply_round_to_profile(p, result, 0);
    return 1;
}

int sprint_remaining(const Sprint *s, uint64_t now)
{
    return now >= s->deadline ? 0 : (int)((s->deadline - now + 999u) / 1000u);
}

int sprint_round(Sprint *s, const RoundResult *r)
{
    int bonus = 0;
    if (r->abandoned || r->restart_requested) { return 0; }
    s->rounds++;
    s->attempts += r->attempts_used;
    s->hints += r->hints_used;
    s->duplicates += r->duplicates;
    if (r->won) {
        s->wins++;
        s->chain++;
        if (s->longest < s->chain) { s->longest = s->chain; }
        bonus = s->chain > 6 ? 50 : (s->chain - 1) * 10;
        s->bonus += bonus;
        s->score += r->score + bonus;
    } else { s->chain = 0; }
    return bonus;
}

int sprint_finish(Profile *p, const Sprint *s)
{
    ScoreEntry entry = { 0 };
    if (!s->rounds) { return 0; }
    if (s->score > p->sprint_best) { p->sprint_best = s->score; }
    if (s->longest > p->best_chain) { p->best_chain = s->longest; }
    if (!p->slot) { return 0; }
    profile_save(p);
    if (!s->score) { return 0; }
    strcpy(entry.name, p->name);
    strcpy(entry.mode, "限时60秒");
    entry.score = s->score;
    entry.attempts = s->attempts;
    entry.hints = s->hints;
    entry.duplicates = s->duplicates;
    entry.seconds = SPRINT_SECONDS;
    return leaderboard_add(&entry);
}

const char *lesson_instruction(int step)
{
    switch (step) {
        case 0: return "输入 3BF，回车观察三种标记";
        case 1: return "o 错位  - 排除  + 正确  提示";
        case 2: return "首位 A，3 居中。输入 A3F";
        default: return "教学完成 · 提示扣 5 分，重复扣 3 分";
    }
}

int lesson_accepts(int step, const char *input)
{
    static const char *const moves[] = { "3BF", "HINT", "A3F" };
    return step >= 0 && step < 3 && string_equal_ignore_case(moves[step], input);
}

void route_add(Route *route, const RoundResult *result)
{
    route->attempts += result->attempts_used;
    route->hints += result->hints_used;
    route->duplicates += result->duplicates;
    route->seconds = result->seconds > 1000000000 - route->seconds ?
                     1000000000 : route->seconds + result->seconds;
    route->score += result->score;
}
