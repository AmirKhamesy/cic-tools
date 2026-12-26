/* the warm up deck: on the screen instead of the owner's own until the oil is warm. Coolant, oil and gearbox go from red to green, */
/* their bars are full once they are warm. Under them are the trims, green while they are normal, or the misfires of each cylinder */
/* Oil of this engine is at 100 to 113 when hot. When it gets to 90 the coolant is at 90 to 95 and the gearbox at 70 to 75 (own logs) */

#define COLD_OIL 80 /* under this the monitor opens with this deck */
#define WARM_OIL 90 /* and from here on it shows the other one */
#define TRIM_FINE 100 /* 10 % either way */
#define TRIM_BAD 200
#define MANY_MISFIRES 10
#define TEMPERATURES 3 /* the first places */
#define RED_COLD 0xe5484du
#define AMBER 0xf0a030u
#define GREEN 0x35b35au
#define SHADES_TO_WARM 12

static const struct { const char *key; short full; } temperatures[TEMPERATURES] = {{"coolant", 85}, {"oil", WARM_OIL}, {"gearbox", 70}};
static const char *const under_them[][PLACES - TEMPERATURES] = {{"afr", "stft", "ltft"}, {"misfire1", "misfire2", "misfire3", "misfire4", "misfire5", "misfire6"}};

static struct deck { int layout, shown[PLACES], plain[PLACES], second[PLACES], with_max[PLACES]; } other; /* the one that is not on the screen */

static void swap_decks(void)
{
    struct deck was;
    int i;
    was.layout = layout; layout = other.layout; other.layout = was.layout;
#define SWAP(what) was.what[i] = what[i]; what[i] = other.what[i]; other.what[i] = was.what[i]
    for (i = 0; i < PLACES; ++i) { SWAP(shown); SWAP(plain); SWAP(second); SWAP(with_max); }
#undef SWAP
    warming = !warming;
}

static void start_warming(void)
{
    int i, misfires = warm_up == WARM_MISFIRES;
    memset(&other, 0, sizeof other);
    other.layout = LAYOUTS + misfires;
    for (i = 0; i < PLACES; ++i) {
        const char *key = i < TEMPERATURES ? temperatures[i].key : under_them[misfires][i - TEMPERATURES];
        struct value *v = &warm_values[i];
        other.second[i] = -1;
        if (!key) continue;
        other.shown[i] = find_value(key);
        *v = values[other.shown[i]];
        if (i < TEMPERATURES) { v->low = in_unit(change[other.shown[i]], 0); v->high = in_unit(change[other.shown[i]], temperatures[i].full); }
        else if (misfires) { v->low = -1; v->high = 0; } /* always a full bar, its colour says it */
    }
    swap_decks();
}

/* after another choice in the settings */
static void renew_warming(void)
{
    if (!warming) return;
    swap_decks();
    if (warm_up) start_warming();
}

/* the colour of a bar */
static unsigned tint(int i)
{
    int n = readings[shown[i]].now, step;
    if (!warming) return BLUE;
    if (i >= TEMPERATURES && warm_up == WARM_MISFIRES) return !n ? GREEN : n < MANY_MISFIRES ? AMBER : RED_COLD;
    if (i == TEMPERATURES) return BLUE; /* there is no good or bad air fuel ratio, it depends on the pedal */
    if (i > TEMPERATURES) { if (n < 0) n = -n; return n <= TRIM_FINE ? GREEN : n <= TRIM_BAD ? AMBER : RED_COLD; }
    step = (n - warm_values[i].low) * SHADES_TO_WARM / (warm_values[i].high - warm_values[i].low);
    if (step >= SHADES_TO_WARM) return GREEN;
    if (step > SHADES_TO_WARM * 2 / 3) return mix(AMBER, GREEN, step - SHADES_TO_WARM * 2 / 3, SHADES_TO_WARM / 3);
    return step > SHADES_TO_WARM / 3 ? mix(RED_COLD, AMBER, step - SHADES_TO_WARM / 3, SHADES_TO_WARM / 3) : RED_COLD;
}

enum { SAME_DECK, DECIDED, OTHER_DECK };

/* picks the deck, once each time the monitor is opened */
static int check_warm(void)
{
    static int oil = -1;
    if (oil < 0) oil = find_value("oil");
    if (!warm_up || warm_decided || readings[oil].state == NOT_YET) return SAME_DECK;
    if (here(oil) && !warming && readings[oil].now < in_unit(change[oil], COLD_OIL)) { start_warming(); return OTHER_DECK; }
    if (here(oil) && warming && readings[oil].now < in_unit(change[oil], WARM_OIL)) return SAME_DECK;
    warm_decided = 1;
    if (!warming) return DECIDED;
    swap_decks();
    if (here(oil)) { add(said, "Warmed up"); said_at = ms(); }
    return OTHER_DECK;
}

/* the owner wants to change the own deck */
static void leave_warming(void)
{
    warm_decided = 1;
    if (warming) swap_decks();
}
