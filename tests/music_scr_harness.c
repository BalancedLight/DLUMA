#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/game/dlw_music_scr.h"

typedef struct Parameter {
    uint64_t unused0;
    struct Parameter* next;
    uint32_t kind;
    unsigned char unused1[20];
    union {
        int32_t integer;
        float number;
        const char* string;
    } value;
} Parameter;

typedef struct Command {
    uint64_t unused;
    char name[104];
    Parameter* args;
    struct Command* next;
    struct Command* children;
} Command;

typedef struct Capture {
    DlumaMusicScrPreset rows[8];
    unsigned int count;
} Capture;

static int read(const void* address, void* out, unsigned int size)
{
    if (!address) return 0;
    memcpy(out, address, size);
    return 1;
}

static void capture(void* user, const DlumaMusicScrPreset* preset)
{
    Capture* output = user;
    assert(output->count < 8);
    output->rows[output->count++] = *preset;
}

static void track_args(Parameter* args, int32_t id, const char* name)
{
    unsigned int index;
    memset(args, 0, 8 * sizeof(*args));
    for (index = 0; index < 7; ++index)
        args[index].next = &args[index + 1];
    args[0].value.integer = id;
    args[1].kind = 2;
    args[1].value.string = name;
    for (index = 2; index < 6; ++index)
        args[index].kind = 1;
    args[4].value.number = id == DLUMA_MUSIC_SCR_INTRO_ID ? -1.0f : 0.0f;
    args[5].value.number = 0.5f;
    args[6].value.integer = id == DLUMA_MUSIC_SCR_INTRO_ID ? 0 : -1;
}

int main(void)
{
    Parameter volume = {0};
    Parameter name = {0};
    Parameter intro_args[8], main_args[8], end_args[8], stock_args[8];
    Command stock = {0, "Music", stock_args, 0, 0};
    Command ending = {0, "Music", end_args, &stock, 0};
    Command main_track = {0, "Music", main_args, &ending, 0};
    Command intro = {0, "Music", intro_args, &main_track, 0};
    Command flag = {0, "NoBlockingByEvents", 0, &intro, 0};
    Command enhanced = {0, "MusicPreset", &name, 0, &flag};
    Command ordinary = {0, "MusicPreset", &name, &enhanced, &stock};
    Command scoped = {0, "MusicScopedVolume", &volume, &ordinary, 0};
    Capture output = {0};
    DlumaMusicScrPlaybackInfo info = {0};
    char debug[256];
    volume.kind = 1;
    volume.value.number = 0.5f;
    name.kind = 2;
    name.value.string = "Encounter";
    track_args(intro_args, DLUMA_MUSIC_SCR_INTRO_ID, "intro.ogg");
    track_args(main_args, DLUMA_MUSIC_SCR_MAIN_ID, "main.ogg");
    track_args(end_args, DLUMA_MUSIC_SCR_END_ID, "end.ogg");
    track_args(stock_args, 16, "stock.ogg");
    intro_args[2].value.number = 1;
    end_args[3].value.number = 4;
    assert(dluma_music_scr_read_tree(&scoped, read, capture, &output));
    assert(output.count == 2);
    assert(!output.rows[0].phases[1].playback.asset);
    assert(strcmp(output.rows[1].name, "Encounter") == 0);
    assert(strcmp(output.rows[1].phases[0].cue, "intro.ogg") == 0);
    assert(output.rows[1].phases[0].playback.fade_in_ms == 1000);
    assert(output.rows[1].phases[0].playback.loop_delay_ms == -1);
    assert(output.rows[1].phases[1].playback.gain == 0.25f);
    assert(output.rows[1].phases[2].playback.repeats == -1);
    assert(output.rows[1].phases[2].playback.fade_out_ms == 4000);

    output.count = 0;
    main_args[0].value.integer = DLUMA_MUSIC_SCR_INTRO_ID;
    assert(!dluma_music_scr_read_tree(&scoped, read, capture, &output));
    assert(output.count == 2 && !output.rows[1].phases[0].playback.asset);
    strcpy_s(info.cue, sizeof(info.cue), "main.ogg");
    info.phase = DLUMA_MUSIC_MAIN;
    info.playback = DLUMA_MUSIC_PLAYING;
    assert(dluma_music_scr_format_debug(&info,
        "MusicManager info:\nWanted music type <DAY>\nm_Music[0]=>stopped\n",
        debug, sizeof(debug)));
    assert(strstr(debug, "DLUMA sensor music <MAIN | playing>"));
    assert(strstr(debug, "DLUMA cue <main.ogg>"));
    assert(strstr(debug, "Stock MusicManager info:\nWanted music type <DAY>"));
    info.stock_ambient_held = 1;
    info.stock_type = 1;
    assert(dluma_music_scr_format_debug(&info,
        "MusicManager info:\nWanted music type <UNKNOWN>\nm_Music[0]=>stopped\n",
        debug, sizeof(debug)));
    assert(strstr(debug, "Wanted music type <NIGHT> (ambient held by DLUMA)"));
    assert(!strstr(debug, "UNKNOWN"));
    assert(dluma_music_scr_output_type(0, -1, 1) == -1);
    assert(dluma_music_scr_output_type(1, -1, 1) == -1);
    assert(dluma_music_scr_output_type(8, -1, 1) == -1);
    assert(dluma_music_scr_output_type(0, -1, 0) == 0);
    assert(dluma_music_scr_output_type(14, -1, 1) == 14);
    assert(dluma_music_scr_combat_coexist(14, -1, 0, 0, 1));
    assert(!dluma_music_scr_combat_coexist(14, 14, 0, 0, 1));
    assert(!dluma_music_scr_combat_coexist(14, -1, 1, 0, 1));
    assert(!dluma_music_scr_combat_coexist(14, -1, 0, 1, 1));
    assert(!dluma_music_scr_combat_coexist(14, -1, 0, 0, 0));
    assert(!dluma_music_scr_combat_coexist(15, -1, 0, 0, 1));
    assert(dluma_music_scr_output_type(0, 14, 1) == 0);
    assert(!dluma_music_scr_format_debug(&info, "Other page", debug, sizeof(debug)));
    assert(!dluma_music_scr_format_debug(&info, "MusicManager info:\n", debug, 8));
    output.count = 0;
    main_args[0].value.integer = DLUMA_MUSIC_SCR_MAIN_ID;
    main_args[1].value.string = "../missing.ogg";
    assert(!dluma_music_scr_read_tree(&scoped, read, capture, &output));
    assert(output.count == 2 && !output.rows[1].phases[0].playback.asset);
    puts("Native music preset AST cases passed");
    return 0;
}
