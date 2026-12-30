# Implementation Plan: Персональный SoundCloud-клиент и Hi-Fi плеер

**Branch**: `001-soundcloud-hifi-player` | **Date**: 2026-12-31 | **Spec**: [spec.md](./spec.md)

**Input**: User description: "План реализации с плоской структурой и жёсткими границами слоёв: core/ (Rust: api, auth, cache SQLite, decode symphonia, dsp RBJ biquad/rubato/limiter, ffi lock-free ring buffers/events), apps/windows (native UI, WASAPI shared/exclusive, SMTC/media keys, tray), apps/android (Kotlin+Compose, MediaSessionService mediaPlayback, AudioTrack/AAudio PCM), apps/linux (lightweight native UI, PipeWire/ALSA), docs/DESIGN.md и общие JSON design tokens; отдельно M0 (спайк 1–3 дня) до полноценного UI."

## Summary

Строим персональный SoundCloud-клиент и будущий Hi-Fi плеер как плоский мультиплатформенный монорепозиторий:

- `core/` на Rust — единственный владелец сети, авторизации, кэша, декодирования, DSP и состояния плеера; наружу отдаёт только C ABI.
- Три тонких нативных клиента (`apps/windows/`, `apps/android/`, `apps/linux/`) — UI, ввод, системные интеграции и вывод готового PCM через платформенный аудио API.
- `design/tokens.json` — единый источник визуальных токенов; `docs/DESIGN.md` — дизайн-система и правила платформ.
- **M0 (1–3 дня)** — обязательный спайк-гейт до любого полноценного UI: поток/файл → PCM → biquad → вывод на всех трёх ОС + проверка `oauth_token`.

Базовый сценарий (P1): ручной `oauth_token` → лента → стрим SoundCloud или локальный файл → декодирование → DSP (EQ/preamp/limiter/bypass) → системный вывод. Локальный Hi-Fi (FLAC/WAV/ALAC, bit-perfect) — следующий этап (M4); DSD — за рамками этого плана.

## Technical Context

**Language/Version**: Rust stable (edition 2024) для `core/` и Linux UI; C# .NET 8 + WinUI 3 (Windows App SDK) для `apps/windows/`; Kotlin 2.x + Jetpack Compose + Media3 для `apps/android/`

**Primary Dependencies**:
- core: `reqwest` (blocking, rustls) или `ureq` + rustls; `serde`/`serde_json`; `rusqlite` (bundled SQLite); `symphonia` (mp3, aac, flac, wav, alac, isomp4); `rubato`; `rtrb` (lock-free ring buffer); `cbindgen` (генерация `core/include/soundcore.h`); `parking_lot`/`std::sync` только вне audio-callback.
- Windows: WinUI 3 / Windows App SDK; NAudio (только WASAPI shared/exclusive); Windows SDK `SystemMediaTransportControls`; Win32 `Shell_NotifyIcon` (трей, без лишней библиотеки).
- Android: Compose BOM, Media3 (`media3-session`, `media3-common`, `media3-exoplayer` НЕ используется для декодирования), JNI-мост; системный `AudioTrack`/AAudio; `EncryptedSharedPreferences`/Keystore.
- Linux: GTK4 (Rust, только UI), `pipewire` (pipewire-rs) и `alsa` (alsa-rs) для вывода; `libsecret` для токена.

**Storage**: SQLite (`core/cache`, миграции через `PRAGMA user_version`) — метаданные, лайки, плейлисты, индекс кэша, пресеты, настройки; аудиокэш — отдельные файлы в каталоге данных приложения с индексом в SQLite; `oauth_token` — только в защищённом хранилище ОС через адаптер (`SecureStore` vtable), никогда в SQLite/логах.

**Testing**: `cargo test` — численные и null-тесты DSP, контрактные FFI-тесты, тесты кэша; C ABI-заголовок как источник контракта; xUnit для Windows-логики вне UI; JUnit/instrumented-тесты для Android-адаптера и bridge; контрактные тесты дизайн-токенов (все три UI используют один JSON).

**Target Platform**: Windows 10/11 x64; Android 14+ для bit-perfect USB-DAC (minSdk 26, обычный тракт на более старых); Linux x86_64 с PipeWire или ALSA.

**Project Type**: плоский монорепозиторий: Rust-ядро (C ABI) + три нативных клиента + общая дизайн-система.

**Performance Goals**: старт воспроизведения ≤ 3 с при доступной сети; событие позиции ≥ 4 Гц; переключение A/B bypass без щелчков; отсутствие аллокаций/блокировок в audio-callback; аудио без underrun при типичных 256–1024 сэмплах буфера; bit-perfect passthrough без преобразования формата.

**Constraints**: без WebView в постоянном рантайме (только ручной `oauth_token`); без прокси/обхода блокировок; весь сетевой/кэш/декор/DSP-функционал только в `core/`; файлы 500–800 строк; новые зависимости только под задачу; не трогать соседний код; обязательные DSP и FFI-тесты; M0-гейт до UI.

**Scale/Scope**: персональное приложение, один пользователь; 3 платформы; ~10 экранов/состояний на клиент; библиотека локальных файлов до десятков тысяч треков; аудиокэш с настраиваемым лимитом.

## Constitution Check

*GATE: Must pass before Phase 0 research. Re-check after Phase 1 design.*

| Принцип | Как соблюдается в плане | Статус |
|---|---|---|
| I. Single Rust Core | `apps/*` линкуют только `core/ffi` C ABI; никакой сети/кэша/декода/DSP в приложениях; FFI-контракт версионируется | PASS |
| II. No Background WebView | Авторизация — ручной ввод `oauth_token`; WebView-зависимостей нет; фоновая активность на паузе отсутствует | PASS |
| III. Real-Time Audio Path | Весь тракт в `core/{decode,dsp}`; UI → core через lock-free ring/atomic; вывод забирает PCM из lock-free ring; в callback нет аллокаций/мьютексов/сети/IO | PASS |
| IV. Platform Fidelity | Windows: WinUI 3 + WASAPI shared/exclusive + SMTC/медиа-клавиши + трей; Android: Compose + Media3 `MediaSessionService` (`mediaPlayback`) + AudioTrack/AAudio + Android 14+ USB-DAC bit-perfect с fallback; Linux: GTK4 + PipeWire/ALSA bit-perfect | PASS |
| V. Engineering Discipline | Плоская структура, модули по доменам, файлы ≤ 800 строк, зависимости из списка с обоснованием, изоляция изменений | PASS |
| VI. Mandatory Verification | Численные/null DSP-тесты, FFI-контрактные тесты, тесты кэша/событий, дизайн-токены; M0-гейт с измеримыми критериями | PASS |

Нарушений нет. Complexity Tracking не требуется.

## Project Structure

### Documentation (this feature)

```text
specs/001-soundcloud-hifi-player/
├── plan.md              # Этот файл
├── research.md          # Phase 0: решения и альтернативы
├── data-model.md        # Phase 1: сущности, SQLite, пресеты, события
├── quickstart.md        # Phase 1: сценарии проверки
├── contracts/
│   ├── core-c-api.h     # C ABI контракт ядра
│   ├── events.md        # Контракт событий ядра
│   ├── preset.schema.json
│   └── design-tokens.schema.json
├── checklists/
│   └── requirements.md
└── tasks.md             # Phase 2 (создаётся /speckit.tasks)
```

### Source Code (repository root)

```text
core/
├── Cargo.toml
├── include/soundcore.h          # генерируется из FFI-описания (cbindgen)
├── src/
│   ├── lib.rs
│   ├── api/                     # HTTP-клиент SoundCloud, модели, стримы, пагинация
│   │   ├── mod.rs
│   │   ├── client.rs
│   │   ├── models.rs
│   │   └── streams.rs
│   ├── auth/                    # oauth_token lifecycle, проверка /me, SecureStore trait
│   │   ├── mod.rs
│   │   ├── token.rs
│   │   └── secure_store.rs
│   ├── cache/                   # SQLite, миграции, аудиокэш, LRU-вытеснение
│   │   ├── mod.rs
│   │   ├── db.rs
│   │   ├── schema.rs
│   │   └── audio_cache.rs
│   ├── decode/                  # symphonia: SoundCloud-поток и локальные файлы
│   │   ├── mod.rs
│   │   ├── stream.rs
│   │   ├── local.rs
│   │   └── hls.rs
│   ├── dsp/                     # чистые вычисления без I/O; RBJ biquad, preamp, limiter, rubato, bypass, preset
│   │   ├── mod.rs
│   │   ├── biquad.rs
│   │   ├── preamp.rs
│   │   ├── limiter.rs
│   │   ├── resample.rs
│   │   ├── bypass.rs
│   │   └── preset.rs
│   └── ffi/                     # единственная точка входа для приложений; композиция модулей, потоки, ring/events
│       ├── mod.rs
│       ├── session.rs
│       ├── ring.rs
│       ├── events.rs
│       ├── errors.rs
│       └── jni.rs               # тонкий JNI-экспорт поверх C ABI (без логики)
└── tests/
    ├── dsp_numeric.rs
    ├── dsp_null.rs
    ├── ffi_contract.rs
    ├── cache_contract.rs
    └── events_contract.rs

apps/
├── windows/
│   └── BetterSoundCloud.Windows/
│       ├── App.xaml(.cs)
│       ├── MainWindow.xaml(.cs)
│       ├── Views/               # PlayerView, FeedView, SearchView, PlaylistView, EqView, SettingsView
│       ├── ViewModels/
│       ├── Native/CoreInterop.cs        # только P/Invoke к C ABI
│       ├── Audio/WasapiOutput.cs        # shared/exclusive, формат-негоциация
│       ├── Audio/FormatNegotiator.cs
│       ├── Platform/Smtc.cs             # SMTC + медиа-клавиши
│       ├── Platform/TrayIcon.cs         # Win32 трей
│       └── Platform/TokenStore.cs       # DPAPI/Credential Manager для SecureStore callback
├── android/
│   └── app/src/main/java/<pkg>/
│       ├── MainActivity.kt
│       ├── ui/                   # Compose: Player, Feed, Search, Playlist, Eq, Settings
│       ├── playback/PlaybackService.kt  # MediaSessionService, mediaPlayback
│       ├── playback/CorePlayer.kt       # адаптер Media3 Player поверх JNI-ядра
│       ├── audio/AudioTrackOutput.kt
│       ├── audio/AaAudioOutput.kt
│       ├── audio/UsbDacRouter.kt        # Android 14+ bit-perfect + fallback
│       ├── core/CoreBridge.kt           # JNI-обёртка, без бизнес-логики
│       └── platform/TokenStore.kt       # Keystore/EncryptedSharedPreferences
├── linux/
│   ├── Cargo.toml
│   └── src/
│       ├── main.rs
│       ├── ffi.rs                # bindings к core/include/soundcore.h (не зависит от core crate)
│       ├── ui/                   # GTK4: player.rs, feed.rs, search.rs, eq.rs, settings.rs
│       ├── audio/                # pipewire.rs, alsa.rs, output.rs, format.rs
│       └── platform/             # token_store.rs (libsecret), tray/media keys
design/
└── tokens.json                   # единый JSON design tokens для Windows/Android/Linux
docs/
└── DESIGN.md                     # дизайн-система, компоненты, платформенные адаптации
```

**Structure Decision**: плоский монорепозиторий без вложенных workspace-обёрток и без общих «утилит» между приложениями. Домен = один каталог верхнего уровня внутри `core/src`. Клиенты не импортируют Rust-крейт `core` и не используют его внутренние модули — только сгенерированный C ABI (Windows P/Invoke, Android JNI-шим поверх C ABI, Linux bindings к `soundcore.h`). Все клиенты используют один `design/tokens.json` (через генерацию констант/ресурсов на этапе сборки или загрузку).

### Hard Layer Boundaries

| Слой | Может использовать | Запрещено |
|---|---|---|
| `core/api` | HTTP-транспорт, модели, `auth` для токена | SQLite, decode, DSP, FFI, UI |
| `core/auth` | `api`, `SecureStore` trait, ОС-хранилище через callback | SQLite, decode, DSP, логирование токена |
| `core/cache` | `rusqlite`, файловая система кэша | сеть, decode, DSP, FFI |
| `core/decode` | `symphonia`, байты/файлы, HLS-парсер | сеть, SQLite, DSP, FFI |
| `core/dsp` | чистые вычисления PCM, `rubato` | I/O, сеть, SQLite, потоки, аллокации после init, FFI |
| `core/ffi` | все модули ядра как композиционный корень; `rtrb`, события | бизнес-логика, специфичная для платформы; вызовы UI/аудио API из callback |
| `apps/*` | C ABI ядра, платформенный UI/аудио/токен-хранилище | сеть к SoundCloud, SQLite, декодирование, DSP, обход C ABI |

- Зависимости внутри ядра направлены только «сверху вниз»: `ffi → {api, auth, cache, decode, dsp}`, `api → auth (токен)`, `decode → cache` только через переданные данные (не напрямую); `dsp` не знает о существовании остальных модулей.
- Все параметры DSP передаются в worker через preallocated command ring/atomics; audio-callback только читает готовый PCM из lock-free ring (`rtrb`).
- События ядра формируются в `core/ffi/events.rs` и доставляются через ограниченную lock-free очередь; UI-поток никогда не блокирует аудиотракт.

## Milestones

### M0 — Spike Gate (1–3 дня, ОБЯЗАТЕЛЬНО до полноценного UI)

Цель: доказать на всех трёх платформах, что минимальный сквозной тракт работает, и зафиксировать решения до написания UI.

**День 1 — Core + токен + decode + biquad**
- Каркас `core/` с модулями `api/auth/decode/dsp/ffi`; C ABI минимум: init, validate token, start stream/file, pull PCM из ring, события error/output_format.
- `auth`: проверка `oauth_token` запросом `GET /me` (токен из env/аргумента спайка, без сохранения в файл); отчёт об успехе/401/403.
- `decode`: SoundCloud stream URL или локальный WAV/FLAC → PCM f32 (interleaved); HLS/прогрессивный поток — минимально для одного трека.
- `dsp`: один RBJ peaking biquad + bypass; численный тест АЧХ и null-тест.
- Тонкий CLI/харнес для прогонки: `stream-url | file` → PCM → stdout/файл или прямо в ring.

**День 2 — три вывода (headless probe, без UI)**
- Windows: минимальный WASAPI shared probe (позже exclusive) в `apps/windows/` — читает ring и играет.
- Linux: минимальный PipeWire ИЛИ ALSA probe в `apps/linux/` — читает ring и играет.
- Android: минимальный `AudioTrack`/AAudio probe в `apps/android/` (Activity или instrumentation) — читает ring через JNI и играет.
- Проверка частот 44.1/48/96/192 кГц и ресемплинга/переключения формата на каждом доступном устройстве.

**День 3 — измерения и gate-решение**
- Замерить: задержку старта, underrun при буфере 256/512/1024, стабильность 60 с воспроизведения, отсутствие аллокаций в callback (аудит кода/счётчики), корректность bypass без щелчков.
- Проверить fallback: отсутствие устройства/неподдерживаемый формат → понятная ошибка, без падения.
- Зафиксировать в `research.md` фактические ограничения платформ и при необходимости скорректировать план M1–M4.

**M0 Exit Criteria (все обязательны):**
1. Валидный `oauth_token` подтверждается через `/me`; невалидный даёт стабильную ошибку авторизации.
2. Реальный поток SoundCloud (или локальный FLAC/WAV при недоступности сети) декодируется в PCM и играет не менее 30 с на Windows, Android и Linux.
3. Один RBJ biquad применяется на лету; численный тест и null-тест при bypass проходят.
4. Ring buffer lock-free: audio-callback не аллоцирует и не берёт мьютексы; события позиции/буфера/ошибки/выходного формата доходят до харнеса.
5. Нет WebView и фоновой активности на паузе.

> Код M0 пишется сразу в финальных каталогах и за финальным C ABI (допустимо упрощение UI до харнеса); после гейта он становится основой M1–M2, а не выбрасывается.

### M1 — Core Foundation (API, Auth, Cache, FFI)

- `core/api`: клиент SoundCloud (feed, search, tracks, playlists, likes, stream resolve), пагинация, ретраи с backoff, коды ошибок; без прокси.
- `core/auth`: ручной `oauth_token`, проверка, lifecycle, `SecureStore` callback-адаптер (DPAPI/Credential Manager, Keystore, libsecret).
- `core/cache`: SQLite-схема и миграции, метаданные, лайки, плейлисты, индекс аудиокэша, LRU-вытеснение, целостность при сбое.
- `core/ffi`: полный версионированный C ABI, lock-free ring, очередь событий, стабильные коды ошибок, отсутствие паник через FFI; `core/include/soundcore.h`.
- Тесты: `cache_contract`, `ffi_contract`, `events_contract`.

### M2 — Audio Engine & DSP

- `core/decode`: symphonia для потоков и локальных FLAC/WAV/ALAC; HLS-сегменты; gapless/seek; корректная обработка битых данных.
- `core/dsp`: параметрический EQ (набор полос, типы фильтров RBJ), preamp/headroom, lookahead-лимитер с компенсацией задержки, `rubato`-ресемплинг, плавный A/B bypass (кроссфейд без щелчков), пресеты (JSON schema, экспорт/импорт).
- `core/ffi`: полный аудиотракт потоков, события `Position/Buffer/OutputFormat/PlaybackStateChanged/Error`.
- Тесты: `dsp_numeric` (АЧХ, устойчивость, лимитер, ресемплинг), `dsp_null` (unity/bypass), производительность без аллокаций в audio-callback.

### M3 — Native Clients MVP + Design System

- `docs/DESIGN.md` + `design/tokens.json` (единый JSON, генерация/проверка для трёх UI).
- Windows: WinUI 3 UI (лента, поиск, трек, плейлист, EQ, настройки), WASAPI shared, SMTC + медиа-клавиши, трей, secure token store.
- Android: Compose UI, Media3 `MediaSessionService` с типом `mediaPlayback`, адаптер `Player` поверх ядра, AudioTrack/AAudio вывод, secure token store.
- Linux: GTK4 UI, PipeWire/ALSA вывод, libsecret.
- Все три клиента: ручной ввод токена, кэш-индикаторы, ошибки, события ядра; никакой бизнес-логики в клиентах.

### M4 — Local Hi-Fi & Bit-Perfect

- Локальная библиотека FLAC/WAV/ALAC (позже DSD вне этого плана), метаданные/обложки.
- Windows WASAPI exclusive + fallback в shared; Android 14+ USB-DAC bit-perfect (`AudioMixerAttributes`/preferred mixer attributes, формат-проба, отключение DAC → fallback ≤ 2 с); Linux PipeWire/ALSA bit-perfect + fallback.
- Явный `OutputFormat` (запрошенный/фактический, устройство, режим, `bit_perfect`, причина fallback); при активном DSP bit-perfect помечается недоступным.
- Тесты bit-perfect passthrough и fallback на доступном оборудовании; ручной чек-лист устройств.

### M5 — Hardening & Release

- Лимиты кэша, восстановление после сбоев, миграции, упаковка/подпись, установка.
- Полный прогон DSP/FFI/контрактных тестов, проверка соответствия конституции, дизайн-токенов и отсутствия WebView/фоновой активности.
- DSD (P4 из спецификации) — отдельный будущий этап, не блокирует M5.

## Dependency Policy

- Каждая новая зависимость добавляется только под конкретную задачу, с обоснованием в PR и проверкой лицензии/размера; запрещено дублировать функциональность.
- FFI-слой не тянет UI/платформенные крейты; `core` не зависит от `apps`.
- Android Media3 используется только для сессии/уведомления/медиа-кнопок, не для декодирования и не как аудиовыход.
- Windows NAudio используется только как обёртка WASAPI; декодирование и DSP остаются в `core`.

## Complexity Tracking

Нарушений конституции нет; отклонения не требуются.
