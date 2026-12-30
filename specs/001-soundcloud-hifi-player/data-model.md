# Phase 1 Data Model

## Общие правила

- Владелец всех данных — `core/`; клиенты получают только типизированные представления через C ABI.
- SQLite доступна только из `core/cache`; миграции — через `PRAGMA user_version` и упорядоченные SQL-шаги.
- Время — Unix epoch (секунды/миллисекунды, int64); размеры — байты (uint64); audio cache хранится файлами, в БД — индекс.
- `oauth_token` в БД не хранится: только `SecureStore` ОС. В БД допустим флаг наличия сессии/идентификатор профиля.

## SQLite Schema (v1)

### `account`
| Поле | Тип | Ограничения |
|---|---|---|
| id | INTEGER PK | singleton = 1 |
| user_id | TEXT | nullable, SoundCloud user id |
| username | TEXT | nullable |
| avatar_url | TEXT | nullable |
| token_status | TEXT | `unknown/valid/expired/revoked` |
| updated_at | INTEGER | not null |

### `tracks`
| Поле | Тип | Ограничения |
|---|---|---|
| id | TEXT PK | SoundCloud track id или `local:<hash>` |
| source | TEXT | `soundcloud` / `local` |
| title | TEXT | not null |
| artist | TEXT | not null |
| artwork_url | TEXT | nullable |
| duration_ms | INTEGER | >= 0 |
| permalink_url | TEXT | nullable |
| stream_url | TEXT | nullable, временный |
| stream_expires_at | INTEGER | nullable |
| local_path | TEXT | nullable, только для source=local |
| format | TEXT | nullable (`mp3/aac/flac/wav/alac`) |
| sample_rate | INTEGER | nullable |
| bit_depth | INTEGER | nullable |
| channels | INTEGER | nullable |
| is_liked | INTEGER | 0/1 |
| like_sync | TEXT | `synced/pending/failed` |
| fetched_at | INTEGER | not null |
| raw_json | TEXT | nullable, кэш ответа API |

Индексы: `(source, fetched_at)`, `(is_liked)`, `(local_path)`.

### `playlists`
| Поле | Тип | Ограничения |
|---|---|---|
| id | TEXT PK | SoundCloud playlist id или `local:<hash>` |
| title | TEXT | not null |
| author | TEXT | nullable |
| artwork_url | TEXT | nullable |
| is_local | INTEGER | 0/1 |
| fetched_at | INTEGER | not null |

### `playlist_tracks`
| Поле | Тип | Ограничения |
|---|---|---|
| playlist_id | TEXT | FK → playlists.id ON DELETE CASCADE |
| track_id | TEXT | FK → tracks.id ON DELETE CASCADE |
| position | INTEGER | not null |
| PK | (playlist_id, track_id) | — |

### `likes`
| Поле | Тип | Ограничения |
|---|---|---|
| track_id | TEXT PK | FK → tracks.id ON DELETE CASCADE |
| liked_at | INTEGER | not null |
| sync_state | TEXT | `pending/synced/failed` |

### `cache_entries`
| Поле | Тип | Ограничения |
|---|---|---|
| key | TEXT PK | `track:<id>:<variant>` или `meta:<url>` |
| kind | TEXT | `audio` / `metadata` |
| file_path | TEXT | nullable для metadata-only |
| size_bytes | INTEGER | >= 0 |
| checksum | TEXT | nullable |
| last_access | INTEGER | not null |
| created_at | INTEGER | not null |
| expires_at | INTEGER | nullable |

Индексы: `(last_access)`, `(kind)`; LRU-вытеснение по `last_access` при превышении лимита. При старте проверять существование файлов и удалять осиротевшие записи/файлы.

### `eq_presets`
| Поле | Тип | Ограничения |
|---|---|---|
| id | TEXT PK | uuid |
| name | TEXT | not null, unique |
| schema_version | INTEGER | not null |
| payload_json | TEXT | not null, валидируется схемой |
| is_active | INTEGER | 0/1 |
| updated_at | INTEGER | not null |

### `settings`
| Поле | Тип | Ограничения |
|---|---|---|
| key | TEXT PK | — |
| value_json | TEXT | not null |

Ключи: `cache_limit_bytes`, `cache_policy` (`lru`), `output_preferences`, `last_preset_id`, `theme`.

### `stream_cache_meta`
| Поле | Тип | Ограничения |
|---|---|---|
| track_id | TEXT PK | — |
| resolved_url | TEXT | nullable |
| resolved_at | INTEGER | not null |
| expires_at | INTEGER | nullable |
| variant | TEXT | nullable |

## Preset Model (JSON, `schema_version = 1`)

См. `contracts/preset.schema.json`.

- `name`: строка.
- `preamp_db`: -24..+24.
- `limiter`: `{ enabled, ceiling_db: -12..0, lookahead_ms: 0.1..10, release_ms: 1..1000 }`.
- `bypass`: boolean (состояние A/B сохраняется в пресете по спецификации).
- `bands`: массив 1..16 объектов `{ enabled, type, freq_hz (10..24000), gain_db (-24..24), q (0.1..20) }`; `type` ∈ `peaking|low_shelf|high_shelf|low_pass|high_pass|band_pass|notch|all_pass`.
- Валидация: freq < Nyquist для частоты устройства при применении (иначе клампится/отклоняется с ошибкой); при импорте неизвестные поля игнорируются, неизвестная `schema_version` отклоняется.

## Core Entities (FFI-модели)

- **CoreHandle**: непрозрачный указатель на сессию/движок (создаётся `core_init`, уничтожается `core_shutdown`).
- **TrackRef**: `id`, `source`, метаданные, формат.
- **PlaybackState**: `idle | loading | playing | paused | stopped | error`.
- **Queue**: упорядоченный список `TrackRef`, индекс текущего, режим.
- **OutputFormat**: `requested` и `actual` (`sample_rate`, `bits_per_sample`, `sample_format`, `channels`), `device_id`, `backend` (`wasapi_shared|wasapi_exclusive|pipewire|alsa|usb_dac|track|aaudio|none`), `bit_perfect`, `fallback_reason`.
- **DspParams**: снимок настроек (preamp, bands, limiter, bypass) с монотонной версией; UI пишет новый снимок, worker применяет, callback читает готовые коэффициенты.
- **CoreEvent**: `version`, `seq`, `type`, `timestamp_ms`, `track_id?`, payload (см. `contracts/events.md`).
- **CacheStats**: `audio_bytes`, `metadata_bytes`, `limit_bytes`, `entries`, `evictions`.
- **LocalLibraryItem**: путь, формат, параметры потока, статус (`available|missing|corrupt`).

## State Transitions

```
idle -> loading -> playing <-> paused
loading -> error (восстановимая/нефатальная)
playing -> stopped | error
error -> loading (retry/другой трек) | idle
```

- При `paused`/`stopped`/`idle`: сетевые и вычислительные фоновые задачи останавливаются; допустимы только явные действия пользователя и обслуживание кэша по требованию.
- При смене трека/устройства: `OutputFormat` всегда переотправляется; при fallback — `fallback_reason` заполнен.
- При ошибке синхронизации лайка: оптимистичное состояние откатывается к подтверждённому, `like_sync = failed`, пользователь уведомлён.
