#pragma once
/* The C interface of the Kokoro engine package (0.100.0, "kokoro-engine"), version 1.
 *
 * The package holds libqbkokoro (engines/kokoro) with espeak-ng (text to phonemes, GPL-3.0-or-later, linked statically) and
 * its English and German data, and ONNX Runtime (the C API of the MIT-licensed library, opened with dlopen by the path the
 * program gives in qbkokoro_load_params::ort_library). The program has no link-time dependency on any of it: it opens libqbkokoro
 * with QLibrary (core/KokoroEngine.h) when Read Aloud reads with Kokoro, asks for qbkokoro_get_api(QBKOKORO_API_VERSION) and calls
 * through the struct of function pointers. Windows (qbkokoro.dll) and Android build the same source later.
 *
 * Versioning as QbAi.h: a newer library keeps every function of an older version at its place and adds new ones at the end;
 * `size` says how much of the struct there is, the parameter structs begin with their own `size` (set it to sizeof).
 *
 * Threads: one model per handle; all calls on one handle from one thread at a time. phonemize() is serialized inside the library
 * (espeak-ng keeps its state in globals); last_error() is per thread.
 *
 * Audio is handed over as memory only (mono float PCM in -1..1, 24000 Hz); nothing here writes a file. Texts are UTF-8. Error
 * texts are English and meant for a log or a detail line, not as the writer's message.
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define QBKOKORO_API_VERSION 1
#define QBKOKORO_LIBRARY_LINUX "libqbkokoro.so.1"
/* Android 0.100.0: Android keeps no version in a library's file name */
#define QBKOKORO_LIBRARY_ANDROID "libqbkokoro.so"
#define QBKOKORO_LIBRARY_WINDOWS "qbkokoro.dll"

enum qbkokoro_status {
    QBKOKORO_OK = 0,
    QBKOKORO_ERROR = -1,        /* see last_error() */
    QBKOKORO_CANCELLED = -2,    /* the cancel callback asked for it */
    QBKOKORO_BAD_ARGS = -4
};

typedef struct qbkokoro_model qbkokoro_model;   /* one loaded model with its voices */

struct qbkokoro_load_params {
    int size;                   /* sizeof(struct qbkokoro_load_params) */
    const char *model_path;     /* Kokoro's ONNX file (the int8 file of kokoro-onnx or the program's own export) */
    const char *voices_path;    /* the voices: a NumPy .npz file (one array of 510 x 1 x 256 floats per voice, entries stored, not compressed) */
    const char *espeak_data;    /* the folder of espeak-ng's data (the package's engine/espeak-ng-data) */
    const char *ort_library;    /* the full path of libonnxruntime (dlopen); OrtGetApiBase is called */
    int threads;                /* CPU threads of the computation; 0 = the library chooses (at most 4) */
};

struct qbkokoro_model_info {
    int size;                   /* sizeof(struct qbkokoro_model_info) */
    int sample_rate;            /* 24000 */
    int voices;                 /* voice_name(0 .. voices-1) */
    int64_t bytes;              /* the model file's size (the memory it takes is about 3 times that: the catalog's figure decides) */
};

struct qbkokoro_pcm {
    float *samples;             /* owned by the library: free_pcm() */
    int64_t count;
    int rate;
};

struct qbkokoro_synth_params {
    int size;                   /* sizeof(struct qbkokoro_synth_params) */
    const char *text;           /* one sentence or a short paragraph */
    const char *language;       /* "en" (American English), "de" (German) */
    const char *voice;          /* a voice_name() */
    float speed;                /* 1.0 = the model's pace; more is faster (0.5 .. 2.0); 0 = 1.0 */
    int (*cancel)(void *user);  /* not 0: stop (synthesize returns QBKOKORO_CANCELLED), checked between pieces */
    void *user;
};

struct qbkokoro_api {
    int version;                /* the version this struct was made for (what was asked) */
    int size;                   /* sizeof(struct qbkokoro_api) of the library */

    const char *(*engine_version)(void);   /* "qbkokoro 1; espeak-ng 1.51; ..." */
    const char *(*last_error)(void);       /* the last error of the calling thread ("" when none) */

    /* The phonemizer alone (the checks use it; no model is needed): the text as the model's phoneme string, i.e. espeak-ng's IPA
       of the language mapped to the symbols of Kokoro's vocabulary, punctuation kept, symbols the vocabulary does not have left
       out. *out gets the UTF-8 text (free_text). `espeak_data` is the data folder. */
    int (*phonemize)(const char *espeak_data, const char *language, const char *text, char **out);
    void (*free_text)(char *text);

    qbkokoro_model *(*load)(const struct qbkokoro_load_params *params);   /* NULL on failure (last_error) */
    void (*unload)(qbkokoro_model *model);                                /* NULL is allowed */
    int (*model_info)(qbkokoro_model *model, struct qbkokoro_model_info *out);
    const char *(*voice_name)(qbkokoro_model *model, int index);          /* NULL past the end */

    /* One sentence: text -> phonemes -> tokens (at most 510 per piece; a longer sentence is cut at spaces) -> model with the voice's
       style row (chosen by the token count) and the speed -> PCM in *out (free_pcm). */
    int (*synthesize)(qbkokoro_model *model, const struct qbkokoro_synth_params *params, struct qbkokoro_pcm *out);
    void (*free_pcm)(struct qbkokoro_pcm *pcm);
};

typedef const struct qbkokoro_api *(*qbkokoro_get_api_fn)(int version);
#if defined(QBKOKORO_BUILD)
#if defined(_WIN32)
__declspec(dllexport)
#else
__attribute__((visibility("default")))
#endif
const struct qbkokoro_api *qbkokoro_get_api(int version);
#endif

#ifdef __cplusplus
}
#endif
