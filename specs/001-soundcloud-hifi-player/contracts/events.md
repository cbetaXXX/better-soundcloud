# Core Event Contract (v1)

Контракт между `core/ffi/events.rs` и нативными клиентами. Любое изменение полей/семантики — новая версия контракта (`abi_version`), с обновлением всех клиентов и тестов в том же изменении.

## Envelope

Каждое событие содержит:

| Поле | Тип | Семантика |
|---|---|---|
| `version` | u32 | версия контракта событий (сейчас 1) |
| `seq` | u64 | монотонный номер в рамках сессии; строго возрастает; пропусков нет |
| `type` | enum | тип события (см. ниже) |
| `timestamp_ms` | u64 | Unix epoch ms момента формирования |
| `track_id` | string? | связанный трек/локальный элемент, если применимо |
| `payload` | JSON/struct | данные события, схема зависит от типа |

Гарантии:
- События одной сессии доставляются в порядке `seq`; очередь ограничена, при переполнении — событие `Error` с кодом переполнения (не блокируя аудиопоток).
- Формирование и доставка не выполняются в audio-callback: producer — worker-поток ядра, consumer — UI/адаптер клиента.
- Все поля валидируются FFI-тестами; строки — UTF-8, освобождаются ядром по правилам C ABI.
- При `paused/stopped` события позиции не генерируются (кроме финального события паузы/останова); сеть и вычисления не работают.

## Типы событий

### `PlaybackStateChanged` (1)
`payload`: `{ "state": "idle|loading|playing|paused|stopped|error", "reason": string? }`.
Отправляется при каждом изменении состояния, включая ошибки (перед/вместе с `Error`).

### `Position` (2)
`payload`: `{ "position_ms": u64, "duration_ms": u64, "playing": bool }`.
Во время воспроизведения — не реже 4 раз/с; обязательно при старте, seek, паузе и смене трека. `position_ms` монотонно не убывает внутри одного трека, кроме seek.

### `Buffer` (3)
`payload`: `{ "state": "buffering|ready|underrun_recovered", "buffered_ms": u64, "target_ms": u64, "underrun": bool }`.
Отправляется при переходе состояния и при underrun/восстановлении. UI обязан показывать состояние буферизации без блокировки.

### `OutputFormat` (4)
`payload`:
```json
{
  "requested": { "sample_rate": 48000, "bits_per_sample": 24, "sample_format": "s24", "channels": 2 },
  "actual":    { "sample_rate": 48000, "bits_per_sample": 24, "sample_format": "s24", "channels": 2 },
  "backend": "wasapi_exclusive|wasapi_shared|pipewire|alsa|usb_dac|android_track|android_aaudio|none",
  "device": "string",
  "bit_perfect": true,
  "fallback_reason": null
}
```
Отправляется при открытии/смене устройства, трека/формата, fallback и при включении/выключении DSP, несовместимого с bit-perfect. `bit_perfect` — фактическое состояние, а не запрошенное. При `fallback_reason` не null UI показывает уведомление.

### `Error` (5)
`payload`:
```json
{
  "code": 40101,
  "category": "auth|network|stream|decode|output|cache|dsp|internal",
  "recoverable": true,
  "message": "человекочитаемое сообщение для пользователя",
  "retry_after_ms": null
}
```
Код стабилен и не зависит от локали; сообщение локализуется/показывается клиентом. Ошибка не приводит к панике и не блокирует UI. Примеры категорий: `auth` (401/403), `stream` (истёк URL), `decode` (битый файл), `output` (устройство недоступно).

### `TrackChanged` (6)
`payload`: `{ "source": "soundcloud|local", "title": string, "artist": string?, "duration_ms": u64 }`.

### `QueueChanged` (7)
`payload`: `{ "track_ids": [string], "current_index": i32, "repeat": "off|one|all", "shuffle": bool }`.

### `LikeChanged` (8)
`payload`: `{ "track_id": string, "liked": bool, "sync_state": "pending|synced|failed" }`.

### `CacheStatus` (9)
`payload`: `{ "audio_bytes": u64, "metadata_bytes": u64, "limit_bytes": u64, "entries": u64, "evictions": u64 }`.

## Требования к реализации и тестам

- `core/ffi/events.rs` — единственное место формирования событий; типы/сериализация покрыты `tests/events_contract.rs`.
- `Position`/`Buffer`/`OutputFormat` проверяются на: монотонность `seq`, корректность при seek/паузе, underrun/восстановление, смену частоты и fallback.
- FFI-тесты проверяют отсутствие паник, корректное освобождение строк и поведение при переполнении очереди.
- Запрещено вызывать аллокацию/мьютекс/сеть из audio-callback при формировании/отправке событий; события формируются в worker-потоке.
