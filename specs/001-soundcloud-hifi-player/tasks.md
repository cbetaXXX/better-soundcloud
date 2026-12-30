# Tasks: Персональный SoundCloud-клиент и Hi-Fi плеер

**Input**: [plan.md](./plan.md), [spec.md](./spec.md), [research.md](./research.md), [data-model.md](./data-model.md), [contracts/](./contracts/), [quickstart.md](./quickstart.md)

**Prerequisites**: `plan.md`, `spec.md`, `research.md`, `data-model.md`, `contracts/`, `docs/DESIGN.md`, `design/tokens.json`

**Tests**: обязательны по конституции (DSP numeric/null, FFI/event contracts, cache contracts, tokens parity). TDD-порядок: сначала падающий тест, затем реализация.

**Формат**: `- [ ] TNNN [P?] [US?] Краткое действие` + поля `scope_files`, `steps` (3–7 шагов на задачу/модуль), `verify`, `done`.
`[P]` — можно параллелить (разные файлы, нет незавершённых зависимостей). `[US1..US5]` — трассировка к пользовательским историям спецификации.

---

## M0 — Spike Gate (1–3 дня, до любого полноценного UI)

**Цель M0**: доказать сквозной тракт `токен → поток/файл → PCM → biquad → вывод` на Windows, Android и Linux. Код пишется в финальных каталогах и за финальным C ABI.

- [x] T001 [P] [US1] Инициализация плоского скелета репозитория и Rust-крейта `core/`

- **scope_files**: `core/Cargo.toml`, `core/src/lib.rs`, `core/src/api/mod.rs`, `core/src/auth/mod.rs`, `core/src/cache/mod.rs`, `core/src/decode/mod.rs`, `core/src/dsp/mod.rs`, `core/src/ffi/mod.rs`, `.gitignore`, `rustfmt.toml`
- **steps**:
  1. Создать `core/Cargo.toml` (crate-type `cdylib` + `staticlib` + `rlib`) с закреплёнными версиями `reqwest`/`ureq`, `serde`, `rusqlite`, `symphonia`, `rubato`, `rtrb`, `cbindgen`.
  2. Создать пустые модульные `mod.rs` строго по плану (`api/auth/cache/decode/dsp/ffi`), без вложенных workspace-обёрток.
  3. Настроить `.gitignore` (target, локальные кэши, секреты) и `rustfmt.toml`.
  4. Добавить smoke-тест компиляции в `core/src/lib.rs` (`#[cfg(test)]`).
- **verify**: `cargo test --manifest-path core/Cargo.toml`
- **done**: `cargo fmt --check`, `cargo clippy --manifest-path core/Cargo.toml -- -D warnings` и smoke-тест проходят; структура каталогов совпадает с `plan.md`.

- [ ] T002 [P] [US1] Минимальный C ABI, lock-free ring и генерация `soundcore.h`

- **scope_files**: `core/src/ffi/mod.rs`, `core/src/ffi/session.rs`, `core/src/ffi/ring.rs`, `core/src/ffi/errors.rs`, `core/src/ffi/events.rs`, `core/build.rs`, `core/include/soundcore.h`, `core/tests/ffi_contract.rs`
- **steps**:
  1. Описать `soundcore_create/destroy`, `soundcore_abi_version`, коды ошибок и `soundcore_error_t` по `contracts/core-c-api.h`.
  2. Реализовать SPSC ring на `rtrb` с preallocated буфером и `pull_pcm` (без аллокаций/локов в чтении).
  3. Настроить `cbindgen` в `build.rs` для генерации `core/include/soundcore.h`.
  4. Написать `ffi_contract.rs`: create/destroy, неверная версия ABI, `NULL`-аргументы, отсутствие паник.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test ffi_contract`
- **done**: тест зелёный; `core/include/soundcore.h` компилируется как C-заголовок и соответствует `contracts/core-c-api.h` по объявленным M0-символам.

- [ ] T003 [P] [US1] M0-проверка `oauth_token` через `/me`

- **scope_files**: `core/src/auth/mod.rs`, `core/src/auth/token.rs`, `core/src/auth/secure_store.rs`, `core/src/api/client.rs`, `core/examples/m0_probe.rs`, `core/tests/auth_contract.rs`
- **steps**:
  1. Реализовать HTTP-клиент с заголовком `Authorization: OAuth <token>` (проверить фактический формат на реальном API).
  2. Реализовать `validate_token` → профиль или стабильную ошибку `SOUNDCORE_ERR_AUTH` (401/403), без ретраев-циклов.
  3. Добавить `SecureStore` trait и M0-режим чтения токена из `SC_TOKEN` без записи на диск и без логирования.
  4. Добавить `m0_probe auth` и тесты на мок-ответах (успех/401/сеть).
- **verify**: `cargo test --manifest-path core/Cargo.toml --test auth_contract`; при наличии токена: `SC_TOKEN=... cargo run --manifest-path core/Cargo.toml --example m0_probe -- auth`
- **done**: валидный токен подтверждается, невалидный даёт `SOUNDCORE_ERR_AUTH`; токен не попадает в логи/файлы.

- [ ] T004 [US1] M0-декодер: SoundCloud-поток и локальный файл → PCM f32

- **scope_files**: `core/src/decode/mod.rs`, `core/src/decode/stream.rs`, `core/src/decode/local.rs`, `core/src/decode/hls.rs`, `core/tests/decode_contract.rs`, `core/examples/m0_probe.rs`
- **steps**:
  1. Подключить `symphonia` (`mp3`, `aac`, `flac`, `wav`, `alac`, `isomp4`) и определить общий тип `PcmSource` (частота, каналы, interleaved f32).
  2. Реализовать декодирование локального WAV/FLAC.
  3. Реализовать минимальный resolve SoundCloud stream URL + декодирование прогрессивного/ HLS-сегмента (один трек, без seek).
  4. Добавить `m0_probe file <path>` / `m0_probe stream <track_url>` и тесты на WAV/FLAC-фикстуре + битом файле.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test decode_contract`
- **done**: локальный FLAC/WAV и реальный стрим дают корректный PCM (частота/каналы), битые данные возвращают `SOUNDCORE_ERR_DECODE` без паники.

- [ ] T005 [P] [US2] M0 RBJ peaking biquad + численный/null тест

- **scope_files**: `core/src/dsp/biquad.rs`, `core/src/dsp/mod.rs`, `core/tests/dsp_numeric.rs`, `core/tests/dsp_null.rs`
- **steps**:
  1. Реализовать RBJ peaking biquad (коэффициенты f64, состояние на канал, process block).
  2. Добавить bypass flag и проверку устойчивости (finite state, отсутствие NaN/Inf).
  3. Написать численный тест АЧХ (синус-свип/тона) и null-тест при unity/bypass.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test dsp_numeric --test dsp_null`
- **done**: АЧХ peaking в пределах ±0.5 дБ от расчётной; bypass даёт нулевой остаток (bit-exact).

- [ ] T006 [P] [US1] Windows M0 probe: WASAPI shared из C ABI ring

- **scope_files**: `apps/windows/Probe/Probe.csproj`, `apps/windows/Probe/Program.cs`, `apps/windows/Probe/WasapiProbe.cs`, `apps/windows/Probe/NativeMethods.cs`
- **steps**:
  1. Создать console-проект probe с P/Invoke к `soundcore.dll` (init, open output, pull PCM).
  2. Открыть WASAPI shared (NAudio) в формате, сообщённом ядром, и в callback забирать PCM из ring.
  3. В callback запретить аллокации/локи (предвыделенный буфер), underrun заполнять тишиной.
  4. Вывести события `OutputFormat`/`Position`/`Error` в консоль.
- **verify**: `dotnet build apps/windows/Probe/Probe.csproj -c Release`; `dotnet run --project apps/windows/Probe/Probe.csproj -c Release -- <local-file-or-track>`
- **done**: ≥ 30 с непрерывного звука из потока/файла; нет underrun на буфере 512–1024; события доходят.

- [ ] T007 [P] [US1] Linux M0 probe: PipeWire или ALSA из C ABI ring

- **scope_files**: `apps/linux/Cargo.toml`, `apps/linux/src/lib.rs`, `apps/linux/src/bin/audio_probe.rs`, `apps/linux/src/audio/mod.rs`, `apps/linux/src/audio/alsa.rs`, `apps/linux/src/audio/pipewire.rs`
- **steps**:
  1. Создать минимальный Rust-бинарник probe, линкующийся с `libsoundcore` только через C ABI (без зависимости от крейта `core`).
  2. Реализовать вывод ALSA (запасной путь) и/или PipeWire, читая PCM из ring.
  3. Обеспечить RT-callback без аллокаций/локов, underrun → тишина.
  4. Логировать события `OutputFormat`/`Position`/`Error`.
- **verify**: `cargo build --manifest-path apps/linux/Cargo.toml --bin audio_probe`; `cargo run --manifest-path apps/linux/Cargo.toml --bin audio_probe -- <file>`
- **done**: ≥ 30 с звука; частота вывода соответствует событию `OutputFormat`; нет аллокаций в callback.

- [ ] T008 [US1] Android M0: Gradle-скелет, JNI-мост и звуковой probe (AudioTrack/AAudio)

- **scope_files**: `apps/android/settings.gradle.kts`, `apps/android/build.gradle.kts`, `apps/android/app/build.gradle.kts`, `apps/android/app/src/main/AndroidManifest.xml`, `apps/android/app/src/main/java/.../core/CoreBridge.kt`, `apps/android/app/src/main/java/.../audio/PcmProbe.kt`, `core/src/ffi/jni.rs`
- **steps**:
  1. Создать минимальный Android-проект (Kotlin, NDK, линковка `libsoundcore.so`, minSdk 26, target/compile 35).
  2. Реализовать тонкий JNI-экспорт в `core/src/ffi/jni.rs` поверх C ABI (без бизнес-логики).
  3. Реализовать `PcmProbe` на `AudioTrack` (и опционально AAudio) с предвыделенным буфером и чтением ring через JNI.
  4. Добавить instrumentation/ручной сценарий запуска probe с локальным файлом или стримом.
- **verify**: `cd apps/android && ./gradlew :app:assembleDebug`; `./gradlew :app:connectedDebugAndroidTest` (probe на устройстве/эмуляторе)
- **done**: ≥ 30 с звука на Android-устройстве/эмуляторе; JNI не содержит логики; callback без аллокаций.

- [ ] T009 [US1] M0 Gate: замеры, RT-аудит и отчёт

- **scope_files**: `specs/001-soundcloud-hifi-player/m0-gate-report.md`, `specs/001-soundcloud-hifi-player/research.md`
- **steps**:
  1. Прогнать M0-сценарии на Windows, Android, Linux (поток и локальный файл ≥ 30 с).
  2. Замерить задержку старта, underrun на 256/512/1024, стабильность 60 с, переключение 44.1/48/96/192.
  3. Провести аудит audio-callback (нет аллокаций/мьютексов/сети/IO), проверить паузу (нет фоновой активности/WebView).
  4. Зафиксировать фактические ограничения платформ и нужные правки плана в `research.md`.
- **verify**: выполнить пункты 1–5 `quickstart.md` (M0) и приложить результат в `m0-gate-report.md`
- **done**: все 5 критериев M0 из `plan.md` выполнены; отчёт содержит даты/платформы/устройства/цифры; gate явно отмечен PASS.

**Checkpoint M0**: без PASS по T009 задачи M1+ не начинаются.

---

## M1 — Ядро: API, Auth, SQLite, FFI-контракты

- [ ] T010 [P] [US1] SoundCloud API: модели, HTTP-клиент, пагинация, ошибки

- **scope_files**: `core/src/api/mod.rs`, `core/src/api/client.rs`, `core/src/api/models.rs`, `core/tests/api_contract.rs`
- **steps**:
  1. Описать модели `Track`, `Playlist`, `User`, `Page<T>` по `data-model.md Track.*`, `Playlist.*`.
  2. Реализовать HTTP-клиент с таймаутами, ретраями (ограниченными) и маппингом ошибок в `soundcore_error_t`.
  3. Реализовать пагинацию (cursor/next) и отмену устаревших запросов.
  4. Покрыть моками: успех, 401/403, 429, 5xx, таймаут, пустая страница.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test api_contract`
- **done**: все тесты зелёные; ошибки имеют стабильные коды/категории/recoverable; прокси не используется.

- [ ] T011 [P] [US1] Auth lifecycle + SecureStore адаптер в FFI

- **scope_files**: `core/src/auth/mod.rs`, `core/src/auth/token.rs`, `core/src/auth/secure_store.rs`, `core/src/ffi/session.rs`, `core/tests/auth_contract.rs`
- **steps**:
  1. Реализовать `auth_set_token`, `auth_validate`, `auth_clear` с валидацией перед сохранением.
  2. Вызвать `SecureStore::set/get/clear` через переданный vtable; запретить запись токена в SQLite/логи.
  3. Прокинуть auth-функции C ABI и статус `Account.token_status` (см. `data-model.md Account.token_status`).
  4. Протестировать: валидный/невалидный токен, ошибка адаптера, очистка.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test auth_contract`
- **done**: токен сохраняется только через адаптер; 401/403 дают `auth`-ошибку; после `auth_clear` доступ к API без токена невозможен.

- [ ] T012 [US3] SQLite-схема v1 и миграции

- **scope_files**: `core/src/cache/schema.rs`, `core/src/cache/db.rs`, `core/src/cache/mod.rs`, `core/tests/cache_contract.rs`
- **steps**:
  1. Создать таблицы/индексы из `data-model.md` (account, tracks, playlists, playlist_tracks, likes, cache_entries, eq_presets, settings, stream_cache_meta).
  2. Реализовать миграции через `PRAGMA user_version` (v0→v1) в транзакции.
  3. Проверить ограничения полей/внешние ключи (`PRAGMA foreign_keys=ON`), каскады.
  4. Написать тесты: чистая БД, повторное открытие, идемпотентность миграции, повреждённая БД → ошибка `cache`.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test cache_contract`
- **done**: миграция создаёт полную схему v1; повторный запуск не ломает данные; тесты проходят.

- [ ] T013 [US4] Аудиокэш: LRU-вытеснение, очистка, согласованность файлов и БД

- **scope_files**: `core/src/cache/audio_cache.rs`, `core/src/cache/db.rs`, `core/tests/cache_contract.rs`
- **steps**:
  1. Реализовать запись/чтение аудиофайлов кэша с индексом в `cache_entries` (`data-model.md CacheEntry.*`).
  2. Реализовать LRU-вытеснение по `last_access` при превышении лимита из `settings`.
  3. Реализовать очистку кэша и восстановление при старте (удаление осиротевших записей/файлов).
  4. Тесты: попадание в кэш, вытеснение, лимит, очистка, сбой записи.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test cache_contract`
- **done**: после вытеснения/очистки БД и файлы согласованы; размер не превышает лимит; повторный трек читается из кэша.

- [ ] T014 [US1] API-эндпоинты SoundCloud: feed, search, track, playlists, likes, streams

- **scope_files**: `core/src/api/mod.rs`, `core/src/api/streams.rs`, `core/src/api/models.rs`, `core/tests/api_contract.rs`
- **steps**:
  1. Реализовать `fetch_feed`, `fetch_search`, `fetch_track`, `fetch_playlists`, `fetch_playlist`, `fetch_likes`.
  2. Реализовать `resolve_stream` с обновлением истёкшего URL ровно один раз и ошибкой `stream` при повторе.
  3. Реализовать `set_like` и интеграцию с кэшем метаданных/лайков.
  4. Тесты на моках: пагинация, пустые результаты, 403 на стриме, обновление URL.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test api_contract`
- **done**: FR-002…FR-007 покрыты тестами; сеть не используется в обход ядра.

- [ ] T015 [US1] Полная FFI-поверхность API/auth/cache

- **scope_files**: `core/src/ffi/mod.rs`, `core/src/ffi/session.rs`, `core/src/ffi/errors.rs`, `core/include/soundcore.h`, `core/tests/ffi_contract.rs`
- **steps**:
  1. Реализовать функции из `contracts/core-c-api.h` для API, auth, local, cache (возврат JSON-строк с `soundcore_string_free`).
  2. Обеспечить отсутствие паник через FFI (`catch_unwind`/валидация указателей), корректные коды ошибок.
  3. Перегенерировать `soundcore.h` и проверить контракт.
  4. Расширить `ffi_contract.rs` на все методы: NULL, неверные аргументы, повторный destroy.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test ffi_contract`; `cargo run --manifest-path core/Cargo.toml --bin cbindgen-check` (или `cargo build` + `git diff --exit-code core/include/soundcore.h`)
- **done**: все объявленные функции реализованы и покрыты контрактными тестами; утечек строк нет.

- [ ] T016 [US1] Очередь событий ядра и диспетчер событий

- **scope_files**: `core/src/ffi/events.rs`, `core/src/ffi/session.rs`, `core/tests/events_contract.rs`
- **steps**:
  1. Реализовать ограниченную lock-free очередь событий с монотонным `seq`, `timestamp_ms`, `track_id`.
  2. Реализовать `PlaybackStateChanged`, `TrackChanged`, `LikeChanged`, `Error` по `contracts/events.md`.
  3. Реализовать `soundcore_event_poll` и геттеры без блокировки аудиопотока.
  4. Тесты: порядок `seq`, переполнение → `Error` без блокировки producer, пустая очередь = 0.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test events_contract`
- **done**: события упорядочены и валидны; формирование событий не выполняется в audio-callback.

- [ ] T017 [US4] Настройки кэша, очистка и событие `CacheStatus`

- **scope_files**: `core/src/cache/db.rs`, `core/src/cache/audio_cache.rs`, `core/src/ffi/session.rs`, `core/tests/events_contract.rs`
- **steps**:
  1. Реализовать чтение/запись `settings` (`cache_limit_bytes`, `cache_policy`, `output_preferences`, `last_preset_id`, `theme`).
  2. Реализовать вычисление статистики кэша и отправку `CacheStatus`.
  3. Добавить FFI-функции настроек/очистки (или через settings JSON) и тесты изменения лимита/очистки.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test events_contract --test cache_contract`
- **done**: лимит кэша применяется на лету; `CacheStatus` отражает фактические байты/записи/вытеснения.

- [ ] T018 [US3] Синхронизация лайков с оптимистичным откатом

- **scope_files**: `core/src/api/models.rs`, `core/src/cache/db.rs`, `core/src/ffi/session.rs`, `core/tests/api_contract.rs`
- **steps**:
  1. Реализовать optimistic update `tracks.is_liked` / `likes.sync_state` при `set_like`.
  2. При ошибке сети откатить состояние и отправить `LikeChanged`/`Error`.
  3. Реализовать повторную синхронизацию `pending` при следующем успешном запросе.
  4. Тесты на успех, ошибку, повтор.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test api_contract`
- **done**: UI-состояние не расходится с сервером после ошибки; события `LikeChanged` отражают фактические переходы.

- [ ] T019 [US1] M1 Checkpoint: интеграция ядра и контрактов

- **scope_files**: `core/tests/api_contract.rs`, `core/tests/auth_contract.rs`, `core/tests/cache_contract.rs`, `core/tests/ffi_contract.rs`, `core/tests/events_contract.rs`
- **steps**:
  1. Прогнать все тесты M1 и clippy.
  2. Проверить соответствие `core/include/soundcore.h` контракту.
  3. Проверить отсутствие сети/кэша вне соответствующих модулей (аудит импортов).
- **verify**: `cargo test --manifest-path core/Cargo.toml && cargo clippy --manifest-path core/Cargo.toml -- -D warnings`
- **done**: все тесты M1 зелёные; нарушения границ слоёв не обнаружены; M2 можно начинать.

---

## M2 — Декодер, DSP, очередь и аудиотракт

- [ ] T020 [US1] Полный декодер: SoundCloud HLS/progressive + локальные FLAC/WAV/ALAC

- **scope_files**: `core/src/decode/mod.rs`, `core/src/decode/stream.rs`, `core/src/decode/local.rs`, `core/src/decode/hls.rs`, `core/tests/decode_contract.rs`
- **steps**:
  1. Расширить `PcmSource` до полноценного декодера с буферизацией, seek и обработкой конца потока.
  2. Реализовать HLS-сегменты (плейлист, последовательность сегментов, переключение качества/варианта при ошибке).
  3. Реализовать локальные FLAC/WAV/ALAC с метаданными формата; ошибки битого/отсутствующего файла.
  4. Интегрировать чтение из аудиокэша (готовые байты) без сетевых запросов.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test decode_contract`
- **done**: все заявленные форматы декодируются; seek/конец потока/битые данные обрабатываются без паник; кэш исключает повторную загрузку.

- [ ] T021 [P] [US2] Ресемплинг `rubato` для 44.1/48/96/192 кГц

- **scope_files**: `core/src/dsp/resample.rs`, `core/tests/dsp_numeric.rs`
- **steps**:
  1. Обернуть `rubato` с выбором качества и предвыделенными буферами.
  2. Реализовать bypass ресемплера при совпадении частот источника и устройства.
  3. Покрыть тестами преобразования 44.1↔48↔96↔192 (частота, длина, отсутствие NaN, качество).
- **verify**: `cargo test --manifest-path core/Cargo.toml --test dsp_numeric resample`
- **done**: ресемплинг корректен на всех парах частот; при равных частотах сигнал проходит без изменений.

- [ ] T022 [P] [US2] Параметрический EQ: все типы RBJ biquad, до 16 полос

- **scope_files**: `core/src/dsp/biquad.rs`, `core/src/dsp/mod.rs`, `core/tests/dsp_numeric.rs`, `core/tests/dsp_null.rs`
- **steps**:
  1. Реализовать типы `peaking|low_shelf|high_shelf|low_pass|high_pass|band_pass|notch|all_pass` по RBJ.
  2. Реализовать цепочку 1..16 полос с независимыми состояниями и `enabled`.
  3. Добавить плавное обновление коэффициентов без разрыва звука (сглаживание/ramp).
  4. Численные тесты АЧХ (±0.5 дБ, 20 Гц–20 кГц), устойчивость, частота Найквиста.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test dsp_numeric --test dsp_null`
- **done**: SC-003 выполняется; все типы фильтров проходят тесты; нет NaN/Inf и щелчков при смене параметров.

- [ ] T023 [P] [US2] Preamp/headroom с плавным gain ramp

- **scope_files**: `core/src/dsp/preamp.rs`, `core/tests/dsp_numeric.rs`
- **steps**:
  1. Реализовать preamp в дБ (`-24..+24`) с преобразованием в линейный gain.
  2. Реализовать плавный ramp при изменении preamp/включении bypass.
  3. Тесты: точность усиления, ramp без щелчка, граничные значения.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test dsp_numeric preamp`
- **done**: preamp применяется до EQ; изменение параметров не даёт кликов; тесты зелёные.

- [ ] T024 [P] [US2] Lookahead-лимитер с компенсацией задержки

- **scope_files**: `core/src/dsp/limiter.rs`, `core/tests/dsp_numeric.rs`
- **steps**:
  1. Реализовать lookahead-лимитер: ceiling, lookahead, release, предвыделенные буферы.
  2. Учесть задержку lookahead в тракте (для sample-aligned bypass).
  3. Тесты: перегруженный сигнал не превышает ceiling (SC-005), release, прозрачность ниже порога, задержка.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test dsp_numeric limiter`
- **done**: на тестовых сигналах нет сэмплов выше потолка; задержка учтена; тесты проходят.

- [ ] T025 [P] [US2] A/B bypass без щелчков + null-тест

- **scope_files**: `core/src/dsp/bypass.rs`, `core/src/dsp/mod.rs`, `core/tests/dsp_null.rs`, `core/tests/dsp_numeric.rs`
- **steps**:
  1. Реализовать wet/dry кроссфейд (5–10 мс) с выравниванием задержки DSP-цепочки.
  2. Реализовать bypass-on: выход = dry с компенсацией задержки; bypass-off: плавный возврат wet.
  3. Тесты: unity-цепочка + bypass = нулевой остаток; переключение на синусе/импульсе без выбросов > −60 dBFS.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test dsp_null --test dsp_numeric bypass`
- **done**: SC-004 и null-тест проходят; переключение A/B не создаёт слышимых артефактов.

- [ ] T026 [US2] Пресеты EQ: модель, валидация, экспорт/импорт

- **scope_files**: `core/src/dsp/preset.rs`, `core/tests/preset_contract.rs`, `core/src/ffi/session.rs`
- **steps**:
  1. Реализовать модель пресета по `contracts/preset.schema.json` (`schema_version=1`).
  2. Реализовать валидацию (диапазоны, типы, число полос) и атомарное применение.
  3. Реализовать экспорт/импорт JSON через FFI; ошибка импорта не меняет активный пресет.
  4. Тесты: round-trip, неизвестная версия, некорректные поля, отсутствующий файл.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test preset_contract`
- **done**: SC-011 выполняется; импорт валидного пресета сохраняет все параметры; невалидный отклоняется безопасно.

- [ ] T027 [US2] Композиция DSP-пайплайна и атомарные снимки параметров

- **scope_files**: `core/src/dsp/mod.rs`, `core/src/ffi/session.rs`, `core/src/ffi/ring.rs`, `core/tests/dsp_null.rs`
- **steps**:
  1. Собрать цепочку preamp → EQ → resample (если нужен) → limiter → bypass.
  2. Реализовать версионируемый снимок `DspParams` (атомарная публикация из UI-потока, чтение worker-ом).
  3. Гарантировать отсутствие аллокаций/локов на кадр после инициализации; проверить RT-аудит.
  4. Интеграционный тест: bypass/смена частот/смена параметров на лету.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test dsp_null --test dsp_numeric`
- **done**: цепочка работает end-to-end; параметры применяются без разрыва звука; RT-требования соблюдены.

- [ ] T028 [US1] Очередь воспроизведения и транспорт (play/pause/seek/next/previous)

- **scope_files**: `core/src/ffi/session.rs`, `core/src/ffi/events.rs`, `core/tests/playback_contract.rs`
- **steps**:
  1. Реализовать очередь треков (set_queue, current_index, next/previous), repeat/shuffle.
  2. Реализовать play_track/pause/resume/stop/seek_ms с переходами состояний из `data-model.md`.
  3. Реализовать события `TrackChanged`, `QueueChanged`, `PlaybackStateChanged`, `Position`.
  4. Тесты: переходы, конец трека, seek, пауза (нет фоновой активности), ошибки.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test playback_contract`
- **done**: FR-009 и переходы состояний работают; при паузе генерация `Position` прекращается; ошибки не ломают очередь.

- [ ] T029 [US1] Ring buffer, underrun и события `Buffer`/`Position`

- **scope_files**: `core/src/ffi/ring.rs`, `core/src/ffi/events.rs`, `core/src/ffi/session.rs`, `core/tests/events_contract.rs`, `core/tests/ffi_contract.rs`
- **steps**:
  1. Реализовать `soundcore_pull_pcm`: заполнение тишиной при underrun, флаг `out_underrun`, без аллокаций/локов.
  2. Реализовать события `Buffer` (buffering/ready/underrun_recovered) и `Position` (≥ 4 Гц, старт/seek/пауза).
  3. Ограничить очередь событий; переполнение → `Error`, неблокирующее.
  4. Тесты: underrun/восстановление, монотонность `seq`, отсутствие блокировок.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test events_contract --test ffi_contract`
- **done**: underrun не роняет поток; события соответствуют контракту; RT-аудит чистый.

- [ ] T030 [US1] Согласование выходного формата и события `OutputFormat`

- **scope_files**: `core/src/ffi/session.rs`, `core/src/ffi/events.rs`, `core/tests/output_format_contract.rs`
- **steps**:
  1. Реализовать `soundcore_output_opened/closed` с фактическим форматом/backend/bit_perfect.
  2. Реализовать несоответствие requested/actual, смену частоты между треками и fallback-причину.
  3. Отправлять `OutputFormat` при старте, смене трека/устройства и включении DSP.
  4. Тесты на все переходы.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test output_format_contract`
- **done**: события достоверно отражают фактический выход; при несовместимом формате есть `fallback_reason`.

- [ ] T031 [US1] M2 Checkpoint: DSP + FFI + события

- **scope_files**: `core/tests/dsp_numeric.rs`, `core/tests/dsp_null.rs`, `core/tests/ffi_contract.rs`, `core/tests/events_contract.rs`, `core/tests/preset_contract.rs`, `core/tests/playback_contract.rs`, `core/tests/output_format_contract.rs`
- **steps**:
  1. Прогнать все тесты M2 и clippy.
  2. Проверить, что `soundcore.h` обновлён под все новые функции.
  3. Проверить RT-инварианты (нет аллокаций/мьютексов в audio-callback/`pull_pcm`).
- **verify**: `cargo test --manifest-path core/Cargo.toml && cargo clippy --manifest-path core/Cargo.toml -- -D warnings`
- **done**: SC-003…SC-006 зелёные; M2 завершён, можно начинать клиентские UI.

---

## M3 — Windows UI, WASAPI shared, SMTC/трей, EQ-пресеты

- [ ] T032 [US1] WinUI 3 shell, P/Invoke CoreInterop, генерация design tokens

- **scope_files**: `apps/windows/BetterSoundCloud.Windows/BetterSoundCloud.Windows.csproj`, `App.xaml`, `App.xaml.cs`, `MainWindow.xaml`, `MainWindow.xaml.cs`, `Native/CoreInterop.cs`, `Design/DesignTokens.Generated.cs`, `tools/gen-tokens-windows.ps1` (или MSBuild target)
- **steps**:
  1. Создать WinUI 3 проект (.NET 8) и подключить `soundcore.dll`/`soundcore.lib` через P/Invoke к C ABI.
  2. Реализовать init/destroy handle, глобальный обработчик событий ядра (polling-таймер UI).
  3. Сгенерировать `DesignTokens.Generated.cs` из `design/tokens.json` в шаге сборки.
  4. Создать базовое окно с навигацией (сайдбар) и player bar.
- **verify**: `dotnet build apps/windows/BetterSoundCloud.Windows/BetterSoundCloud.Windows.csproj -c Debug`
- **done**: приложение запускается, создаёт/уничтожает handle ядра, использует только сгенерированные токены.

- [ ] T033 [US1] Windows: экран ручного `oauth_token` и DPAPI/Credential Manager адаптер

- **scope_files**: `apps/windows/BetterSoundCloud.Windows/Views/TokenView.xaml(.cs)`, `Platform/TokenStore.cs`, `ViewModels/TokenViewModel.cs`, `Native/CoreInterop.cs`
- **steps**:
  1. Реализовать `TokenStore` (DPAPI/Credential Manager) и передать vtable в `soundcore_create`.
  2. Реализовать экран ввода токена (скрытое поле, проверить/сохранить) без WebView.
  3. Обработать ошибки auth/сеть и успешное сохранение.
  4. Добавить unit-тесты ViewModel (пустой токен, ошибка, успех).
- **verify**: `dotnet test apps/windows/BetterSoundCloud.Windows.Tests/` (или `dotnet build` + ручной сценарий quickstart)
- **done**: FR-001 выполнен: токен не хранится в файлах/логах, экран закрывается после сохранения, WebView отсутствует.

- [ ] T034 [US1] Windows: лента, поиск, трек, плейлист, лайки, очередь

- **scope_files**: `apps/windows/BetterSoundCloud.Windows/Views/FeedView.xaml(.cs)`, `SearchView.xaml(.cs)`, `PlaylistView.xaml(.cs)`, `LikesView.xaml(.cs)`, `PlayerView.xaml(.cs)`, `ViewModels/*.cs`, `Native/CoreInterop.cs`
- **steps**:
  1. Реализовать виртуализированные списки ленты/поиска/плейлистов/лайков через FFI JSON.
  2. Реализовать пагинацию, debounce поиска, состояния загрузки/ошибки/офлайн-кэша.
  3. Реализовать play/pause/seek/next/previous и очередь, отображение позиции/буфера.
  4. Реализовать лайк с откатом при ошибке.
- **verify**: `dotnet build apps/windows/BetterSoundCloud.Windows/BetterSoundCloud.Windows.csproj -c Debug` + ручной сценарий US1/US3 из `quickstart.md`
- **done**: US1 и US3 работают на Windows; UI получает данные только через C ABI.

- [ ] T035 [US1] Windows: WASAPI shared и интеграция с аудиовыходом ядра

- **scope_files**: `apps/windows/BetterSoundCloud.Windows/Audio/WasapiOutput.cs`, `Audio/FormatNegotiator.cs`, `Native/CoreInterop.cs`
- **steps**:
  1. Реализовать вывод WASAPI shared через NAudio в формате из события `OutputFormat`.
  2. В audio-callback забирать PCM из `soundcore_pull_pcm` в предвыделенный буфер; underrun → тишина.
  3. Передавать фактический формат в `soundcore_output_opened`, обрабатывать смену устройства/частоты.
  4. Обеспечить остановку вывода на паузе/stop и отсутствие фоновой активности.
- **verify**: `dotnet build apps/windows/BetterSoundCloud.Windows/BetterSoundCloud.Windows.csproj -c Debug` + трек ≥ 30 с, переключение частот
- **done**: звук идёт через ядро; callback без аллокаций/локов; `OutputFormat` обновляется корректно.

- [ ] T036 [US1] Windows: SMTC, медиа-клавиши и трей

- **scope_files**: `apps/windows/BetterSoundCloud.Windows/Platform/Smtc.cs`, `Platform/TrayIcon.cs`, `MainWindow.xaml.cs`, `App.xaml.cs`
- **steps**:
  1. Подключить `SystemMediaTransportControls` (метаданные, play/pause/next/prev, позиция).
  2. Обработать медиа-клавиши через SMTC и синхронизировать с состоянием ядра.
  3. Реализовать иконку в трее (Win32 `Shell_NotifyIcon`): показать/скрыть, play/pause, выход.
  4. Учесть закрытие окна в трей и отсутствие фоновой активности на паузе.
- **verify**: `dotnet build apps/windows/BetterSoundCloud.Windows/BetterSoundCloud.Windows.csproj -c Debug` + ручной чек-лист SMTC/трея
- **done**: медиа-клавиши и SMTC управляют воспроизведением; трей работает; WebView отсутствует.

- [ ] T037 [US2] Windows: EQ UI, пресеты и A/B bypass

- **scope_files**: `apps/windows/BetterSoundCloud.Windows/Views/EqView.xaml(.cs)`, `ViewModels/EqViewModel.cs`, `Controls/EqGraph.cs`, `Native/CoreInterop.cs`
- **steps**:
  1. Реализовать график АЧХ (20 Гц–20 кГц, дБ) и редактор полос (частота, gain, Q, тип, enable).
  2. Реализовать preamp/headroom, лимитер (enable, ceiling, lookahead, release), тумблер A/B bypass с явным статусом.
  3. Реализовать список пресетов, сохранение, переименование, экспорт/импорт файла через FFI.
  4. Отображать ошибки импорта без смены активного пресета; изменения применять на лету.
- **verify**: `dotnet build apps/windows/BetterSoundCloud.Windows/BetterSoundCloud.Windows.csproj -c Debug` + ручной сценарий US2
- **done**: FR-010…FR-015 работают на Windows; A/B без щелчков (визуально/на слух + тесты ядра).

- [ ] T038 [US1] M3 Checkpoint: Windows MVP и использование токенов

- **scope_files**: `apps/windows/BetterSoundCloud.Windows/**`, `docs/DESIGN.md`
- **steps**:
  1. Пройти сценарии US1/US2/US3 из `quickstart.md` на Windows.
  2. Проверить отсутствие захардкоженных цветов/размеров вне `DesignTokens.Generated.cs`.
  3. Проверить паузу (нет фоновой активности/WebView) и обработку ошибок.
- **verify**: `dotnet build ... && dotnet test ...` + ручной чек-лист quickstart
- **done**: Windows MVP готов; M3 review пройден; замечания зафиксированы.

---

## M4 — Android UI (Compose), MediaSessionService, PCM-вывод, EQ-пресеты

- [ ] T039 [US1] Android: Compose shell, JNI bridge, Keystore-токен, design tokens

- **scope_files**: `apps/android/app/src/main/java/.../MainActivity.kt`, `ui/TokenScreen.kt`, `ui/theme/DesignTokens.kt`, `core/CoreBridge.kt`, `platform/TokenStore.kt`, `tools/gen-tokens-android.kts` (или Gradle task), `apps/android/app/build.gradle.kts`
- **steps**:
  1. Настроить генерацию `DesignTokens.kt` из `design/tokens.json` (Gradle task) и тему Compose (Material 3 + семантика токенов).
  2. Реализовать `CoreBridge` (JNI, только вызовы C ABI) и lifecycle handle.
  3. Реализовать `TokenStore` на Keystore/EncryptedSharedPreferences и передачу SecureStore в ядро.
  4. Реализовать экран ручного ввода токена без WebView и обработку ошибок.
- **verify**: `cd apps/android && ./gradlew :app:assembleDebug :app:testDebugUnitTest`
- **done**: приложение собирается, токен сохраняется в защищённом хранилище, токены применяются, WebView отсутствует.

- [ ] T040 [US1] Android: Media3 `MediaSessionService` (`mediaPlayback`) и адаптер `CorePlayer`

- **scope_files**: `apps/android/app/src/main/java/.../playback/PlaybackService.kt`, `playback/CorePlayer.kt`, `apps/android/app/src/main/AndroidManifest.xml`
- **steps**:
  1. Объявить `MediaSessionService` с foreground type `mediaPlayback` и необходимыми разрешениями.
  2. Реализовать `CorePlayer` (адаптер Media3 `Player`/`SimpleBasePlayer`) поверх событий/команд ядра.
  3. Реализовать медиа-уведомление, обложку, play/pause/next/prev/seek, синхронизацию позиции.
  4. Останавливать сервис/фоновую работу на паузе/остановке согласно правилам ОС.
- **verify**: `cd apps/android && ./gradlew :app:assembleDebug :app:testDebugUnitTest` + ручной сценарий с локскрином/наушниками
- **done**: MediaSessionService работает; управление с уведомления/локскрина/наушников синхронизировано с ядром; декодирование в ядре, не в ExoPlayer.

- [ ] T041 [US1] Android: кастомный PCM-вывод AudioTrack/AAudio

- **scope_files**: `apps/android/app/src/main/java/.../audio/AudioTrackOutput.kt`, `audio/AaAudioOutput.kt`, `audio/OutputRouter.kt`, `core/CoreBridge.kt`
- **steps**:
  1. Реализовать `AudioTrackOutput` (API 26+) с предвыделенным буфером и чтением ring через C ABI.
  2. Реализовать `AaAudioOutput` (AAudio) как приоритетный путь при поддержке устройством и `AudioTrack` как fallback.
  3. Сообщать фактический формат/частоту в ядро; корректно обрабатывать underrun/остановку/смену маршрута.
  4. Проверить отсутствие аллокаций/локов в аудиопотоке.
- **verify**: `cd apps/android && ./gradlew :app:assembleDebug :app:connectedDebugAndroidTest` + 30 с воспроизведения
- **done**: звук идёт через PCM-вывод приложения; Buffer/Position/OutputFormat события работают; переключение AudioTrack↔AAudio не роняет приложение.

- [ ] T042 [US1] Android: Compose-экраны ленты, поиска, плейлистов, лайков и плеера

- **scope_files**: `apps/android/app/src/main/java/.../ui/FeedScreen.kt`, `SearchScreen.kt`, `PlaylistScreen.kt`, `LikesScreen.kt`, `PlayerScreen.kt`, `MiniPlayer.kt`, `ui/AppNav.kt`, `ui/*ViewModel.kt`
- **steps**:
  1. Реализовать нижнюю навигацию (Лента, Поиск, Библиотека, Настройки) и mini-player/Now Playing.
  2. Реализовать списки ленты/поиска/плейлистов/лайков с пагинацией, скелетонами, ошибками и офлайн-баннером.
  3. Реализовать очередь, seek, play/pause, лайк с откатом.
  4. Проверить использованием только `DesignTokens.kt` (без хардкода цветов).
- **verify**: `cd apps/android && ./gradlew :app:assembleDebug :app:testDebugUnitTest` + ручной сценарий US1/US3
- **done**: US1 и US3 работают на Android; UI не содержит сети/декодирования/DSP.

- [ ] T043 [US2] Android: EQ UI, пресеты и A/B bypass

- **scope_files**: `apps/android/app/src/main/java/.../ui/EqScreen.kt`, `ui/EqViewModel.kt`, `ui/EqGraph.kt`, `core/CoreBridge.kt`
- **steps**:
  1. Реализовать Compose-график АЧХ и список полос (частота, gain, Q, тип, enable).
  2. Реализовать preamp/headroom, лимитер и переключатель A/B bypass с явным статусом.
  3. Реализовать выбор/сохранение/переименование пресетов и экспорт/импорт через Storage Access Framework.
  4. Обработать ошибки импорта без изменения активного пресета.
- **verify**: `cd apps/android && ./gradlew :app:assembleDebug :app:testDebugUnitTest` + ручной сценарий US2
- **done**: FR-010…FR-015 работают на Android; пресеты экспортируются/импортируются; A/B переключается без разрыва звука.

- [ ] T044 [US1] M4 Checkpoint: Android MVP

- **scope_files**: `apps/android/app/**`, `docs/DESIGN.md`
- **steps**:
  1. Пройти сценарии US1/US2/US3 на Android (устройство/эмулятор).
  2. Проверить отсутствие WebView, фоновой активности на паузе, утечек токена.
  3. Проверить соответствие дизайн-токенам и quickstart.
- **verify**: `cd apps/android && ./gradlew :app:assembleDebug :app:testDebugUnitTest` + ручной чек-лист quickstart
- **done**: Android MVP готов; замечания зафиксированы; M5 можно начинать.

---

## M5 — Linux UI (GTK4), PipeWire/ALSA, EQ-пресеты, общие токены

- [ ] T045 [US1] Linux: GTK4 shell, C ABI bindings, libsecret-токен, tokens

- **scope_files**: `apps/linux/Cargo.toml`, `apps/linux/src/main.rs`, `apps/linux/src/ffi.rs`, `apps/linux/src/platform/token_store.rs`, `apps/linux/resources/tokens.css`, `apps/linux/build.rs` (генерация CSS из `design/tokens.json`)
- **steps**:
  1. Реализовать bindings к `core/include/soundcore.h` без зависимости от крейта `core`.
  2. Реализовать GTK4 Application/окно с навигацией и player bar; сгенерировать `tokens.css` из `design/tokens.json`.
  3. Реализовать libsecret-адаптер SecureStore и экран ручного ввода токена.
  4. Обработать события ядра через GLib main loop (не блокируя UI).
- **verify**: `cargo build --manifest-path apps/linux/Cargo.toml` + `cargo test --manifest-path apps/linux/Cargo.toml`
- **done**: приложение запускается, токен хранится в libsecret, WebView отсутствует, стили используют сгенерированные токены.

- [ ] T046 [US1] Linux: вывод PipeWire/ALSA (общий режим) и интеграция с ядром

- **scope_files**: `apps/linux/src/audio/mod.rs`, `apps/linux/src/audio/pipewire.rs`, `apps/linux/src/audio/alsa.rs`, `apps/linux/src/audio/output.rs`, `apps/linux/src/audio/format.rs`
- **steps**:
  1. Реализовать PipeWire-вывод (приоритетный) и ALSA-fallback с предвыделенными буферами.
  2. В audio-callback читать PCM из ring (`soundcore_pull_pcm`) без аллокаций/локов; underrun → тишина.
  3. Передавать фактический формат/backend в ядро, обрабатывать смену устройства/частоты.
  4. Остановка на паузе/stop; отсутствие фоновой активности.
- **verify**: `cargo build --manifest-path apps/linux/Cargo.toml` + воспроизведение ≥ 30 с, переключение устройств/частот
- **done**: звук идёт через ядро; `OutputFormat` обновляется; PipeWire/ALSA переключаются корректно.

- [ ] T047 [US1] Linux: GTK4 экраны ленты, поиска, плейлистов, лайков и плеера

- **scope_files**: `apps/linux/src/ui/mod.rs`, `ui/player.rs`, `ui/feed.rs`, `ui/search.rs`, `ui/playlist.rs`, `ui/likes.rs`, `ui/settings.rs`
- **steps**:
  1. Реализовать списки (виртуализированные) ленты/поиска/плейлистов/лайков через FFI.
  2. Реализовать пагинацию, debounce поиска, состояния загрузки/ошибки/офлайн-кэша.
  3. Реализовать плеер: play/pause/seek/next/previous, очередь, позиция/буфер.
  4. Реализовать лайк с откатом и настройки кэша/вывода.
- **verify**: `cargo test --manifest-path apps/linux/Cargo.toml` + ручной сценарий US1/US3
- **done**: US1 и US3 работают на Linux; бизнес-логики в UI нет; используются токены.

- [ ] T048 [US2] Linux: EQ UI, пресеты и A/B bypass

- **scope_files**: `apps/linux/src/ui/eq.rs`, `apps/linux/src/ui/eq_graph.rs`, `apps/linux/src/ffi.rs`
- **steps**:
  1. Реализовать GTK4-график АЧХ (cairo) и редактор полос (частота, gain, Q, тип, enable).
  2. Реализовать preamp/headroom, лимитер, переключатель A/B bypass с явным статусом.
  3. Реализовать пресеты: выбор/сохранение/переименование/экспорт/импорт через FFI.
  4. Обработать ошибки импорта без порчи активного пресета.
- **verify**: `cargo build --manifest-path apps/linux/Cargo.toml` + ручной сценарий US2
- **done**: FR-010…FR-015 работают на Linux; A/B без щелчков; пресеты сохраняются/экспортируются.

- [ ] T049 [US1] Кросс-платформенная проверка design tokens и документации

- **scope_files**: `design/tokens.json`, `design/check-tokens.mjs`, `docs/DESIGN.md`, `apps/windows/.../Design/DesignTokens.Generated.cs`, `apps/android/.../ui/theme/DesignTokens.kt`, `apps/linux/resources/tokens.css`
- **steps**:
  1. Написать `design/check-tokens.mjs`: валидация JSON по `contracts/design-tokens.schema.json` и проверка ключей/значений.
  2. Проверить, что генераторы трёх приложений дают одинаковые семантические значения из одного JSON.
  3. Обновить `docs/DESIGN.md` при расхождениях; проверить отсутствие хардкода в UI.
- **verify**: `node design/check-tokens.mjs`
- **done**: чек-токенов зелёный; все три UI используют один источник токенов; документация актуальна.

- [ ] T050 [US1] M5 Checkpoint: все три UI MVP

- **scope_files**: `apps/linux/**`, `apps/windows/**`, `apps/android/**`, `docs/DESIGN.md`
- **steps**:
  1. Пройти US1/US2/US3 на Linux, Windows, Android.
  2. Проверить отсутствие WebView/фоновой активности на паузе на всех платформах.
  3. Проверить ошибки/офлайн-режим/пресеты и соответствие `quickstart.md`.
- **verify**: выполнить `quickstart.md` разделы M3/M5 на трёх платформах
- **done**: все три UI MVP готовы; замечания закрыты или заведены; M6 можно начинать.

---

## M6 — Bit-perfect и локальные lossless-файлы

- [ ] T051 [US5] Локальная библиотека FLAC/WAV/ALAC: импорт, метаданные, ошибки

- **scope_files**: `core/src/cache/db.rs`, `core/src/decode/local.rs`, `core/src/ffi/session.rs`, `core/tests/local_library.rs`
- **steps**:
  1. Реализовать `local_add/remove/list` с сохранением метаданных и параметров потока (см. `data-model.md Track.*`, `LocalLibraryItem`).
  2. Реализовать сканирование/проверку доступности файлов при старте (missing/corrupt → статус, без падения).
  3. Реализовать воспроизведение локальных FLAC/WAV/ALAC через общий тракт ядра.
  4. Тесты: импорт, дубликаты, удалённый/битый файл, метаданные, форматы 44.1/48/96/192.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test local_library`
- **done**: FR-017 выполнен на уровне ядра; локальные файлы играют через общий декодер/DSP; ошибки обрабатываются.

- [ ] T052 [US5] Windows: WASAPI exclusive и fallback

- **scope_files**: `apps/windows/BetterSoundCloud.Windows/Audio/WasapiOutput.cs`, `Audio/WasapiExclusiveOutput.cs`, `Audio/FormatNegotiator.cs`, `Native/CoreInterop.cs`, `ViewModels/SettingsViewModel.cs`
- **steps**:
  1. Реализовать WASAPI exclusive (event-driven) с выбором формата файла/устройства; режим auto/shared/exclusive в настройках.
  2. При недоступности exclusive/формата — fallback в shared с `fallback_reason` и уведомлением.
  3. Сообщать фактический формат/`bit_perfect` через `soundcore_output_opened`; обновлять UI-бейдж.
  4. Проверить: файлы 44.1/48/96/192; занятое устройство; отключение устройства во время игры.
- **verify**: `dotnet build apps/windows/BetterSoundCloud.Windows/BetterSoundCloud.Windows.csproj -c Debug` + ручной тест exclusive/fallback на Windows
- **done**: FR-018/FR-021 выполнены; в exclusive без DSP выход соответствует формату файла; fallback ≤ 2 с с событием `OutputFormat`.

- [ ] T053 [US5] Android 14+ USB-DAC bit-perfect + fallback ≤ 2 с

- **scope_files**: `apps/android/app/src/main/java/.../audio/UsbDacRouter.kt`, `audio/OutputRouter.kt`, `audio/AudioTrackOutput.kt`, `audio/AaAudioOutput.kt`, `audio/UsbDacOutput.kt`, `platform/UsbDeviceMonitor.kt`, `apps/android/app/src/main/AndroidManifest.xml`
- **steps**:
  1. Определять подключённый USB-DAC и поддерживаемые форматы/частоты (Android 14+ `AudioMixerAttributes`/preferred mixer attributes по результатам M0).
  2. Реализовать bit-perfect вывод PCM в исходном формате без ресемплинга при DSP bypass.
  3. Обработать отключение/несовместимость DAC: автоматический fallback в обычный тракт ≤ 2 с с событием `OutputFormat.fallback_reason`.
  4. Обновлять UI-бейдж `BIT-PERFECT`; при активном DSP помечать bit-perfect недоступным.
- **verify**: `cd apps/android && ./gradlew :app:assembleDebug :app:connectedDebugAndroidTest` + ручной тест на Android 14+ с USB-DAC (вкл/выкл DAC во время игры)
- **done**: FR-019/FR-021 выполнены; на совместимом DAC формат совпадает с файлом; отключение DAC не роняет воспроизведение.

- [ ] T054 [US5] Linux: PipeWire/ALSA bit-perfect и fallback

- **scope_files**: `apps/linux/src/audio/pipewire.rs`, `apps/linux/src/audio/alsa.rs`, `apps/linux/src/audio/format.rs`, `apps/linux/src/audio/output.rs`
- **steps**:
  1. Реализовать bit-perfect вывод PipeWire и ALSA (формат/частота файла, без ресемплинга) при DSP bypass.
  2. Реализовать fallback при недоступности формата/устройства с `fallback_reason` и уведомлением.
  3. Сообщать фактический формат/`bit_perfect` в ядро; обновлять UI-бейдж.
  4. Тесты/ручная проверка 44.1/48/96/192 + отключение устройства.
- **verify**: `cargo build --manifest-path apps/linux/Cargo.toml` + ручной тест bit-perfect/fallback на PipeWire и ALSA
- **done**: FR-020/FR-021 выполнены; bit-perfect подтверждается фактическим форматом; fallback работает.

- [ ] T055 [US5] Политика bit-perfect vs DSP и контракт `OutputFormat`

- **scope_files**: `core/src/ffi/session.rs`, `core/tests/output_format_contract.rs`, `specs/001-soundcloud-hifi-player/contracts/events.md`
- **steps**:
  1. Реализовать правило: при активном preamp/EQ/limiter/resample `bit_perfect = false` и причина `dsp_active` (кроме unity bypass).
  2. Обеспечить пересчёт/отправку `OutputFormat` при включении/выключении bypass и смене DSP-параметров.
  3. Покрыть тестами: bypass on → bit_perfect true (если формат совпал), любой активный DSP → false + причина.
  4. При необходимости уточнить `contracts/events.md` без ломки версии.
- **verify**: `cargo test --manifest-path core/Cargo.toml --test output_format_contract`
- **done**: UI всегда получает достоверный `bit_perfect`/`fallback_reason`; тесты зелёные.

- [ ] T056 [US5] Windows: экран локальной библиотеки и индикатор bit-perfect

- **scope_files**: `apps/windows/BetterSoundCloud.Windows/Views/LibraryView.xaml(.cs)`, `ViewModels/LibraryViewModel.cs`, `Controls/OutputFormatBadge.cs`, `Native/CoreInterop.cs`
- **steps**:
  1. Реализовать добавление файлов/папок, список локальной библиотеки, удаление, статус missing/corrupt.
  2. Реализовать выбор вывода (auto/shared/exclusive/bit-perfect) и отображение фактического формата/бейджа из `OutputFormat`.
  3. Реализовать воспроизведение локальных FLAC/WAV/ALAC из библиотеки.
- **verify**: `dotnet build apps/windows/BetterSoundCloud.Windows/BetterSoundCloud.Windows.csproj -c Debug` + ручной сценарий US5
- **done**: пользователь видит локальные треки, играет их и видит достоверный статус bit-perfect/fallback.

- [ ] T057 [US5] Android: экран локальной библиотеки и индикатор bit-perfect

- **scope_files**: `apps/android/app/src/main/java/.../ui/LibraryScreen.kt`, `ui/LibraryViewModel.kt`, `ui/OutputFormatBadge.kt`, `core/CoreBridge.kt`
- **steps**:
  1. Реализовать импорт локальных файлов через SAF (FLAC/WAV/ALAC) и список библиотеки со статусами.
  2. Реализовать вывод в обычный тракт/USB-DAC и отображение `OutputFormat` (формат, backend, bit-perfect, fallback).
  3. Реализовать воспроизведение локальных файлов и уведомление о fallback при отключении DAC.
- **verify**: `cd apps/android && ./gradlew :app:assembleDebug :app:testDebugUnitTest` + ручной сценарий US5
- **done**: локальная библиотека и статус bit-perfect/USB-DAC работают на Android.

- [ ] T058 [US5] Linux: экран локальной библиотеки и индикатор bit-perfect

- **scope_files**: `apps/linux/src/ui/library.rs`, `apps/linux/src/ui/output_badge.rs`, `apps/linux/src/ffi.rs`
- **steps**:
  1. Реализовать добавление файлов/папок, список локальной библиотеки, удаление и статусы.
  2. Реализовать выбор backend (auto/PipeWire/ALSA/bit-perfect) и отображение фактического `OutputFormat`.
  3. Реализовать воспроизведение локальных FLAC/WAV/ALAC и уведомление о fallback.
- **verify**: `cargo build --manifest-path apps/linux/Cargo.toml` + ручной сценарий US5
- **done**: локальная библиотека и статус bit-perfect/fallback работают на Linux.

- [ ] T059 [US5] M6 Gate: матрица устройств, bit-perfect passthrough, финальная проверка

- **scope_files**: `specs/001-soundcloud-hifi-player/m6-gate-report.md`, `specs/001-soundcloud-hifi-player/quickstart.md`, `docs/DESIGN.md`
- **steps**:
  1. Заполнить матрицу: ОС/устройство/backend/частота/битность/bit-perfect/fallback (Windows shared/exclusive, Android 14+ USB-DAC + отключение, Linux PipeWire/ALSA).
  2. Проверить bit-perfect passthrough (сравнение выходного потока с декодированным источником при bypass) и fallback ≤ 2 с.
  3. Прогнать полный `quickstart.md` и все `cargo test` / `dotnet` / `gradlew` проверки.
  4. Проверить конституцию: нет WebView/фоновой активности, нет запрещённых зависимостей, файлы ≤ 800 строк, RT-аудит.
- **verify**: полный прогон `quickstart.md` + все тестовые команды из M0–M6
- **done**: M6 PASS; SC-001…SC-011 подтверждены (где применимо); отчёт содержит фактические устройства/результаты.

---

## Dependencies & Execution Order

- **M0 (T001–T009)**: T001 → T002 → {T003, T004, T005}; T006–T008 зависят от T002/T004/T005; T009 зависит от всех M0. **Блокирует всё остальное.**
- **M1 (T010–T019)**: T010–T013 параллелимы после T002; T014 зависит от T010; T015 зависит от T010–T014; T016–T018 после T015; T019 — gate.
- **M2 (T020–T031)**: T020–T026 в основном параллелимы после M1/T019 (T021–T025 разные DSP-файлы); T027 зависит от T020–T026; T028–T030 после T027/T002; T031 — gate.
- **M3 → M4 → M5**: стартуют после T031; Windows/Android/Linux можно вести параллельно (разные каталоги). Внутри платформы: shell/tokens → auth/UI → audio/playback → EQ → checkpoint. T049 (tokens contract) — после появления генераторов всех трёх UI.
- **M6 (T051–T059)**: T051 после T031; T052–T054 параллелимы после T031/T051; T055 после T052–T054 (или параллельно с ними); T056–T058 после T051 и своих платформенных T052–T054; T059 — финальный gate.
- **Параллельные примеры**: M0: T003/T004/T005/T006/T007/T008; M1: T010/T011/T012/T013; M2: T021/T022/T023/T024/T025/T026; M3–M5: три платформы одновременно; M6: T052/T053/T054.

## MVP Scope

Минимальный вертикальный MVP: **M0 + M1 + M2 + M3 (Windows)** (или одна платформа на выбор) — токен, лента/поиск/плейлисты/лайки/кэш, воспроизведение стрима, EQ/preamp/limiter/A-B bypass, пресеты. Далее Android (M4), Linux (M5), затем Hi-Fi/bit-perfect (M6).
