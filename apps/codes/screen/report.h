/* the check as a text file for the USB stick. save.sh takes it there and says how it goes in FILES.saved, a full stop in front when it is done */
static int starts(const char *s, const char *with) { while (*with) if (*s++ != *with++) return 0; return 1; }

#define MOST_REPORT 200000
#define REPORT_LINE 1500 /* no part of a fault is as long */

static char report[MOST_REPORT];
static int usb, saving, saved; /* saved: what is on the screen is on the USB drive */
static char trouble[80]; /* why it was not saved */
static long saved_at;

static void put(char **to, const char *s) { if (*to - report + text_length(s) < MOST_REPORT - 1) *to = add(*to, s); }

static void put_number(char **to, int v) { char s[14]; add_number(s, v, 0); put(to, s); }

static void put_items(char **to, const char *heading, const char *s) /* one for each part between semicolons */
{
    char item[REPORT_LINE];
    int n;
    if (!*s) return;
    put(to, "    "); put(to, heading); put(to, "\r\n");
    while (*s) {
        for (n = 0; *s && *s != ';'; ++s) if (n < REPORT_LINE - 1) item[n++] = *s;
        item[n] = 0;
        if (*s) ++s;
        put(to, "    - "); put(to, item); put(to, "\r\n");
    }
}

static void put_fault(char **to, const struct fault *f)
{
    put(to, "\r\n  "); put(to, f->code);
    if (*f->part[P_CODES]) { put(to, " / "); put(to, f->part[P_CODES]); }
    put(to, "  "); put(to, state_name(f->state)); put(to, "\r\n");
    if (*f->part[TEXT]) { put(to, "    "); put(to, f->part[TEXT]); put(to, "\r\n"); }
    if (*f->part[MEANING]) { put(to, "    "); put(to, f->part[MEANING]); put(to, "\r\n"); }
    if (f->group == MESSAGE) return;
    put_items(to, "Could be:", f->part[REASONS]);
    put_items(to, "What to do:", f->part[CHECKS]);
    put_items(to, "Driving:", f->part[DRIVING]);
}

static const char *outcome_name(const struct tile *t) /* how the clear went */
{
    switch (t->outcome) {
    case CLEARED: return !t->faults && !t->messages ? "cleared" : "cleared, but still there";
    case NOT_THERE: return "not cleared, no answer";
    case NOT_ALLOWED: return "not cleared, refused";
    case KEPT: return "not cleared here";
    case NOT_DONE: return "not cleared";
    default: return "cleared, but not read again";
    }
}

static int write_report(void)
{
    char *to = report;
    int i, k;
    put(&to, "Fault codes\r\n");
    if (when[0] == '2') { put(&to, when); if (to[-1] == '\n') --to; put(&to, "\r\n"); }
    put(&to, result()); put(&to, "\r\n");
    for (i = 0; i < ntiles; ++i) {
        const struct tile *t = &tiles[i];
        put(&to, "\r\n"); put(&to, shorter(t)); put(&to, "  "); put(&to, name_of(t)); put(&to, " ("); put(&to, full_name(t)); put(&to, "): ");
        if (t->state != ANSWERED) put(&to, t->state == REFUSED ? "could not be read" : "no answer");
        else if (!t->faults && !t->messages) put(&to, "no errors");
        else {
            put_number(&to, t->faults); put(&to, t->faults == 1 ? " error" : " errors");
            if (t->messages) { put(&to, ", "); put_number(&to, t->messages); put(&to, t->messages == 1 ? " communication message" : " communication messages"); }
        }
        if (t->outcome) { put(&to, ", "); put(&to, outcome_name(t)); }
        put(&to, "\r\n");
        for (k = 0; k < nfaults; ++k) if (faults[k].tile == i && (faults[k].group != ENERGY || shows_notes())) put_fault(&to, &faults[k]);
    }
    return write_file(path(files, ".report"), WRITE_NEW, report, (int)(to - report));
}

static void not_saved(const char *s) { saving = 0; *trouble = 0; add(trouble, s); saved_at = ms(); }

static void start_saving(void)
{
    static char script[MAX_PATH];
    char *argv[] = {"ksh", script, 0};
    if (saving) return;
    add(script, path(app, "/save.sh"));
    unlink(path(files, ".saved"));
    if (write_report() != 0) { unlink(path(files, ".report")); not_saved("No room to save it"); return; }
    saving = 1;
    *trouble = 0;
    saved_at = ms();
    run_script(argv);
}

#define SAVE_WAIT 60000
#define SAID 8000 /* how long it stays */

/* 1 = there is something new to say */
static int look_at_saving(void)
{
    char now[sizeof trouble];
    int n;
    if (!saving) {
        if (!*trouble || ms() - saved_at < SAID) return 0;
        *trouble = 0;
        return 1;
    }
    n = read_file(path(files, ".saved"), now, sizeof now);
    if (n > 1 && now[0] == '.' && now[n - 1] == '\n') {
        now[n - 1] = 0;
        NOTE("saved: %s", now + 1);
        if (starts(now, ".Saved")) { saving = 0; saved = 1; } else not_saved(now + 1);
        return 1;
    }
    if (ms() - saved_at < SAVE_WAIT) return 0;
    NOTE("saved: no answer");
    not_saved("The USB drive does not answer");
    return 1;
}

/* screen.sh looks for the drive and tells us, a slow one must not hold up the screen */
static int look_at_usb(void)
{
    char now[4];
    int was = usb;
    if (read_file(path(files, ".usb"), now, sizeof now)) usb = now[0] == '1';
    if (usb != was) { NOTE("USB %s", usb ? "plugged in" : "gone"); saved = 0; }
    return usb != was;
}
