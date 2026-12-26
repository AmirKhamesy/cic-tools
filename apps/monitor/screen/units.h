/* the units the owner picked. The reader and the logs always have psi and C, only what is shown changes */

static char *add_clock(char *to, int s) /* 2:05 */
{
    to = add_number(to, s / 60, 0);
    *to++ = ':'; *to++ = (char)('0' + s % 60 / 10); *to++ = (char)('0' + s % 10); *to = 0;
    return to;
}

static int starts(const char *s, const char *with) { while (*with) if (*s++ != *with++) return 0; return 1; }

static const char *next_word(const char *s) { while (*s && *s != ' ' && *s != '\n') ++s; return *s == ' ' ? s + 1 : s; }

#define values as_read
#include "../values.h"
#undef values

static struct value values[sizeof as_read / sizeof *as_read]; /* the same list in the owner's units */
static int in_bar, in_f;

enum { AS_IT_IS, TO_BAR, TO_FINE_BAR, TO_F }; /* fine: with one more decimal than the psi had */
static unsigned char change[VALUES];

static int change_for(const char *unit, int high)
{
    if (in_bar && same(unit, "psi")) return high < 500 ? TO_FINE_BAR : TO_BAR; /* the fuel rail has enough digits */
    return in_f && same(unit, "C") ? TO_F : AS_IT_IS;
}

static int rounded(int x, int by) { return (x < 0 ? x - by / 2 : x + by / 2) / by; }

static int in_unit(int how, int x)
{
    if (how == TO_F) return rounded(x * 9, 5) + 32;
    return how ? rounded(x * 1412, how == TO_BAR ? 20480 : 2048) : x; /* 1 psi is 0.0689 bar */
}

static const char *unit_in(int how, const char *unit) { return how == TO_F ? "F" : how ? "bar" : unit; }

static int scale_step(int range)
{
    static const int steps[] = {1, 2, 5, 10, 20, 25, 50, 100, 200, 250, 500, 1000};
    int i;
    for (i = 0; i < 11 && range / steps[i] > 5; ++i) ;
    return steps[i];
}

static void use_units(void)
{
    int i, how, step;
    for (i = 0; i < VALUES; ++i) {
        struct value *v = &values[i];
        *v = as_read[i];
        how = change[i] = change_for(v->unit, v->high);
        if (!how) continue;
        v->unit = unit_in(how, v->unit);
        v->decimals += how == TO_FINE_BAR;
        v->low = in_unit(how, v->low);
        v->high = in_unit(how, v->high);
        step = scale_step(v->high - v->low); /* the bar goes on to the next round number */
        v->low -= (v->low % step + step) % step;
        v->high += (step - v->high % step) % step;
        if (v->warn_side) v->warn = in_unit(how, v->warn);
        v->least = in_unit(how, v->least);
        v->most = in_unit(how, v->most);
    }
}
