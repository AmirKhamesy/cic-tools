/* clears the codes of the wanted modules: read, save, make sure the car is off, clear once, read again */
/* nothing is sent when there is any doubt, and a clear is never sent a second time */
#define LEAST_VOLTS 22000 /* 11.5 V, one is 1/4000 V over 6 V */
#define STANDING 128 /* 1 km/h */

static char kept[BACKUP_BYTES]; /* the backup as it should be on the disk */
static int nkept;
static struct fault before[MAX_FAULTS];

static void keep(const char *s, int n)
{
    while (n-- && nkept < BACKUP_BYTES) kept[nkept++] = *s++;
}

/* the last answer as it came, its codes with their texts above it */
static void keep_answer(byte module, int n)
{
    static const char *const states[] = { "active", "stored", "pending" };
    int i = module_at(module);
    const char *name = i < MODULES ? modules[i].name : "Module", *text;
    char pair[7];

    keep(name, length(name));
    hex(pair, &module, 1);
    keep(" (", 2); keep(pair, 2); keep(")\n", 2);
    for (i = 0; i < nfound; ++i) {
        hex(pair, found[i].code, 3);
        keep(pair, 6); keep(" ", 1);
        text = states[rank(&found[i])];
        keep(text, length(text));
        text = found[i].line ? field(found[i].line, 3) : "";
        if (!ends(*text)) keep(", ", 2);
        keep(text, length(text));
        keep("\n", 1);
    }
    keep("raw", 3);
    for (i = 0; i < n; ++i) { hex(pair, answer + i, 1); keep(" ", 1); keep(pair, 2); }
    keep("\n\n", 2);
}

/* 1 when the file on the disk is just what it should be */
static int is_saved(const char *path)
{
    static char back[4096];
    int f = open(path, 0), at = 0, n, i;

    if (f < 0) return 0;
    while ((n = read(f, back, sizeof back)) > 0) {
        for (i = 0; i < n && at < nkept && back[i] == kept[at]; ++i) ++at;
        if (i < n) break;
    }
    close(f);
    return !n && at == nkept;
}

static int save(const char *path, byte module, int n)
{
    int from = nkept, f, ok;

    keep_answer(module, n);
    if (nkept == BACKUP_BYTES) return 0;
    if (!from && (f = open(path, 0)) >= 0) { close(f); return 0; } /* an older one stays as it is */
    if ((f = open(path, ADD_TO, 0644)) < 0) return 0;
    ok = write(f, kept + from, nkept - from) == nkept - from;
    if (fsync(f)) ok = 0;
    if (close(f)) ok = 0;
    ok = ok && is_saved(path);
    if (!ok && !from) unlink(path); /* nothing was cleared with it */
    return ok;
}

/* two bytes from the engine, -1 when it does not say */
static int number(byte tester, const struct question *q)
{
    int r = line < 0 ? -1 : ask(tester, ENGINE, q, FAULT_WAIT);
    return r == 5 && answer[0] == 0x62 ? answer[3] << 8 | answer[4] : -1;
}

/* 0 = safe to clear, else the letter for the ! line */
static char why_not(byte tester)
{
    int r = number(tester, &revs), s = number(tester, &speed), v = number(tester, &volts);

    SAY("# revs %d, speed %d, volts %d\n", r, s, v);
    if (r > 0 && r <= 4 * 9000) return 'E';
    if (s >= STANDING && s <= 128 * 350) return 'M';
    if (r || s < 0 || s >= STANDING || v < 2000 || v > 42000) return 'U'; /* no answer, or one that cannot be */
    return v < LEAST_VOLTS ? 'V' : 0;
}

/* the same after a lost connection */
static char is_unsafe(byte tester)
{
    char why = why_not(tester);
    if (why != 'U' || ++times_lost > MAX_LOST || !sign_on(tester)) return why;
    return why_not(tester);
}

/* ends it. sent = modules were cleared before */
static int stop(char why, int sent)
{
    static const struct { char why; const char *first, *later; } reasons[] = {
        { 'E', "Turn the engine off first", "Stopped, the engine runs" },
        { 'M', "The car has to stand still", "Stopped, the car moves" },
        { 'V', "The battery is too weak for this", "Stopped, the battery is too weak" },
        { 'U', "Could not make sure the engine is off", "Stopped, not sure that the engine is off" },
        { 'B', "Could not save the codes first", "Stopped, could not save the codes" },
    };
    int i;

    for (i = 0; reasons[i].why != why; ++i) ;
    if (!sent) SAY("! %c\n", why);
    SAY("= %s\n", sent ? reasons[i].later : reasons[i].first);
    return 1;
}

/* how many of the codes from before are still there */
static int count_left(int n)
{
    int i, k, left = 0;
    for (i = 0; i < n; ++i) {
        for (k = 0; k < nfound && (before[i].code[0] != found[k].code[0] || before[i].code[1] != found[k].code[1] || before[i].code[2] != found[k].code[2]); ++k) ;
        left += k < nfound;
    }
    return left;
}

static int clear_all(byte tester, const char *backup)
{
    int n = find_modules(tester), i, k, r, had, sent = 0, gone = 0, left = 0, unknown = 0, engine = 0;
    char why;

    if (!listed) return stop('U', 0); /* only what the car itself says it has */
    /* the engine last, it has to say that it is off until then */
    for (i = k = 0; i < n; ++i) if (in_car[i] == ENGINE) engine = 1; else in_car[k++] = in_car[i];
    if (engine) in_car[k] = ENGINE;
    say_modules(n);
    if (!n) { SAY("! U\n= This car does not have it\n"); return 1; }
    STEP("Checking that the engine is off\n");
    if ((why = is_unsafe(tester))) return stop(why, 0);
    for (i = 0; i < n; ++i) {
        byte module = in_car[i];
        alarm(TIME_LIMIT);
        SAY("> %02X\t%d\t%d\n", module, i, n);
        if ((r = read_module(tester, module, FAULT_WAIT)) < 0) break;
        if (module == AIRBAG) SAY("x %02X\tk\n", module);
        nfound = 0;
        if (r > 0 && answer[0] != 0x7F) take_faults(module, r);
        if (module == AIRBAG || !nfound) { say_answer(tester, module, r); continue; }
        STEP("Saving the codes on the iDrive\n");
        if (!save(backup, module, r)) return stop('B', sent);
        for (had = 0; had < nfound; ++had) before[had] = found[had];
        STEP("Checking that the engine is off\n");
        if ((why = is_unsafe(tester))) return stop(why, sent);
        STEP("Clearing\n");
        r = ask(tester, module, &clear, CLEAR_WAIT);
        ++sent;
        SAY("x %02X\t%c\n", module, r <= 0 ? '0' : answer[0] == 0x7F ? '-' : '1');
        if (r > 0 && answer[0] == 0x7F) SAY("# %02X: refused (%02X)\n", module, answer[2]);
        if (r < 0) hang_up();
        usleep(TICK_US * (AFTER_CLEAR / TICK));
        if ((r = read_module(tester, module, FAULT_WAIT)) < 0) break;
        if (!say_answer(tester, module, r)) { ++unknown; continue; }
        k = count_left(had);
        left += k;
        gone += had - k;
    }
    if (i < n) SAY("%s= Connection lost. Try again\n", sent ? "" : "! U\n");
    else if (unknown) SAY("= Not every module could be read again\n");
    else if (!sent) SAY("= No codes to clear\n");
    else if (!gone) SAY("= Nothing cleared, %d code%s still there\n", left, left == 1 ? "" : "s");
    else if (left) SAY("= %d code%s cleared, %d still there\n", gone, gone == 1 ? "" : "s", left);
    else SAY("= %d code%s cleared\n", gone, gone == 1 ? "" : "s");
    return i < n || unknown || left;
}
