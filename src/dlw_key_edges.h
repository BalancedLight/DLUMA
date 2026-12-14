#ifndef DLW_KEY_EDGES_H
#define DLW_KEY_EDGES_H
/* Caller-owned state: 0 = up, 1 = down, 2 = held across a suppressed frame. */
static int dluma_key_edge(unsigned char *state, int down, int allowed)
{
    unsigned char previous = *state;
    if (!allowed) { *state = down ? 2 : 0; return previous == 1 ? -1 : 0; }
    if (previous == 2) { if (!down) *state = 0; return 0; }
    *state = down ? 1 : 0;
    return previous == *state ? 0 : (down ? 1 : -1);
}
#endif
