/*
 * Better SoundCloud core — C ABI contract (draft, v1)
 * Единственная граница между core/ и apps/*.
 * Все строки — UTF-8; владение буферами явно указано в функциях.
 */
#ifndef SOUNDCORE_H
#define SOUNDCORE_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SOUNDCORE_ABI_VERSION 1u
#define SOUNDCORE_ERROR_MESSAGE_MAX 512u

typedef struct soundcore_handle soundcore_handle_t;

/* ---------- Errors ---------- */

typedef enum soundcore_status {
  SOUNDCORE_OK = 0,
  SOUNDCORE_ERR_INVALID_ARG = 1,
  SOUNDCORE_ERR_ABI_MISMATCH = 2,
  SOUNDCORE_ERR_NOT_INITIALIZED = 3,
  SOUNDCORE_ERR_AUTH = 4,
  SOUNDCORE_ERR_NETWORK = 5,
  SOUNDCORE_ERR_STREAM = 6,
  SOUNDCORE_ERR_DECODE = 7,
  SOUNDCORE_ERR_OUTPUT = 8,
  SOUNDCORE_ERR_CACHE = 9,
  SOUNDCORE_ERR_DSP = 10,
  SOUNDCORE_ERR_INTERNAL = 11
} soundcore_status_t;

/* Стабильный код ошибки для события Error; сообщение — человекочитаемое. */
typedef struct soundcore_error {
  soundcore_status_t status;
  int32_t code;                 /* стабильный подкод, не зависит от локали */
  bool recoverable;
  char message[SOUNDCORE_ERROR_MESSAGE_MAX];
} soundcore_error_t;

/* ---------- Secure store adapter (реализует приложение) ---------- */

typedef struct soundcore_secure_store {
  void *user_data;
  /* Возвращает 0 при успехе; buf/len — выходной буфер, *out_len — фактическая длина. */
  int32_t (*get)(void *user_data, const char *key, uint8_t *buf, size_t cap, size_t *out_len);
  int32_t (*set)(void *user_data, const char *key, const uint8_t *data, size_t len);
  int32_t (*clear)(void *user_data, const char *key);
} soundcore_secure_store_t;

/* ---------- Lifecycle ---------- */

typedef struct soundcore_config {
  uint32_t abi_version;          /* = SOUNDCORE_ABI_VERSION */
  const char *app_data_dir;      /* UTF-8, каталог для кэша/БД */
  soundcore_secure_store_t secure_store; /* обязателен для сохранения токена */
  uint32_t ring_capacity_frames; /* например, 16384; 0 => значение по умолчанию */
  uint32_t event_queue_capacity;
} soundcore_config_t;

soundcore_status_t soundcore_create(const soundcore_config_t *config,
                                    soundcore_handle_t **out_handle,
                                    soundcore_error_t *out_error);
void soundcore_destroy(soundcore_handle_t *handle);

/* ---------- Auth ---------- */

/* Сохраняет токен в переданном SecureStore после успешной проверки /me. */
soundcore_status_t soundcore_auth_set_token(soundcore_handle_t *handle,
                                            const char *oauth_token,
                                            soundcore_error_t *out_error);
soundcore_status_t soundcore_auth_validate(soundcore_handle_t *handle,
                                           soundcore_error_t *out_error);
void soundcore_auth_clear(soundcore_handle_t *handle);

/* ---------- SoundCloud API ---------- */

typedef struct soundcore_page_request {
  uint32_t limit;                /* 1..200; 0 => по умолчанию */
  const char *cursor;            /* NULL для первой страницы */
  const char *query;             /* только для search */
} soundcore_page_request_t;

/* Результаты возвращаются как JSON-строка, выделенная ядром; освобождать soundcore_string_free. */
soundcore_status_t soundcore_fetch_feed(soundcore_handle_t *handle,
                                        const soundcore_page_request_t *req,
                                        char **out_json,
                                        soundcore_error_t *out_error);
soundcore_status_t soundcore_fetch_search(soundcore_handle_t *handle,
                                          const soundcore_page_request_t *req,
                                          char **out_json,
                                          soundcore_error_t *out_error);
soundcore_status_t soundcore_fetch_track(soundcore_handle_t *handle,
                                         const char *track_id,
                                         char **out_json,
                                         soundcore_error_t *out_error);
soundcore_status_t soundcore_fetch_playlists(soundcore_handle_t *handle,
                                             char **out_json,
                                             soundcore_error_t *out_error);
soundcore_status_t soundcore_fetch_playlist(soundcore_handle_t *handle,
                                            const char *playlist_id,
                                            char **out_json,
                                            soundcore_error_t *out_error);
soundcore_status_t soundcore_set_like(soundcore_handle_t *handle,
                                      const char *track_id,
                                      bool liked,
                                      soundcore_error_t *out_error);
soundcore_status_t soundcore_fetch_likes(soundcore_handle_t *handle,
                                         const soundcore_page_request_t *req,
                                         char **out_json,
                                         soundcore_error_t *out_error);
void soundcore_string_free(char *s);

/* ---------- Local library ---------- */

soundcore_status_t soundcore_local_add(soundcore_handle_t *handle,
                                       const char *path_utf8,
                                       soundcore_error_t *out_error);
soundcore_status_t soundcore_local_remove(soundcore_handle_t *handle,
                                          const char *item_id,
                                          soundcore_error_t *out_error);
soundcore_status_t soundcore_local_list(soundcore_handle_t *handle,
                                        char **out_json,
                                        soundcore_error_t *out_error);

/* ---------- Playback commands ---------- */

typedef enum soundcore_source {
  SOUNDCORE_SOURCE_SOUNDCLOUD = 0,
  SOUNDCORE_SOURCE_LOCAL = 1
} soundcore_source_t;

soundcore_status_t soundcore_play_track(soundcore_handle_t *handle,
                                        soundcore_source_t source,
                                        const char *track_id_or_path,
                                        soundcore_error_t *out_error);
soundcore_status_t soundcore_pause(soundcore_handle_t *handle);
soundcore_status_t soundcore_resume(soundcore_handle_t *handle);
soundcore_status_t soundcore_stop(soundcore_handle_t *handle);
soundcore_status_t soundcore_seek_ms(soundcore_handle_t *handle, uint64_t position_ms);
soundcore_status_t soundcore_set_queue(soundcore_handle_t *handle,
                                       const char *track_ids_json,
                                       int32_t start_index,
                                       soundcore_error_t *out_error);

/* ---------- Audio output negotiation ---------- */

typedef enum soundcore_sample_format {
  SOUNDCORE_FMT_UNKNOWN = 0,
  SOUNDCORE_FMT_F32 = 1,
  SOUNDCORE_FMT_S16 = 2,
  SOUNDCORE_FMT_S24 = 3,
  SOUNDCORE_FMT_S32 = 4
} soundcore_sample_format_t;

typedef enum soundcore_output_backend {
  SOUNDCORE_BACKEND_NONE = 0,
  SOUNDCORE_BACKEND_WASAPI_SHARED = 1,
  SOUNDCORE_BACKEND_WASAPI_EXCLUSIVE = 2,
  SOUNDCORE_BACKEND_PIPEWIRE = 3,
  SOUNDCORE_BACKEND_ALSA = 4,
  SOUNDCORE_BACKEND_USB_DAC = 5,
  SOUNDCORE_BACKEND_ANDROID_TRACK = 6,
  SOUNDCORE_BACKEND_ANDROID_AAUDIO = 7
} soundcore_output_backend_t;

typedef struct soundcore_output_format {
  uint32_t sample_rate;
  uint16_t channels;
  soundcore_sample_format_t sample_format;
} soundcore_output_format_t;

/* Приложение сообщает ядру, какой формат/режим оно реально открыло. */
soundcore_status_t soundcore_output_opened(soundcore_handle_t *handle,
                                           soundcore_output_backend_t backend,
                                           const soundcore_output_format_t *actual,
                                           bool bit_perfect,
                                           const char *device_name,
                                           soundcore_error_t *out_error);
void soundcore_output_closed(soundcore_handle_t *handle);

/* ---------- Audio pull (вызывается из platform audio callback) ---------- */

/*
 * Копирует до frame_capacity кадров interleaved PCM в out_pcm.
 * RT-требования: без аллокаций, без блокировок, без syscalls.
 * Возвращает число скопированных кадров; при underrun остаток заполняется тишиной
 * и выставляется *out_underrun = true.
 */
uint32_t soundcore_pull_pcm(soundcore_handle_t *handle,
                            float *out_pcm,
                            uint32_t frame_capacity,
                            uint32_t channels,
                            bool *out_underrun);

/* Параметры DSP (atomic snapshot; можно вызывать из UI-потока). */
soundcore_status_t soundcore_dsp_apply_json(soundcore_handle_t *handle,
                                            const char *preset_json,
                                            soundcore_error_t *out_error);
soundcore_status_t soundcore_dsp_set_bypass(soundcore_handle_t *handle,
                                            bool bypassed,
                                            uint32_t ramp_ms);
soundcore_status_t soundcore_dsp_get_active_json(soundcore_handle_t *handle,
                                                 char **out_json);
soundcore_status_t soundcore_dsp_export_preset(soundcore_handle_t *handle,
                                               const char *name,
                                               char **out_json);
soundcore_status_t soundcore_dsp_import_preset(soundcore_handle_t *handle,
                                               const char *preset_json,
                                               soundcore_error_t *out_error);

/* ---------- Events ---------- */

typedef enum soundcore_event_type {
  SOUNDCORE_EVENT_PLAYBACK_STATE = 1,
  SOUNDCORE_EVENT_POSITION = 2,
  SOUNDCORE_EVENT_BUFFER = 3,
  SOUNDCORE_EVENT_OUTPUT_FORMAT = 4,
  SOUNDCORE_EVENT_ERROR = 5,
  SOUNDCORE_EVENT_TRACK_CHANGED = 6,
  SOUNDCORE_EVENT_QUEUE_CHANGED = 7,
  SOUNDCORE_EVENT_LIKE_CHANGED = 8,
  SOUNDCORE_EVENT_CACHE_STATUS = 9
} soundcore_event_type_t;

/*
 * Непрозрачное событие. Поля читаются через геттеры ниже; событие валидно
 * до следующего вызова soundcore_event_poll для этого handle/потока.
 */
typedef struct soundcore_event soundcore_event_t;

/* Неблокирующий опрос: 1 — событие получено, 0 — очередь пуста. */
int32_t soundcore_event_poll(soundcore_handle_t *handle, soundcore_event_t **out_event);
uint32_t soundcore_event_type(const soundcore_event_t *ev);
uint64_t soundcore_event_seq(const soundcore_event_t *ev);
uint64_t soundcore_event_timestamp_ms(const soundcore_event_t *ev);
const char *soundcore_event_track_id(const soundcore_event_t *ev);
const char *soundcore_event_payload_json(const soundcore_event_t *ev);

/* ---------- DSP helpers / diagnostics ---------- */

const char *soundcore_version(void);
uint32_t soundcore_abi_version(void);

#ifdef __cplusplus
}
#endif
#endif /* SOUNDCORE_H */
