#ifndef MUGEN_ROLLBACK_AUDIO_H
#define MUGEN_ROLLBACK_AUDIO_H

#include "rollback.h"

/* Playback is irreversible. Keep a history outside the simulation snapshots.
 * A frame may contain several copies of the same hit sound (multi-hit). */
enum { RB_SOUND_LIMIT = 64 };
typedef struct {
    const void *bank;
    int player, channel, group, number;
    unsigned seen, played;
} RbSound;

typedef struct {
    RbSound events[RB_SOUND_LIMIT];
    unsigned frame, count;
} RbSoundFrame;

typedef struct {
    RbSoundFrame frames[RB_MAX_SNAPSHOTS];
    RbSoundFrame *current;
    int replay;
    unsigned recovered;
} RbAudio;

static inline void RbAudio_Begin(RbAudio *audio, unsigned frame, int replay)
{
    RbSoundFrame *slot = &audio->frames[frame % RB_MAX_SNAPSHOTS];
    if (!replay || slot->frame != frame) {
        slot->frame = frame;
        slot->count = 0;
    }
    for (unsigned i = 0; i < slot->count; i++) slot->events[i].seen = 0;
    audio->current = slot;
    audio->replay = replay;
}

static inline int RbAudio_Allow(RbAudio *audio, const void *bank, int player, int channel,
                                int group, int number)
{
    RbSoundFrame *slot = audio->current;
    if (!slot) return 1;
    unsigned i = 0;
    for (; i < slot->count; i++) {
        RbSound *event = &slot->events[i];
        if (event->bank == bank && event->player == player && event->channel == channel &&
            event->group == group && event->number == number) break;
    }
    if (i == slot->count) {
        if (i == RB_SOUND_LIMIT) return !audio->replay;
        slot->events[slot->count++] = (RbSound){bank, player, channel, group, number, 0, 0};
    }
    RbSound *event = &slot->events[i];
    if (++event->seen <= event->played) return 0;
    event->played++;
    if (audio->replay) audio->recovered++;
    return 1;
}

#ifdef MUGEN_PLATFORM_ANDROID
extern RbAudio g_onlineAudio;
#endif
#endif
