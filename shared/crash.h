/* FILES.own: what we took and how it was before. It is written before we take something, so screen --off can give everything */
/* back after a crash. Without room for it nothing is taken */

#define OWN_MARK 0x4d4f4e31u

static struct { unsigned mark, mode; int has_knob, layer, home, src[4], dst[4], place[sizeof knob / sizeof(int)]; } taken;

static int save_taken(void)
{
    int i, rc;
    taken.mark = OWN_MARK;
    taken.mode = mode;
    taken.layer = mine;
    taken.home = home;
    for (i = 0; i < 4; ++i) { taken.src[i] = was_src[i]; taken.dst[i] = was_dst[i]; }
    for (i = 0; i < (int)(sizeof knob / sizeof(int)); ++i) taken.place[i] = ((const int *)(const void *)&knob)[i];
    rc = write_file(path(files, ".own"), WRITE_OVER, &taken, sizeof taken); /* always the same size, so only the first one needs room */
    if (rc != 0) { NOTE("no room for %s.own", files); unlink(path(files, ".own")); }
    return rc;
}

static int take_knob_safely(void)
{
    int ok = 1;
    unsigned now = word(knob.ctl + C_MODE, &ok);
    if (!ok || now < 3 || now > 5) return -1;
    mode = now;
    taken.has_knob = 1;
    if (save_taken() != 0) { stopping = 1; return -1; }
    if (take_knob() != 0) return -1;
    knob_is_ours = new_status = 1; /* the status line says so */
    return 0;
}

/* the knob goes back first, then the picture */
static void give_all_back(void)
{
    if (!stopping) wait_for_let_go();
    give_knob_back();
    knob_is_ours = 0;
    hide_screen();
    memset(&taken, 0, sizeof taken);
    unlink(path(files, ".own"));
}

/* screen --off: the program is gone and could not do that itself */
static int clean_up(void)
{
    char text[sizeof taken + 1];
    int src[4], dst[4], i;
    alarm(10);
    NOTE("== cleaning up");
    if (read_file(path(files, ".own"), text, sizeof text) != sizeof taken) { unlink(path(files, ".own")); return 1; }
    for (i = 0; i < (int)sizeof taken; ++i) ((char *)&taken)[i] = text[i];
    if (taken.mark != OWN_MARK) { unlink(path(files, ".own")); return 1; }
    for (i = 0; i < (int)(sizeof knob / sizeof(int)); ++i) ((int *)(void *)&knob)[i] = taken.place[i];
    if (taken.has_knob && taken.mode >= 3 && taken.mode <= 5 && open_hmi(knob.hmi)) {
        mode = taken.mode;
        held = 1;
        give_knob_back();
        close(as);
    }
    if (attach_screen() == 0 && taken.layer >= 0 && taken.layer < nl && taken.layer != CAPTURE) {
        i = layer_on(taken.layer, src, dst);
        home = taken.home;
        if (i > 0 && !dst[0] && !dst[1] && dst[2] == W - 1 && dst[3] == H - 1 && gf_layer_attach(&own, disp, (unsigned)taken.layer, 1) == 0) {
            for (i = 0; i < 4; ++i) { was_src[i] = taken.src[i]; was_dst[i] = taken.dst[i]; }
            mine = taken.layer;
            hide_screen();
        } else if (home >= 0) move_to(taken.layer, home);
    }
    detach_screen();
    unlink(path(files, ".own"));
    NOTE("cleaned up");
    return 0;
}
