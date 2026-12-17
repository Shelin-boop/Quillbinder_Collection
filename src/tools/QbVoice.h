#pragma once
/* The C interface of the package "voice-engine" (0.102.0, item 199), version 1: libqbvoice (engines/qbvoice, Rust), the engine of
 * Read Aloud's small voices: Pocket TTS (Kyutai) and Phonon (Gradium). Both run on the processor alone.
 *
 * The program has no link-time dependency on it: it opens the library with QLibrary (core/VoiceEngine.h) when a small voice
 * reads for the first time, asks for qbvoice_get_api(QBVOICE_API_VERSION) and calls through the struct of function pointers. Linux
 * has two files of it (with AVX2 and without: the program takes the one the processor can run). Windows and Android build the
 * same source later.
 *
 * Versioning as QbAi.h: a newer library keeps every function of an older version at its place and adds new ones at the end;
 * `size` says how much of the struct there is; the parameter structs begin with their own `size` (set it to sizeof).
 *
 * Threads: one model per handle; all calls on one handle from one thread at a time. last_error() is per thread.
 *
 * Audio is handed over as memory only (mono float PCM in -1..1); nothing here writes a file or reaches the network. Texts are
 * UTF-8. Error texts are English and meant for a log or a detail line, not as the writer's message.
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define QBVOICE_API_VERSION 1
#define QBVOICE_LIBRARY_LINUX "libqbvoice.so.1"
#define QBVOICE_LIBRARY_LINUX_AVX2 "libqbvoice-avx2.so.1"
#define QBVOICE_LIBRARY_ANDROID "libqbvoice.so"
#define QBVOICE_LIBRARY_WINDOWS "qbvoice.dll"
#define QBVOICE_LIBRARY_WINDOWS_AVX2 "qbvoice-avx2.dll"

enum qbvoice_status {
    QBVOICE_OK = 0,
    QBVOICE_ERROR = -1,        /* see last_error() */
    QBVOICE_CANCELLED = -2,    /* the cancel or the chunk callback asked for it */
    QBVOICE_BAD_ARGS = -4
};

typedef struct qbvoice_model qbvoice_model;   /* one loaded model with its voices */

struct qbvoice_load_params {
    int size;                   /* sizeof(struct qbvoice_load_params) */
    const char *family;         /* "pocket" (Pocket TTS) or "phonon" (Phonon) */
    const char *dir;            /* the model's folder: the weights (model.safetensors or model.q8.gguf), tokenizer.json,
                                   Phonon's config.json, and the voices: voice-<name>.safetensors */
    const char *language;       /* "en", "de", ... the language of the model */
    int threads;                /* CPU threads; 0 = the library chooses (counts for the first model only) */
};

struct qbvoice_model_info {
    int size;                   /* sizeof(struct qbvoice_model_info) */
    int sample_rate;            /* 24000 */
    int voices;                 /* voice_name(0 .. voices-1) */
};

struct qbvoice_pcm {
    float *samples;             /* owned by the library: free_pcm() */
    int64_t count;
    int rate;
};

struct qbvoice_synth_params {
    int size;                   /* sizeof(struct qbvoice_synth_params) */
    const char *text;           /* a sentence or a short paragraph */
    const char *voice;          /* a voice_name(); NULL: the first */
    float liveliness;           /* how lively: 1 = the model's own, less is evener, more is livelier (0.1 .. 3); 0 = 1 */
    int64_t seed;               /* >= 0: the same reading every time; -1: another one each time */
    int (*chunk)(const float *samples, int64_t count, void *user);   /* not NULL: the audio in pieces as it is made; 0 stops */
    int (*cancel)(void *user);  /* not NULL: not 0 stops (QBVOICE_CANCELLED) */
    void *user;
};

struct qbvoice_api {
    int version;                /* the version this struct was made for (what was asked) */
    int size;                   /* sizeof(struct qbvoice_api) of the library */

    const char *(*engine_version)(void);   /* "qbvoice 1.0.0 (ptts 0.8.4)" */
    const char *(*last_error)(void);       /* the last error of the calling thread ("" when none) */

    qbvoice_model *(*load)(const struct qbvoice_load_params *params);   /* NULL on failure (last_error) */
    void (*unload)(qbvoice_model *model);                               /* NULL is allowed */
    int (*model_info)(qbvoice_model *model, struct qbvoice_model_info *out);
    const char *(*voice_name)(qbvoice_model *model, int index);         /* NULL past the end */

    /* One text: with `chunk` in pieces (out may be NULL), else all of it in *out (free_pcm). */
    int (*synthesize)(qbvoice_model *model, const struct qbvoice_synth_params *params, struct qbvoice_pcm *out);
    void (*free_pcm)(struct qbvoice_pcm *pcm);
};

typedef const struct qbvoice_api *(*qbvoice_get_api_fn)(int version);

#ifdef __cplusplus
}
#endif
