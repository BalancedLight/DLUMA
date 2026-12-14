#include "dlw_music_scr.h"

#include <string.h>

/* Windows DevTools gamedll CTC nodes, read by the stock music preset parser. */
#define DLUMA_CTC_COMMAND_NAME 8U
#define DLUMA_CTC_COMMAND_PARAMETERS 112U
#define DLUMA_CTC_COMMAND_NEXT 120U
#define DLUMA_CTC_COMMAND_CHILDREN 128U
#define DLUMA_CTC_PARAMETER_NEXT 8U
#define DLUMA_CTC_PARAMETER_KIND 16U
#define DLUMA_CTC_PARAMETER_VALUE 40U
#define DLUMA_CTC_INTEGER 0U
#define DLUMA_CTC_FLOAT 1U
#define DLUMA_CTC_STRING 2U
#define DLUMA_MUSIC_SCR_MAX_ROOTS 8192U
#define DLUMA_MUSIC_SCR_MAX_CHILDREN 256U

static int read_field(DlumaMusicScrRead read, const void* object,
    unsigned int offset, void* out, unsigned int size)
{
    uintptr_t value = (uintptr_t)object;
    return value && value <= UINTPTR_MAX - offset &&
        read((const void*)(value + offset), out, size);
}

static int read_string(DlumaMusicScrRead read, const void* object,
    unsigned int offset, char* buffer, unsigned int available)
{
    unsigned int i;
    for (i = 0; i < available; ++i) {
        if (!read_field(read, object, offset + i, &buffer[i], 1))
            return 0;
        if (!buffer[i])
            return i != 0;
    }
    return 0;
}

static int command_is(DlumaMusicScrRead read, const void* command, const char* name)
{
    unsigned int i;
    for (i = 0; ; ++i) {
        unsigned char value;
        unsigned char expected = (unsigned char)name[i];
        if (!read_field(read, command, DLUMA_CTC_COMMAND_NAME + i, &value, 1))
            return 0;
        if (value >= 'A' && value <= 'Z') value += 'a' - 'A';
        if (expected >= 'A' && expected <= 'Z') expected += 'a' - 'A';
        if (value != expected) return 0;
        if (!expected) return 1;
    }
}

static int parameter_value(DlumaMusicScrRead read, const void* node,
    uint32_t expected, void* out, unsigned int size)
{
    uint32_t kind;
    return read_field(read, node, DLUMA_CTC_PARAMETER_KIND, &kind, sizeof(kind)) &&
        kind == expected &&
        read_field(read, node, DLUMA_CTC_PARAMETER_VALUE, out, size);
}

static int string_parameter(DlumaMusicScrRead read, const void* node,
    char* value)
{
    const void* text;
    return parameter_value(read, node, DLUMA_CTC_STRING, &text, sizeof(text)) &&
        read_string(read, text, 0, value, DLUMA_MUSIC_SCR_NAME_CAPACITY);
}

static int cue_name_valid(const char* name)
{
    for (; *name; ++name) {
        const char c = *name;
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.'))
            return 0;
    }
    return 1;
}

static int read_track(DlumaMusicScrRead read, const void* id,
    unsigned int slot, float scoped_gain, DlumaMusicScrTrack* track)
{
    const void* values[7];
    unsigned int i;
    float fade_in, fade_out, delay, gain;
    int32_t repeats, random;
    for (i = 0; i < 7; ++i) {
        const void* previous = i ? values[i - 1] : id;
        if (!read_field(read, previous, DLUMA_CTC_PARAMETER_NEXT,
                &values[i], sizeof(values[i])) || !values[i])
            return 0;
    }
    if (!string_parameter(read, values[0], track->cue) ||
        !cue_name_valid(track->cue) ||
        !parameter_value(read, values[1], DLUMA_CTC_FLOAT, &fade_in, sizeof(fade_in)) ||
        !parameter_value(read, values[2], DLUMA_CTC_FLOAT, &fade_out, sizeof(fade_out)) ||
        !parameter_value(read, values[3], DLUMA_CTC_FLOAT, &delay, sizeof(delay)) ||
        !parameter_value(read, values[4], DLUMA_CTC_FLOAT, &gain, sizeof(gain)) ||
        !parameter_value(read, values[5], DLUMA_CTC_INTEGER, &repeats, sizeof(repeats)) ||
        !parameter_value(read, values[6], DLUMA_CTC_INTEGER, &random, sizeof(random)))
        return 0;
    gain *= scoped_gain;
    if (!(fade_in >= 0.0f && fade_in <= 60.0f &&
          fade_out >= 0.0f && fade_out <= 60.0f &&
          ((delay >= 0.0f && delay <= 86400.0f) || (!slot && delay == -1.0f)) &&
          gain >= 0.0f && gain <= 4.0f) || repeats < -1)
        return 0;
    track->playback.asset = slot + 1;
    track->playback.fade_in_ms = (uint32_t)(fade_in * 1000.0f + 0.5f);
    track->playback.fade_out_ms = (uint32_t)(fade_out * 1000.0f + 0.5f);
    track->playback.loop_delay_ms = delay < 0.0f ? -1 : (int32_t)(delay * 1000.0f + 0.5f);
    track->playback.repeats = repeats;
    track->playback.gain = gain;
    track->playback.random_start = random != 0;
    return 1;
}

static int read_preset(DlumaMusicScrRead read, const void* node,
    float scoped_gain, DlumaMusicScrPublish publish, void* user)
{
    DlumaMusicScrPreset preset;
    const void* child;
    const void* params;
    unsigned int count, phases = 0;
    memset(&preset, 0, sizeof(preset));
    if (!read_field(read, node, DLUMA_CTC_COMMAND_PARAMETERS, &params, sizeof(params)) ||
        !string_parameter(read, params, preset.name) ||
        !read_field(read, node, DLUMA_CTC_COMMAND_CHILDREN, &child, sizeof(child)))
        return 0;
    for (count = 0; child && count < DLUMA_MUSIC_SCR_MAX_CHILDREN; ++count) {
        int32_t phase;
        if (command_is(read, child, "Music") &&
            read_field(read, child, DLUMA_CTC_COMMAND_PARAMETERS, &params, sizeof(params)) &&
            parameter_value(read, params, DLUMA_CTC_INTEGER, &phase, sizeof(phase)) &&
            phase >= DLUMA_MUSIC_SCR_INTRO_ID && phase <= DLUMA_MUSIC_SCR_END_ID) {
            unsigned int slot = (unsigned int)(phase - DLUMA_MUSIC_SCR_INTRO_ID);
            if ((phases & (1U << slot)) ||
                !read_track(read, params, slot, scoped_gain, &preset.phases[slot]))
                goto invalid;
            phases |= 1U << slot;
        }
        if (!read_field(read, child, DLUMA_CTC_COMMAND_NEXT, &child, sizeof(child)))
            goto invalid;
    }
    if (child || (phases && !(phases & (1U << 1))))
        goto invalid;
    publish(user, &preset);
    return 1;
invalid:
    memset(preset.phases, 0, sizeof(preset.phases));
    publish(user, &preset);
    return 0;
}

int dluma_music_scr_read_tree(const void* root, DlumaMusicScrRead read,
    DlumaMusicScrPublish publish, void* user)
{
    unsigned int count;
    int valid = 1;
    float scoped_gain = 1.0f;
    if (!read || !publish) return 0;
    for (count = 0; root && count < DLUMA_MUSIC_SCR_MAX_ROOTS; ++count) {
        if (command_is(read, root, "MusicScopedVolume")) {
            const void* parameter;
            if (!read_field(read, root, DLUMA_CTC_COMMAND_PARAMETERS,
                    &parameter, sizeof(parameter)) ||
                !parameter_value(read, parameter, DLUMA_CTC_FLOAT,
                    &scoped_gain, sizeof(scoped_gain)))
                return 0;
        } else if (command_is(read, root, "MusicPreset")) {
            if (!read_preset(read, root, scoped_gain, publish, user))
                valid = 0;
        }
        if (!read_field(read, root, DLUMA_CTC_COMMAND_NEXT, &root, sizeof(root)))
            return 0;
    }
    return !root && valid;
}

static int append_debug(char** out, size_t* available, const char* text)
{
    while (*text && *available > 1) {
        *(*out)++ = *text++;
        --*available;
    }
    **out = '\0';
    return *text == '\0';
}

static const char* ambient_name(int32_t type)
{
    switch (type) {
    case 0: return "DAY";
    case 1: return "NIGHT";
    case 8: return "DAY_COMMING";
    default: return 0;
    }
}

int dluma_music_scr_is_ambient(int32_t type)
{
    return ambient_name(type) != 0;
}

int dluma_music_scr_combat_coexist(int32_t type, int32_t forced,
    int enemy_cue_present, int stop_day_night, int background_idle)
{
    return type == 14 && forced == -1 && !enemy_cue_present &&
        !stop_day_night && background_idle;
}

int32_t dluma_music_scr_output_type(int32_t wanted, int32_t forced, int reserve_ambient)
{
    /* The stock update handles -1 as its ordinary no-music dispatch. A
     * separate native forced selection takes precedence over the selector. */
    return reserve_ambient && forced == -1 && dluma_music_scr_is_ambient(wanted)
        ? -1 : wanted;
}

static int append_stock_report(char** out, size_t* capacity, const char* body,
    const char* held_type)
{
    static const char wanted[] = "Wanted music type <";
    int line_start = 1;
    while (*body) {
        if (held_type && line_start) {
            size_t i = 0;
            while (wanted[i] && body[i] == wanted[i]) ++i;
            if (!wanted[i]) {
                if (!append_debug(out, capacity, wanted) ||
                    !append_debug(out, capacity, held_type) ||
                    !append_debug(out, capacity, "> (ambient held by DLUMA)\n"))
                    return 0;
                while (*body && *body != '\n') ++body;
                if (*body) ++body;
                held_type = 0;
                continue;
            }
        }
        if (*capacity < 2) return 0;
        line_start = *body == '\n';
        *(*out)++ = *body++;
        --*capacity;
    }
    **out = '\0';
    return 1;
}

int dluma_music_scr_format_debug(const DlumaMusicScrPlaybackInfo* playback,
    const char* stock_report, char* out, size_t capacity)
{
    static const char title[] = "MusicManager info:\n";
    const char* phase;
    const char* state;
    size_t i;
    if (!playback || !out || !capacity || !stock_report)
        return 0;
    for (i = 0; i < sizeof(title) - 1; ++i)
        if (stock_report[i] != title[i]) return 0;
    switch (playback->phase) {
    case DLUMA_MUSIC_INTRO: phase = "INTRO"; break;
    case DLUMA_MUSIC_MAIN: phase = "MAIN"; break;
    case DLUMA_MUSIC_END: phase = "END"; break;
    default: return 0;
    }
    switch (playback->playback) {
    case DLUMA_MUSIC_PLAYING: state = "playing"; break;
    case DLUMA_MUSIC_LOOP_DELAY: state = "between repeats"; break;
    case DLUMA_MUSIC_ACQUIRING:
    case DLUMA_MUSIC_PENDING:
        state = playback->waiting_for_stock ? "waiting for stock selector" : "pending";
        break;
    case DLUMA_MUSIC_RELEASING: state = "stopping"; break;
    default: return 0;
    }
    return append_debug(&out, &capacity, "DLUMA sensor music <") &&
        append_debug(&out, &capacity, phase) &&
        append_debug(&out, &capacity, " | ") &&
        append_debug(&out, &capacity, state) &&
        append_debug(&out, &capacity, ">\nDLUMA cue <") &&
        append_debug(&out, &capacity, playback->cue) &&
        append_debug(&out, &capacity, ">\n\nStock MusicManager info:\n") &&
        append_stock_report(&out, &capacity, stock_report + sizeof(title) - 1,
            playback->stock_ambient_held ? ambient_name(playback->stock_type) : 0);
}
