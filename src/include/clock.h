#ifndef OSMIUM_CLOCK_H
#define OSMIUM_CLOCK_H

typedef struct {
    int year, month, day;
    int hour, min, sec;
} clock_time_t;

/* Fills `t` with the current wall-clock time. Returns 1 if real time is
 * available (bare metal RTC / host clock), 0 otherwise. Implemented by the
 * platform layer. */
int clock_now(clock_time_t *t);

#endif /* OSMIUM_CLOCK_H */
