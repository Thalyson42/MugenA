/*
 * Sound effects (original module 0x46E430-0x46FB42): SDL_mixer set-up, the
 * table of playing sounds (g_sndSlots) and the loading of .snd/.wav sound
 * banks.
 *
 * Sounds are decoded either by SDL_mixer (Mix_LoadWAV_RW converts to the
 * mixer format) or, with [Sound] SFXResampleMethod = libresample, by the WAV
 * reader and resampler of the module at 0x4886E0, whose output becomes a
 * Mix_QuickLoad_RAW chunk owning a buffer from our heap.
 *
 * A Sound_Play id identifies the owner of a sound (e.g. a player channel);
 * playing again with the same id reuses its slot and so stops the previous
 * sound. Channels of the slots are SDL_mixer channels (Mix_AllocateChannels).
 */
#define MUGEN_REAL_PTHREAD
#include "platform/platform.h"
#include <SDL.h>
#include <SDL_mixer.h>
#include <libresample.h>

/* Elecbyte's SDL_mixer build also reports the chunk size (SDL_mixer.def). */
extern DECLSPEC int SDLCALL Mix_QuerySpecEx(int *frequency, Uint16 *format, int *channels, int *chunksize);

#include "mugen.h"
#ifdef MUGEN_STREAM_SOUND
#include <dlfcn.h>
#include <errno.h>
#include <stdatomic.h>
#include <unistd.h>
#endif

#define SOUND_VOLUME_SCALE 1.28     /* percent to SDL_mixer volume (MIX_MAX_VOLUME = 128) */
#define SOUND_PAN_CENTER   0x7F

/* RIFF chunk ids, as read little endian. */
#define RIFF_ID_RIFF 0x46464952u    /* "RIFF" */
#define RIFF_ID_WAVE 0x45564157u    /* "WAVE" */
#define RIFF_ID_FMT  0x20746D66u    /* "fmt " */
#define RIFF_ID_DATA 0x61746164u    /* "data" */

/* Element index of an KeyedArray lookup, as computed inline by the original. */
static SndEntry *snd_entry(KeyedArray *map, int index)
{
    return (SndEntry *)((char *)map->data + map->elem_size * index);
}

#ifdef MUGEN_STREAM_SOUND
enum {
    SOUND_BANK_THRESHOLD = 8 * 1024 * 1024,
    SOUND_CACHE_BUDGET = 16 * 1024 * 1024,
    SOUND_STREAM_SECONDS = 10,
    SOUND_RING_SIZE = 64 * 1024,
    SOUND_READ_BLOCK = 4096
};

/* SDL2's incremental converter is resolved separately from SDL 1.2 compatibility. */
typedef struct SoundAudioConverter {
    void *(*create)(Uint16, Uint8, int, Uint16, Uint8, int);
    int (*put)(void *, const void *, int);
    int (*get)(void *, void *, int);
    int (*flush)(void *);
    void (*clear)(void *);
    void (*close)(void *);
} SoundAudioConverter;

static SoundAudioConverter s_converter;
static int s_converter_checked;
static SndEntry *s_sound_oldest, *s_sound_newest;
static size_t s_sound_bytes;
static Uint32 s_sound_thread;
static Snd *s_retired_banks;
static pthread_mutex_t s_retired_banks_mutex = PTHREAD_MUTEX_INITIALIZER;

static void Snd_FreeRetired(void)
{
    pthread_mutex_lock(&s_retired_banks_mutex);
    Snd *bank = s_retired_banks;
    s_retired_banks = NULL;
    pthread_mutex_unlock(&s_retired_banks_mutex);
    while (bank) {
        Snd *next = bank->retired_next;
        Snd_Free(bank);
        bank = next;
    }
}

typedef struct SoundVoice {
    SDL_Thread *thread;
    int fd, loop;
    unsigned int frame_bytes, first, length;
    void *converter;
    atomic_uint read_at, write_at;
    atomic_int stopped, finished;
    Uint8 ring[SOUND_RING_SIZE];
} SoundVoice;

static int Sound_ConverterReady(void)
{
    if (!s_converter_checked) {
        void *lib = dlopen("libSDL2.so", RTLD_NOW | RTLD_NOLOAD);
        if (lib) {
            s_converter.create = dlsym(lib, "SDL_NewAudioStream");
            s_converter.put = dlsym(lib, "SDL_AudioStreamPut");
            s_converter.get = dlsym(lib, "SDL_AudioStreamGet");
            s_converter.flush = dlsym(lib, "SDL_AudioStreamFlush");
            s_converter.clear = dlsym(lib, "SDL_AudioStreamClear");
            s_converter.close = dlsym(lib, "SDL_FreeAudioStream");
            dlclose(lib);
        }
        s_converter_checked = 1;
    }
    return s_converter.create && s_converter.put && s_converter.get &&
           s_converter.flush && s_converter.clear && s_converter.close;
}

static int SDLCALL Sound_ReadVoice(void *user, Uint8 *out, int length)
{
    SoundVoice *voice = user;
    unsigned int read = atomic_load_explicit(&voice->read_at, memory_order_relaxed);
    int finished = atomic_load_explicit(&voice->finished, memory_order_acquire);
    unsigned int ready = atomic_load_explicit(&voice->write_at, memory_order_acquire) - read;
    if (!ready) return finished ? -1 : 0;
    unsigned int offset = read % SOUND_RING_SIZE;
    unsigned int count = (unsigned int)length < ready ? (unsigned int)length : ready;
    count -= count % voice->frame_bytes;
    unsigned int first = count < SOUND_RING_SIZE - offset ? count : SOUND_RING_SIZE - offset;
    memcpy(out, voice->ring + offset, first);
    memcpy(out + first, voice->ring, count - first);
    atomic_store_explicit(&voice->read_at, read + count, memory_order_release);
    return count;
}

static int Sound_FileRead(int fd, void *out, unsigned int size, unsigned int start)
{
    unsigned int read = 0;
    while (read < size) {
        ssize_t done = pread(fd, (Uint8 *)out + read, size - read, (off_t)start + read);
        if (done < 0 && errno == EINTR) continue;
        if (done <= 0) return 0;
        read += done;
    }
    return 1;
}

static int SDLCALL Sound_FillVoice(void *user)
{
    SoundVoice *voice = user;
    unsigned int write = 0, file_pos = 0;
    int flushed = 0;
    Uint8 input[SOUND_READ_BLOCK];
    while (!atomic_load_explicit(&voice->stopped, memory_order_relaxed)) {
        unsigned int free_bytes = SOUND_RING_SIZE - (write - atomic_load_explicit(&voice->read_at, memory_order_acquire));
        unsigned int offset = write % SOUND_RING_SIZE;
        unsigned int count = SOUND_RING_SIZE - offset;
        if (count > free_bytes) count = free_bytes;
        if (free_bytes < SOUND_READ_BLOCK) {
            SDL_Delay(2);
            continue;
        }
        int produced = 0;
        if (voice->converter) {
            produced = s_converter.get(voice->converter, voice->ring + offset, count);
            if (produced < 0) break;
        }
        if (!produced) {
            unsigned int next = voice->length - file_pos;
            if (!next) {
                if (voice->converter && !flushed) {
                    if (s_converter.flush(voice->converter) < 0) break;
                    flushed = 1;
                    continue;
                }
                if (!voice->loop) break;
                if (voice->converter) s_converter.clear(voice->converter);
                flushed = 0;
                file_pos = 0;
                continue;
            }
            if (next > sizeof(input)) next = sizeof(input);
            if (!voice->converter && next > count) next = count;
            Uint8 *dest = voice->converter ? input : voice->ring + offset;
            if (!Sound_FileRead(voice->fd, dest, next, voice->first + file_pos)) break;
            file_pos += next;
            if (voice->converter) {
                if (s_converter.put(voice->converter, input, next) < 0) break;
            } else {
                produced = next;
            }
        }
        write += produced;
        atomic_store_explicit(&voice->write_at, write, memory_order_release);
    }
    atomic_store_explicit(&voice->finished, 1, memory_order_release);
    return 0;
}

static void Sound_FreeVoice(SoundVoice *voice)
{
    if (!voice) return;
    atomic_store_explicit(&voice->stopped, 1, memory_order_relaxed);
    if (voice->thread) SDL_WaitThread(voice->thread, NULL);
    if (voice->converter) s_converter.close(voice->converter);
    free(voice);
}

static SoundVoice *Sound_StartVoice(const SndEntry *entry, int loop)
{
    const WavInfo *info = &entry->stream;
    if (!info->frames) return NULL;
    SoundVoice *voice = calloc(1, sizeof(*voice));
    if (!voice) return NULL;
    atomic_init(&voice->read_at, 0);
    atomic_init(&voice->write_at, 0);
    atomic_init(&voice->stopped, 0);
    atomic_init(&voice->finished, 0);
    voice->fd = fileno(entry->bank->source->fp);
    voice->first = info->data_offset;
    voice->length = info->frames * Wav_FrameSize(info->format.format, info->format.channels);
    voice->frame_bytes = Wav_FrameSize(g_sndFormat.format, g_sndFormat.channels);
    voice->loop = loop;
    const AudioFormat *in = &info->format;
    if (in->rate != g_sndFormat.rate || in->channels != g_sndFormat.channels || in->format != g_sndFormat.format) {
        if (Sound_ConverterReady())
            voice->converter = s_converter.create(in->format == AUDIO_FMT_U8 ? AUDIO_U8 : AUDIO_S16LSB,
                    in->channels, (int)in->rate, g_sndFormat.format == AUDIO_FMT_U8 ? AUDIO_U8 : AUDIO_S16LSB,
                    g_sndFormat.channels, (int)g_sndFormat.rate);
        if (!voice->converter) { Sound_FreeVoice(voice); return NULL; }
    }
    voice->thread = SDL_CreateThread(Sound_FillVoice, voice);
    if (voice->thread && voice->fd >= 0) return voice;
    Sound_FreeVoice(voice);
    return NULL;
}

static void Snd_Unlink(SndEntry *entry)
{
    if (entry->older) entry->older->newer = entry->newer;
    else s_sound_oldest = entry->newer;
    if (entry->newer) entry->newer->older = entry->older;
    else s_sound_newest = entry->older;
    entry->newer = entry->older = NULL;
}

static void Snd_Touch(SndEntry *entry)
{
    entry->older = s_sound_newest;
    if (s_sound_newest) s_sound_newest->newer = entry;
    else s_sound_oldest = entry;
    s_sound_newest = entry;
}

static void Snd_FreeCached(SndEntry *entry)
{
    Snd_Unlink(entry);
    s_sound_bytes -= entry->chunk->alen;
    if (!entry->chunk->allocated) free(entry->chunk->abuf);
    Mix_FreeChunk(entry->chunk);
    entry->chunk = NULL;
}

static void Snd_TrimCache(size_t incoming)
{
    for (SndEntry *entry = s_sound_oldest; entry && s_sound_bytes + incoming > SOUND_CACHE_BUDGET;) {
        SndEntry *next = entry->newer;
        int busy = 0;
        for (int i = 0; i < g_sndSlotCount && !busy; ++i)
            busy = g_sndSlots[i].chunk == entry->chunk;
        if (!busy) Snd_FreeCached(entry);
        entry = next;
    }
}

static Mix_Chunk *Snd_GetChunk(SndEntry *entry)
{
    if (!entry->bank) return entry->chunk;
    if (entry->chunk) {
        Snd_Unlink(entry);
    } else {
        size_t predicted = entry->stream.format.rate
            ? (size_t)(entry->stream.frames * g_sndFormat.rate / entry->stream.format.rate) *
              Wav_FrameSize(g_sndFormat.format, g_sndFormat.channels)
            : entry->wave_size;
        Snd_TrimCache(predicted);
        unsigned char *wave = malloc(entry->wave_size);
        if (!wave) return NULL;
        int fd = fileno(entry->bank->source->fp);
        if (Sound_FileRead(fd, wave, entry->wave_size, entry->wave_offset)) {
            Stream view = { .type = STREAM_MEMORY, .pos = wave, .begin = wave, .end = wave + entry->wave_size };
            int status;
            entry->chunk = Snd_DecodeWav(&view, &status);
        }
        free(wave);
        if (!entry->chunk) return NULL;
        Snd_TrimCache(entry->chunk->alen);
        s_sound_bytes += entry->chunk->alen;
    }
    Snd_Touch(entry);
    return entry->chunk;
}

static int Snd_ReadPcm(Stream *s, unsigned int start, unsigned int size, WavInfo *info)
{
    unsigned int id, bytes, wave;
    if (size < 12 || Stream_Seek(s, start, SEEK_SET) ||
        Stream_ReadU32(s, &id) || id != RIFF_ID_RIFF || Stream_ReadU32(s, &bytes) ||
        Stream_ReadU32(s, &wave) || wave != RIFF_ID_WAVE) return 0;
    int fmt = 0;
    unsigned int offset = 12;
    while (size - offset >= 8) {
        if (Stream_ReadU32(s, &id) || Stream_ReadU32(s, &bytes)) return 0;
        offset += 8;
        if (bytes > size - offset) return 0;
        if (id == RIFF_ID_FMT) {
            if (bytes < 16 || bytes == 17 || Wav_ReadFmt(s, info, bytes) != WAV_OK ||
                info->format.rate < 4000 || info->format.rate > 384000) return 0;
            fmt = 1;
        } else if (id == RIFF_ID_DATA && fmt) {
            info->data_offset = start + offset;
            info->data_size = bytes;
            info->frames = bytes / Wav_FrameSize(info->format.format, info->format.channels);
            return 1;
        }
        offset += bytes;
        if ((bytes & 1) && offset < size) ++offset;
        if (Stream_Seek(s, (long)start + offset, SEEK_SET)) return 0;
    }
    return 0;
}

static int Snd_ShouldStream(const SndEntry *entry)
{
    return entry->stream.format.rate && entry->stream.frames >= SOUND_STREAM_SECONDS * entry->stream.format.rate;
}

Snd *Snd_LoadCharacter(Stream *s, int *status)
{
    *status = SND_ERR_FAILED;
    if (!s) return NULL;
    long size = Stream_GetSize(s);
    if (!s->fp || size < SOUND_BANK_THRESHOLD) {
        Snd *snd = Snd_Parse(s, status);
        Stream_Close(s);
        return snd;
    }
    SndFileHeader hdr;
    Snd *snd = NULL;
    if (Stream_Read(&hdr, sizeof(hdr), 1, s) != 1 || memcmp(hdr.signature, SND_SIGNATURE, sizeof(hdr.signature)) ||
        hdr.count < 0 || hdr.count > size / (long)sizeof(SndSubHeader)) goto fail;
    snd = Snd_Create(hdr.count);
    if (!snd) goto fail;
    snd->source = s;
    int offset = hdr.first, streams = 0;
    for (int i = 0; i < hdr.count; ++i) {
        SndSubHeader sub;
        if (offset < (int)sizeof(hdr) || offset > size - (long)sizeof(sub) || Stream_Seek(s, offset, SEEK_SET) ||
            Stream_Read(&sub, sizeof(sub), 1, s) != 1 || sub.size <= 0 ||
            sub.size > size - offset - (long)sizeof(sub)) goto fail;
        SndEntry e = { .type = SND_ENTRY_CHUNK, .bank = snd, .wave_offset = offset + sizeof(sub), .wave_size = sub.size };
        WavInfo pcm;
        if (Snd_ReadPcm(s, e.wave_offset, e.wave_size, &pcm)) e.stream = pcm;
        streams += Snd_ShouldStream(&e);
        if (KeyedArray_Add(snd->map, &e, sub.group, sub.number) == -1) goto fail;
        if (i + 1 < hdr.count && sub.next < (long)e.wave_offset + e.wave_size) goto fail;
        offset = sub.next;
    }
    Log_Printf("Fighter SND indexed: %d sounds, %d streamed, %d MiB shared sample cache.\n",
               hdr.count, streams, SOUND_CACHE_BUDGET >> 20);
    *status = SND_OK;
    return snd;
fail:
    if (snd) Snd_Free(snd);
    else Stream_Close(s);
    return NULL;
}
#endif

/* Inlined WavReader close: readers only exist for PCM data. */
static void wav_reader_close(WavReader *r)
{
    if (r->info.format_tag == WAV_TAG_PCM) {
        free(r);
    }
}

/*
 * 0x0046E430: opens SDL_mixer. bits only has to be 8 or 16: 16-bit samples
 * are always requested. Returns 0 on failure.
 *
 * Quirks kept: the requested format, rate, channels and chunk size are
 * stored in the globals before the "already open" check; an unexpected
 * mixer format returns 0 with the mixer left open; when the slot table
 * cannot be allocated g_sndActive/g_sndOpen are already set.
 */
int Sound_Init(int buffer_log2, int channels, int bits, int mix_channels, int sample_rate, int resample_method,
               int resample_quality)
{
    char driver[51] = "(none)";
    int saved_error = g_libraryError;
    int freq, out_channels, chunk_size, out_bits;
    Uint16 format;
    int i;

    g_sndFormat.rate = (double)sample_rate;
    if (bits != 8 && bits != 16) {
        return 0;
    }
    g_sndFormat.format = AUDIO_FMT_S16;
    if (buffer_log2 > 15) {
        buffer_log2 = 15;
    } else if (buffer_log2 < 8) {
        buffer_log2 = 8;
    }
    g_sndChunkSize = 1 << buffer_log2;
    if (channels < 1) {
        channels = 1;
    } else if (channels > 2) {
        channels = 2;
    }
    g_sndFormat.channels = channels;
    if (g_sndOpen != 0) {
        return 0;
    }
    SDL_AudioDriverName(driver, 50);
    MatchLog_Printf(7, "Using SDL audio driver: %s\n", driver);
    MatchLog_Printf(7, "Requesting mixer parameters (%g, %d, %d, %d)...\n", g_sndFormat.rate, bits,
                    g_sndFormat.channels, g_sndChunkSize);
    if (Mix_OpenAudio((int)g_sndFormat.rate, AUDIO_S16LSB, g_sndFormat.channels, g_sndChunkSize) < 0) {
        g_libraryError = LIBERR_SOUND;
        MatchLog_Printf(3, "Couldn't open audio: %s\n", SDL_GetError());
        return 0;
    }
    Mix_QuerySpecEx(&freq, &format, &out_channels, &chunk_size);
    g_sndFormat.rate = (double)freq;
    g_sndFormat.channels = out_channels;
    g_sndChunkSize = chunk_size;
    if (format == AUDIO_U8) {
        out_bits = 8;
        g_sndFormat.format = AUDIO_FMT_U8;
    } else if (format == AUDIO_S16LSB) {
        out_bits = 16;
        g_sndFormat.format = AUDIO_FMT_S16;
    } else {
        return 0;
    }
    MatchLog_Printf(7, "Opened mixer with parameters (%g, %d, %d, %d)...\n", g_sndFormat.rate, out_bits,
                    out_channels, chunk_size);
    g_sndMixChannels = Mix_AllocateChannels(mix_channels);
    g_sndUnused346C = 0x7F;
    g_sndUnusedVolume = 0x7F;
    g_sndActive = 1;
    g_sndOpen = 1;
#ifdef MUGEN_STREAM_SOUND
    s_sound_thread = SDL_ThreadID();
#endif
    g_sndSlotCount = SOUND_SLOT_COUNT;
    g_sndSlots = calloc(SOUND_SLOT_COUNT, sizeof(SoundSlot));
    if (g_sndSlots == NULL) {
        g_outOfMemory = 1;
        g_libraryError = LIBERR_SOUND;
        return 0;
    }
    for (i = 0; i < SOUND_SLOT_COUNT; i++) {
        g_sndSlots[i].channel = -1;
    }
    g_sndResampleMethod = resample_method;
    if (resample_method == SND_RESAMPLE_LIBRESAMPLE) {
        resample_init(resample_quality == 0, resample_quality == 1);
        /* The original calls it through the resampler table (0x4F1890 + 4). */
        g_sndResampler = Resampler_Create(&g_sndFormat, g_sndChunkSize, &resample_quality);
    }
    g_libraryError = saved_error;
    return 1;
}

/*
 * 0x0046E730: closes the mixer. As in the original, g_sndResampler is freed
 * but left pointing to the freed block, and g_sndMixChannels keeps its value.
 */
void Sound_Deinit(void)
{
    if (g_sndOpen == 0) {
        return;
    }
#ifdef MUGEN_STREAM_SOUND
    Sound_Stop(-1);
#endif
    Mix_CloseAudio();
    if (g_sndResampler != NULL) {
        Resampler *r = g_sndResampler;
        if (r->quality != NULL) {
            free(r->quality);
        }
        free(r);
    }
    if (g_sndResampleMethod == SND_RESAMPLE_LIBRESAMPLE) {
        resample_deinit();
    }
    memset(&g_sndFormat, 0, sizeof(g_sndFormat));
    g_sndOpen = 0;
    g_sndSlotCount = 0;
    if (g_sndSlots != NULL) {
        free(g_sndSlots);
        g_sndSlots = NULL;
    }
    g_sndActive = 0;
}

/*
 * 0x0046E7C0: an empty sound bank with room for capacity sounds.
 *
 * Quirk: when the map cannot be created, Snd_Free dereferences the NULL map.
 */
Snd *Snd_Create(int capacity)
{
    Snd *snd = calloc(1, sizeof(Snd));

    if (snd == NULL) {
        g_outOfMemory = 1;
        return NULL;
    }
    snd->map = KeyedArray_Create(capacity, sizeof(SndEntry));
    if (snd->map == NULL) {
        Snd_Free(snd);
        return NULL;
    }
    return snd;
}

/*
 * 0x0046E810: adds chunk as sound group,number. The original's result test
 * is ((index != -1) != -1), so it always returns 1.
 */
int Snd_Add(Snd *snd, int group, int number, struct Mix_Chunk *chunk)
{
    SndEntry e = {0};
    int added;

    e.unused_00 = 1;
    e.type = SND_ENTRY_CHUNK;
    e.unused_08 = 0;
    e.chunk = chunk;
    added = KeyedArray_Add(snd->map, &e, group, number) != -1;
    return added != -1;
}

/* 0x0046E870: frees a sound bank and its chunks (NULL is ignored). */
void Snd_Free(Snd *snd)
{
    KeyedArray *map;

    if (snd == NULL) {
        return;
    }
#ifdef MUGEN_STREAM_SOUND
    /* The precache worker can evict a bank. Keep slot and sample-cache changes on the game thread. */
    if (snd->source && g_sndOpen && SDL_ThreadID() != s_sound_thread) {
        pthread_mutex_lock(&s_retired_banks_mutex);
        snd->retired_next = s_retired_banks;
        s_retired_banks = snd;
        pthread_mutex_unlock(&s_retired_banks_mutex);
        return;
    }
    if (snd->source) {
        for (int i = 0; i < g_sndSlotCount; ++i) {
            SoundSlot *slot = &g_sndSlots[i];
            if (slot->entry && slot->entry->bank == snd) {
                if (slot->channel != -1) Mix_HaltChannel(slot->channel);
                Sound_FreeVoice(slot->voice);
                slot->voice = NULL;
                slot->entry = NULL;
                slot->chunk = NULL;
                slot->channel = slot->owner = -1;
            }
        }
    }
#endif
    map = snd->map;
    if (!map) { free(snd); return; }
    if (map->count != 0) {
        /* Inlined iteration over the used elements (0x466990 / 0x4669B0). */
        int i = map->first;
        SndEntry *e;

        map->iter = i;
        e = snd_entry(map, i);
        while (e != NULL) {
            if (e->type == SND_ENTRY_CHUNK && e->chunk != NULL) {
#ifdef MUGEN_STREAM_SOUND
                if (e->bank) {
                    Snd_FreeCached(e);
                } else
#endif
                {
                    Mix_Chunk *chunk = e->chunk;
                    if (!chunk->allocated) free(chunk->abuf);
                    Mix_FreeChunk(chunk);
                }
            }
            i = map->iter;
            if (i >= map->last) {
                break;
            }
            do {
                i++;
            } while (map->slots[i].used == 0);
            map->iter = i;
            e = snd_entry(map, i);
        }
    }
    if (map->data != NULL) {
        free(map->data);
    }
    if (map->slots != NULL) {
        free(map->slots);
    }
    free(map);
#ifdef MUGEN_STREAM_SOUND
    Stream_Close(snd->source);
#endif
    free(snd);
}

/*
 * 0x0046E920: first slot that is not reserved and not playing, or -1.
 * g_sndActive is checked again on every iteration (the original reloads it
 * after each Mix_Playing call).
 */
int Sound_FindFreeSlot(void)
{
    int i;

    if (g_sndActive != 1) {
        return -1;
    }
    for (i = 0; i < g_sndSlotCount; i++) {
        if (g_sndActive != 1) {
            return i;
        }
        if (g_sndSlots[i].reserved == 0) {
            int channel = g_sndSlots[i].channel;
            if (channel == -1 || Mix_Playing(channel) == 0) {
                return i;
            }
        }
    }
    return -1;
}

static int Sound_StartSlot(SoundSlot *slot)
{
#ifdef MUGEN_STREAM_SOUND
    if (slot->voice) {
        Mix_HaltChannel(slot->channel);
        Sound_FreeVoice(slot->voice);
        slot->voice = NULL;
    }
    if (slot->entry && Snd_ShouldStream(slot->entry)) {
        slot->voice = Sound_StartVoice(slot->entry, slot->loop);
        if (slot->voice) {
            int channel = Mix_PlayChannelStream(slot->channel, Sound_ReadVoice, slot->voice);
            if (channel != -1) return channel;
            Sound_FreeVoice(slot->voice);
            slot->voice = NULL;
        }
        slot->chunk = Snd_GetChunk(slot->entry);
    }
#endif
    if (!slot->chunk) return -1;
    return Mix_PlayChannelTimed(slot->channel, slot->chunk, slot->loop ? -1 : 0, -1);
}

/* 0x0046E990: plays the requested sound and applies its volume for this play. */
int Sound_PlayOnSlot(int slot, Snd *snd, int group, int number, double volume)
{
    if (g_sndActive != 1) {
        return -1;
    }
    int channel = Sound_PrepareSlot(slot, snd, group, number);
    if (channel == -1) {
        return -1;
    }
    Mix_Volume(channel, g_sndMuted ? 0 : (int)(volume * SOUND_VOLUME_SCALE));
    return Sound_StartSlot(&g_sndSlots[slot]);
}

/*
 * 0x0046EA50: gives slot the chunk of sound group,number and a mixer
 * channel (halting what it played), at 50% volume, centred and not looped.
 * Returns the channel, or -1.
 */
int Sound_PrepareSlot(int slot, Snd *snd, int group, int number)
{
    KeyedArray *map;
    SndEntry *e;
    int index;
    int channel;

    if (g_sndActive != 1) {
        return -1;
    }
    Sound_ReleaseStopped();
    map = snd->map;
    index = KeyedArray_Find(map, group, number);
    if (index == -1) {
        return -1;
    }
    e = snd_entry(map, index);
    if (e == NULL) {
        return -1;
    }
    SoundSlot *play = &g_sndSlots[slot];
    channel = play->channel;
    if (channel == -1) {
        channel = Sound_FindFreeChannel();
        if (channel == -1) {
            return -1;
        }
    }
#ifdef MUGEN_STREAM_SOUND
    int stream = Snd_ShouldStream(e);
    Mix_Chunk *chunk = stream ? NULL : Snd_GetChunk(e);
    if (!stream && !chunk) return -1;
#else
    Mix_Chunk *chunk = e->chunk;
#endif
    if (play->channel != -1) Mix_HaltChannel(channel);
    play->channel = channel;
    play->chunk = chunk;
#ifdef MUGEN_STREAM_SOUND
    Sound_FreeVoice(play->voice);
    play->voice = NULL;
    play->entry = e->bank ? e : NULL;
#endif
    Sound_SetSlotVolume(slot, 50.0);
    Sound_SetSlotPan(slot, 0);
    /* Inlined Sound_SetSlotLoop(slot, 0). */
    if (g_sndActive == 1 && g_sndSlots[slot].channel != -1) {
        g_sndSlots[slot].loop = 0;
    }
    return channel;
}

/* 0x0046EB20: starts the sound prepared on slot. */
void Sound_PlaySlot(int slot)
{
    int channel;

    if (g_sndActive != 1) {
        return;
    }
    channel = g_sndSlots[slot].channel;
    if (channel == -1) {
        return;
    }
    Mix_Volume(channel, g_sndMuted != 0 ? 0 : g_sndSlots[slot].mix_volume);
    Sound_StartSlot(&g_sndSlots[slot]);
}

/* 0x0046EB80: sets the volume of slot (percent, clamped to 0..100; NaN is kept). */
void Sound_SetSlotVolume(int slot, double volume)
{
    SoundSlot *s;
    double v;
    int mix_volume;

    if (g_sndActive != 1) {
        return;
    }
    if (volume > 100.0) {
        v = 100.0;
    } else if (volume < 0.0) {
        v = 0.0;
    } else {
        v = volume;
    }
    s = &g_sndSlots[slot];
    s->volume = v;
    mix_volume = (int)(v * SOUND_VOLUME_SCALE);
    s->mix_volume = mix_volume;
    if (s->channel != -1) {
        Mix_Volume(s->channel, g_sndMuted != 0 ? 0 : mix_volume);
    }
}

/* 0x0046EBF0: re-applies the slot volumes (or silence while muted) to the playing channels. */
void Sound_RestoreVolumes(void)
{
    int i;

    for (i = 0; i < g_sndSlotCount; i++) {
        int channel = g_sndSlots[i].channel;
        if (channel != -1 && Mix_Playing(channel) != 0) {
            Mix_Volume(channel, g_sndMuted != 0 ? 0 : g_sndSlots[i].mix_volume);
        }
    }
}

/*
 * 0x0046EC50: pans slot; pan is -127 (left) .. 127 (right), mirrored by
 * g_stereoDirection. Quirk: a right level of 0xFE becomes 0xFF.
 */
void Sound_SetSlotPan(int slot, int pan)
{
    int right;
    int channel;

    if (g_sndActive != 1) {
        return;
    }
    right = g_stereoDirection * pan + SOUND_PAN_CENTER;
    if (right >= 0xFE) {
        right = 0xFF;
    } else if (right < 0) {
        right = 0;
    }
    channel = g_sndSlots[slot].channel;
    if (channel != -1) {
        Mix_SetPanning(channel, (Uint8)(0xFF - right), (Uint8)right);
    }
}

/* 0x0046ECA0 */
void Sound_SetSlotLoop(int slot, int loop)
{
    if (g_sndActive == 1 && g_sndSlots[slot].channel != -1) {
        g_sndSlots[slot].loop = loop;
    }
}

/* 0x0046ECC0: frees the slots whose sound has finished. */
void Sound_ReleaseStopped(void)
{
    int i;

#ifdef MUGEN_STREAM_SOUND
    Snd_FreeRetired();
#endif
    if (g_sndActive != 1) {
        return;
    }
    for (i = 0; i < g_sndSlotCount; i++) {
        int channel = g_sndSlots[i].channel;
        if (channel != -1 && g_sndSlots[i].reserved == 0 && Mix_Playing(channel) == 0) {
#ifdef MUGEN_STREAM_SOUND
            Sound_FreeVoice(g_sndSlots[i].voice);
            g_sndSlots[i].voice = NULL;
            g_sndSlots[i].entry = NULL;
#endif
            g_sndSlots[i].channel = -1;
            g_sndSlots[i].owner = -1;
            g_sndSlots[i].chunk = NULL;
        }
    }
#ifdef MUGEN_STREAM_SOUND
    Snd_TrimCache(0);
#endif
}

/*
 * 0x0046ED30: plays sound group,number of snd for owner id (-1: any free
 * slot) at volume percent. Returns the slot, or -1.
 */
int Sound_Play(int id, Snd *snd, int group, int number, double volume)
{
    int slot;

    if (g_sndActive != 1) {
        return -1;
    }
    slot = Sound_GetSlot(id);
    if (slot != -1) {
        if (Sound_PlayOnSlot(slot, snd, group, number, volume) == -1) {
            return -1;
        }
        g_sndSlots[slot].owner = id;
    }
    return slot;
}

/* 0x0046ED90: like Sound_Play, but only prepares the slot (see Sound_PlaySlot). */
int Sound_Prepare(int id, Snd *snd, int group, int number)
{
    int slot;

    if (g_sndActive != 1) {
        return -1;
    }
    slot = Sound_GetSlot(id);
    if (slot != -1) {
        if (Sound_PrepareSlot(slot, snd, group, number) == -1) {
            return -1;
        }
        g_sndSlots[slot].owner = id;
    }
    return slot;
}

/*
 * 0x0046EDE0: stops the sound of owner id, or every channel for -1.
 * Quirk: the slot's owner becomes 0, not -1.
 */
void Sound_Stop(int id)
{
    int slot;

    if (g_sndActive != 1) {
        return;
    }
    if (id == -1) {
        Mix_HaltChannel(-1);
#ifdef MUGEN_STREAM_SOUND
        Sound_ReleaseStopped();
#endif
        return;
    }
    slot = Sound_FindSlot(id);
    if (slot != -1) {
        SoundSlot *s = &g_sndSlots[slot];
        s->owner = 0;
        if (s->channel != -1) {
            Mix_HaltChannel(s->channel);
        }
#ifdef MUGEN_STREAM_SOUND
        Sound_ReleaseStopped();
#endif
    }
}

void Sound_StopAllExcept(int owner)
{
    if (g_sndActive != 1) return;
    int slot = Sound_FindSlot(owner);
    int keep = slot < 0 ? -1 : g_sndSlots[slot].channel;
    if (keep < 0 || !Mix_Playing(keep)) {
        Mix_HaltChannel(-1);
        return;
    }
    for (int channel = 0; channel < g_sndMixChannels; ++channel)
        if (channel != keep) Mix_HaltChannel(channel);
}

/* 0x0046EE30: 1 if owner id has a sound playing; -1 when sound is inactive. */
int Sound_IsPlaying(int id)
{
    int i;

    if (g_sndActive != 1) {
        return -1;
    }
    if (id == -1) {
        return 0;
    }
    for (i = 0; i < g_sndSlotCount; i++) {
        if (g_sndSlots[i].owner == id) {
            int channel = g_sndSlots[i].channel;
            if (channel == -1) {
                return 0;
            }
            return Mix_Playing(channel) != 0;
        }
    }
    return 0;
}

/* 0x0046EE90: slot of owner id, or -1. */
int Sound_FindSlot(int id)
{
    int i;

    if (g_sndActive != 1 || id == -1) {
        return -1;
    }
    for (i = 0; i < g_sndSlotCount; i++) {
        if (g_sndSlots[i].owner == id) {
            return i;
        }
    }
    return -1;
}

/* 0x0046EEC0: slot of owner id, else a free slot (Sound_FindFreeSlot). */
int Sound_GetSlot(int id)
{
    int i;

    if (g_sndActive == 1 && id != -1) {
        for (i = 0; i < g_sndSlotCount; i++) {
            if (g_sndSlots[i].owner == id) {
                return i;
            }
        }
    }
    return Sound_FindFreeSlot();
}

/* 0x0046EF00: first mixer channel that is not playing, or -1. */
int Sound_FindFreeChannel(void)
{
    int i;

    for (i = 0; i < g_sndMixChannels; i++) {
        if (Mix_Playing(i) == 0) {
            return i;
        }
    }
    return -1;
}

/*
 * 0x0046EF30: loads a .snd bank, or a .wav as sound 0,0. With [Misc]
 * BufferedRead the file is read into memory first.
 *
 * Quirks kept: other file types return NULL without closing the stream; a
 * .wav that fails to decode still yields an (empty) bank, and its status is
 * left uninitialised when Snd_DecodeWav does not set it.
 */
Snd *Snd_Load(const char *path)
{
    Stream *s;
    Snd *snd;
    int status;
    struct Mix_Chunk *chunk;

    if (g_sndBufferedRead == 0) {
        s = Stream_OpenFile(path, "rb");
        if (s == NULL) {
            return NULL;
        }
    } else {
        FILE *fp = fopen(path, "rb");
        long pos, size;
        void *buf;

        if (fp == NULL) {
            return NULL;
        }
        pos = ftell(fp);
        fseek(fp, 0, SEEK_END);
        size = ftell(fp);
        fseek(fp, pos, SEEK_SET);
        buf = malloc(size);
        /* fread returns 0 or 1 here, never -1: read errors go unnoticed. */
        if (buf == NULL || fread(buf, size, 1, fp) == (size_t)-1) {
            fclose(fp);
            return NULL;
        }
        fclose(fp);
        s = Stream_OpenMemory(buf, size);
        if (s == NULL) {
            free(buf);
            return NULL;
        }
        s->owns_buf = 1;
    }
    Stream_Seek(s, 0, SEEK_SET);
    switch (File_GetType(path)) {
    case FILETYPE_WAV:
        snd = Snd_Create(1);
        if (snd == NULL) {
            Stream_Close(s);
            return NULL;
        }
        chunk = Snd_DecodeWav(s, &status);
        if (chunk == NULL) {
            MatchLog_Printf(5, "Error loading wave file <%s>: %s\n", path, Wav_StrError(status));
        } else if (!Snd_Add(snd, 0, 0, chunk)) {
            Stream_Close(s);
            Snd_Free(snd);
            return NULL;
        }
        Stream_Close(s);
        return snd;
    case FILETYPE_SND:
        snd = Snd_Parse(s, &status);
        if (snd == NULL) {
            Stream_Close(s);
            return NULL;
        }
        if (status == SND_ERR_IGNORED) {
            MatchLog_Printf(5, "Ignored error(s) while loading SND file: %s\n", path);
        } else if (status != SND_OK) {
            MatchLog_Printf(5, "Invalid status code %d returned while loading SND file (engine's fault): %s\n",
                            status, path);
        }
        Stream_Close(s);
        return snd;
    default:
        return NULL;
    }
}

/* 0x0046F120: decodes the WAV data of s with the configured resample method (NULL for unknown methods). */
struct Mix_Chunk *Snd_DecodeWav(Stream *s, int *status)
{
    if (g_sndResampleMethod == SND_RESAMPLE_SDL) {
        return Snd_DecodeWavSDL(s, status);
    }
    if (g_sndResampleMethod == SND_RESAMPLE_LIBRESAMPLE) {
        return Snd_DecodeWavResampled(s, status);
    }
    return NULL;
}

/*
 * 0x0046F150: decodes the WAV data of s to the mixer format with the WAV
 * reader and g_sndResampler. Sets *status on the failures the WAV reader
 * reports (and to 0 for an empty sound), but not on success.
 *
 * The output buffer holds ceil(frames * ratio) + 2 * ceil(ratio) frames;
 * reaching that size logs a warning, which repeats forever if the resampler
 * still has output (as in the original).
 */
struct Mix_Chunk *Snd_DecodeWavResampled(Stream *s, int *status)
{
    long start = Stream_Tell(s);
    WavInfo info;
    int err;
    double ratio;
    WavReader *reader;
    unsigned int in_frame, out_frame;
    unsigned int estimate, capacity;
    unsigned int written = 0;
    unsigned int last = 0;          /* frames of the last read from the resampler or the WAV reader */
    unsigned char *out_buf, *in_buf;
    ResamplerSession *session;
    int state;
    unsigned int size;
    void *data;

    err = Wav_ReadInfo(s, &info);
    if (err != WAV_OK) {
        if (status != NULL) {
            *status = err;
        }
        return NULL;
    }
    if (info.frames == 0) {
        struct Mix_Chunk *chunk = Mix_QuickLoad_RAW(NULL, 0);
        if (status != NULL) {
            *status = WAV_OK;
        }
        return chunk;
    }
    ratio = g_sndFormat.rate / info.format.rate;
    reader = WavReader_Open(&info, s, &err);
    if (reader == NULL) {
        if (status != NULL) {
            *status = err;
        }
        return NULL;
    }
    in_frame = (unsigned int)Wav_FrameSize(info.format.format, info.format.channels);
    out_frame = (unsigned int)Wav_FrameSize(g_sndFormat.format, g_sndFormat.channels);
    estimate = (unsigned int)Ftol64(ceil((double)info.frames * ratio));
    capacity = (unsigned int)Ftol64((double)estimate + (ceil(ratio) + ceil(ratio)));
    out_buf = calloc(capacity, out_frame);
    if (out_buf == NULL) {
        g_outOfMemory = 1;
        wav_reader_close(reader);
        return NULL;
    }
    /* Not checked for NULL in the original; it is NULL when libresample cannot open a session
     * (the Android stub, D-003: resample_open returns NULL). The sound is then not loaded and
     * the caller carries on, as for any WAV that cannot be decoded. */
    session = g_sndResampler->begin(g_sndResampler, &info);
    if (session == NULL) {
        wav_reader_close(reader);
        free(out_buf);
        if (status != NULL) {
            *status = WAV_ERR_UNKNOWN;
        }
        return NULL;
    }
    in_buf = calloc(session->vtbl->in_block(session), in_frame);
    if (in_buf == NULL) {
        g_outOfMemory = 1;
        wav_reader_close(reader);
        free(out_buf);
        session->vtbl->close(session);
        return NULL;
    }
    state = session->vtbl->state(session);
    while (state != RESAMPLER_DONE && written <= capacity) {
        if (state == RESAMPLER_OUTPUT) {
            if (written == capacity) {
                MatchLog_Printf(3, "Warning: Resampled PCM data exceeds estimated length %u (engine's fault); "
                                "truncating...\n", capacity);
            } else {
                last = session->vtbl->read(session, out_buf + out_frame * written, capacity - written);
                written += last;
            }
        } else if (state == RESAMPLER_INPUT) {
            unsigned int need = session->vtbl->input_needed(session);
            unsigned int got = 0;
            while (got < need) {
                last = WavReader_Read(reader, need - got, in_buf + got * in_frame);
                if (last == 0) {
                    break;
                }
                got += last;
            }
            /* With need == 0, "last" still holds the previous count. */
            session->vtbl->write(session, in_buf, got, last == 0);
        }
        state = session->vtbl->state(session);
    }
    session->vtbl->close(session);
    wav_reader_close(reader);
    free(in_buf);
    Stream_Seek(s, start, SEEK_SET);
    size = out_frame * written;
    data = realloc(out_buf, size);
    if (data == NULL) {
        return NULL;
    }
    return Mix_QuickLoad_RAW(data, size);
}

/*
 * 0x0046F520: decodes the WAV data of s with SDL_mixer, retrying with a
 * cleaned-up copy (Snd_RepairWav) when SDL rejects it. Only file and plain
 * memory streams are supported. *status is 0 even when SDL fails both times.
 *
 * Quirks kept: the first RWops leaks when the repaired copy is used, and
 * both leak when the copy cannot be made; the RWops of the copy is freed
 * after its stream is closed.
 */
struct Mix_Chunk *Snd_DecodeWavSDL(Stream *s, int *status)
{
    long start = Stream_Tell(s);
    SDL_RWops *rw;
    Mix_Chunk *chunk;

    if (s->type == STREAM_FILE) {
        rw = SDL_RWFromFP(s->fp, 0);
    } else if (s->type == STREAM_MEMORY) {
        int offset = (int)(s->pos - s->begin);
        long size = Stream_GetSize(s);
        rw = SDL_RWFromMem(s->pos, size - offset);
    } else {
        goto fail;
    }
    if (rw == NULL) {
        goto fail;
    }
    chunk = Mix_LoadWAV_RW(rw, 0);
    if (chunk == NULL) {
        Stream *fixed = Snd_RepairWav(s);
        if (fixed == NULL) {
            goto fail;
        }
        rw = Stream_ToSDLRWops(fixed);
        if (rw == NULL) {
            goto fail;
        }
        chunk = Mix_LoadWAV_RW(rw, 0);
        Stream_Close(fixed);
    }
    SDL_FreeRW(rw);
    Stream_Seek(s, start, SEEK_SET);
    if (status != NULL) {
        *status = WAV_OK;
    }
    return chunk;

fail:
    if (status != NULL) {
        *status = WAV_ERR_UNKNOWN;
    }
    return NULL;
}

/*
 * 0x0046F620: reads a .snd bank from s. *status gets SND_OK, SND_ERR_IGNORED
 * when some sounds could not be decoded (they are logged and skipped), or
 * SND_ERR_FAILED with a NULL result.
 */
Snd *Snd_Parse(Stream *s, int *status)
{
    SndFileHeader header;
    SndSubHeader sub;
    Snd *snd = NULL;
    int result = SND_OK;
    int wav_status = 0;
    long start = Stream_Tell(s);
    int offset;
    int i;

    if (Stream_Read(&header, sizeof(header), 1, s) != 1 || strcmp(header.signature, SND_SIGNATURE) != 0) {
        goto fail;
    }
    snd = Snd_Create(header.count);
    if (snd == NULL) {
        goto fail;
    }
    offset = header.first;
    for (i = 0; i < header.count; i++) {
        unsigned char *buf;
        Stream *ms;
        struct Mix_Chunk *chunk;

        Stream_Seek(s, offset + start, SEEK_SET);
        if (Stream_Read(&sub, sizeof(sub), 1, s) != 1) {
            goto fail;
        }
        buf = malloc(sub.size);
        if (buf == NULL) {
            goto fail;
        }
        /* Never -1: a short read goes unnoticed. */
        if (Stream_Read(buf, sub.size, 1, s) == (size_t)-1 || (ms = Stream_OpenMemory(buf, sub.size)) == NULL) {
            free(buf);
            goto fail;
        }
        ms->owns_buf = 1;
        chunk = Snd_DecodeWav(ms, &wav_status);
        if (chunk == NULL) {
            MatchLog_Printf(5, "ERROR loading wave file %d, %d: %s\n", sub.group, sub.number,
                            Wav_StrError(wav_status));
            result = SND_ERR_IGNORED;
        }
        Stream_Close(ms);
        if (chunk != NULL && !Snd_Add(snd, sub.group, sub.number, chunk)) {
            goto fail;
        }
        offset = sub.next;
    }
    Stream_Seek(s, start, SEEK_SET);
    if (status != NULL) {
        *status = result;
    }
    return snd;

fail:
    Snd_Free(snd);
    if (status != NULL) {
        *status = SND_ERR_FAILED;
    }
    return NULL;
}

/*
 * 0x0046F860: copies the WAV data of s into a new memory stream with only
 * the RIFF header, the "fmt " chunk and the "data" chunk, adding one frame of
 * silence when there is no sample data. NULL for non-PCM data or on errors.
 *
 * Quirks kept: the Wav_ReadInfo result is ignored, so after a failure the
 * (uninitialised) info decides; without a "fmt " chunk its offset and size
 * become the file size; the silent U8 frame is always two bytes, one past
 * the buffer for mono.
 */
Stream *Snd_RepairWav(Stream *s)
{
    unsigned char *data = NULL;
    int file_size = Stream_GetSize(s);
    int pad = 0;
    long start = Stream_Tell(s);
    WavInfo info;
    int pos;
    int fmt_off = file_size;
    unsigned int fmt_len = (unsigned int)file_size;
    unsigned int id, len;
    unsigned int total;
    unsigned int at;
    Stream *out;

    Wav_ReadInfo(s, &info);
    if (info.format_tag != WAV_TAG_PCM) {
        return NULL;
    }
    Stream_Seek(s, 12, SEEK_SET);
    for (pos = 12; pos < file_size;) {
        /* Every iteration reads both ids, even when the first read fails. */
        int r1 = Stream_ReadU32(s, &id);
        int r2 = Stream_ReadU32(s, &len);
        if (r1 != 0 || r2 != 0) {
            goto fail;
        }
        if (id == RIFF_ID_FMT) {
            fmt_off = pos + 8;
            fmt_len = len;
            break;
        }
        /* Inlined Stream_Seek(s, len, SEEK_CUR). */
        Stream_Seek(s, (long)len, SEEK_CUR);
        pos = (int)len + pos + 8;
        if (pos % 2 == 1) {
            Stream_Seek(s, 1, SEEK_CUR);
            pos++;
        }
    }
    total = info.data_size + fmt_len + 0x1C;
    if (info.frames == 0) {
        pad = 1;
        total += Wav_FrameSize(info.format.format, info.format.channels);
    }
    data = malloc(total);
    if (data == NULL) {
        return NULL;
    }
    out = Stream_OpenMemory(data, total);
    if (out == NULL) {
        goto fail;
    }
    out->owns_buf = 1;
    ((unsigned int *)data)[0] = RIFF_ID_RIFF;
    ((unsigned int *)data)[1] = total - 8;
    ((unsigned int *)data)[2] = RIFF_ID_WAVE;
    Stream_Seek(s, fmt_off - 8, SEEK_SET);
    Stream_Read(data + 12, 1, fmt_len + 8, s);
    Stream_Seek(s, info.data_offset, SEEK_SET);
    at = fmt_len + 0x14;
    *(unsigned int *)(data + at + 4) =
        (pad ? (unsigned int)Wav_FrameSize(info.format.format, info.format.channels) : 0) + info.data_size;
    *(unsigned int *)(data + at) = RIFF_ID_DATA;
    at += 8;
    Stream_Read(data + at, 1, info.data_size, s);
    at += info.data_size;
    if (pad) {
        if (info.format.format == AUDIO_FMT_U8) {
            data[at] = 0x80;
            data[at + 1] = 0x80;
        } else if (info.format.format == AUDIO_FMT_S16) {
            memset(data + at, 0, info.format.channels * 2);
        }
    }
    Stream_Seek(s, start, SEEK_SET);
    return out;

fail:
    Stream_Seek(s, start, SEEK_SET);
    if (data != NULL) {
        free(data);
    }
    return NULL;
}
