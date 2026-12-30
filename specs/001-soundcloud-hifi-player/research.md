# Phase 0 Research: Технические решения

## 1. Ядро и FFI

**Decision**: Один Rust-крейт `core/` (без вложенных workspace-крейтов), модули по доменам; наружу — C ABI (`cdylib`/`staticlib`) через `core/ffi`, заголовок генерируется `cbindgen` в `core/include/soundcore.h`. Клиенты используют только C ABI: Windows P/Invoke, Linux Rust-bindings к C-заголовку (без зависимости от крейта `core`), Android — тонкий JNI-экспорт в `core/ffi/jni.rs` поверх C ABI.

**Rationale**: Плоская структура и один артефакт ядра; невозможно случайно протащить UI/платформенные зависимости в ядро. C ABI — стабильная граница для трёх языков.

**Alternatives considered**:
- UniFFI — удобнее для Kotlin, но добавляет генератор и менее прозрачный ABI; отклонено ради явного C ABI и простоты контроля.
- Разные Rust-крейты на домен — больше церемонии и циклических зависимостей; отклонено ради плоской структуры.

## 2. Потоки и обмен с audio-callback

**Decision**: Dedicated worker-потоки ядра: сетевой/кэш-воркер, декодер+DPС-производитель. Готовый PCM пишется в lock-free SPSC ring (`rtrb`) фиксированного размера, который читает платформенный аудио-callback. Команды UI → ядро: атомарные параметры DSP (double-buffered snapshot / versioned atomics) и bounded command queue, обрабатываемые worker-ом (не callback). События ядра → UI: bounded lock-free очередь (seq-упорядоченная) + wakeup-примитив ОС; UI опрашивает/читает без блокировки аудио.

**Rationale**: Соответствует конституции: ноль аллокаций, мьютексов и системных вызовов в callback. `rtrb` — real-time-safe, без аллокаций в producer/consumer.

**Alternatives considered**:
- `std::sync::mpsc`/каналы с аллокациями — нарушают RT-требования; отклонено.
- Разделяемый буфер с мьютексом — запрещено конституцией.

## 3. DSP: EQ, preamp, limiter, resampling, bypass

**Decision**:
- **Biquad**: коэффициенты RBJ Audio EQ Cookbook считаются в `f64`, состояние/обработка — `f32`/`f64` (выбор фиксируется тестами), пересчёт коэффициентов при изменении параметров с плавной интерполяцией/сглаживанием, без реаллокаций.
- **Preamp/headroom**: скалярный gain в дБ до фильтров, применяется плавно (ramp) для исключения щелчков.
- **Limiter**: lookahead brickwall limiter с фиксированным окном упреждения, конфигурируемым ceiling; задержка lookahead учитывается в dry-пути bypass, чтобы A/B был sample-aligned.
- **Resampling**: `rubato` (sinc/quality preset), только когда частота источника ≠ фактической частоте устройства; в bit-perfect режиме ресемплер принудительно обходится (или формат несовместим → fallback/явное сообщение).
- **A/B bypass**: wet/dry кроссфейд ~5–10 мс по equal-power/linear ramp; при bypass = on выход равен dry-пути с компенсацией задержки DSP-цепочки (null-тест).
- **Presets**: версионированный JSON (см. `contracts/preset.schema.json`), экспорт/импорт с валидацией, без порчи текущего пресета при ошибке.

**Rationale**: Стандартные, тестируемые формулы; lookahead-лимитер даёт предсказуемый потолок; компенсация задержки — обязательное условие бесщелчкового и фазово-корректного A/B.

**Alternatives considered**:
- Zero-latency limiter без lookahead — проще, но даёт искажения на транзиентах; отклонено.
- Ресемплинг в платформенном API — нарушает «весь DSP в ядре»; отклонено.

## 4. Декодирование и SoundCloud

**Decision**: `symphonia` с фичами `mp3`, `aac`, `flac`, `wav`, `alac`, `isomp4`; SoundCloud stream resolve в `core/api/streams.rs`; поддержка HLS (m3u8) — лёгкий парсер сегментов в `core/decode/hls.rs` (без внешнего HLS-плеера); при истёкшем URL — один повторный resolve, затем ошибка. `oauth_token` передаётся в `Authorization: OAuth <token>` (поведение и точный заголовок проверяются в M0 на реальном API); никаких прокси/обходов.

**Rationale**: Единый декодер для стримов и локальных FLAC/WAV/ALAC; HLS обязателен, так как SoundCloud может отдавать сегментированные потоки.

**Alternatives considered**:
- ExoPlayer/ffmpeg для декодирования — нарушает единое ядро и RT-контроль; отклонено.
- Отдельный HLS-крейт — возможно позже, если парсер разрастётся; на старте свой минимальный парсер.

## 5. Хранилище и кэш

**Decision**: `rusqlite` (bundled) в `core/cache`; аудио — файлы в каталоге данных, в SQLite только индекс/метаданные/размер/время доступа; LRU-вытеснение по настраиваемому лимиту; транзакции и проверка согласованности «файл ↔ запись» при старте/очистке. Токен — не в SQLite: `SecureStore` vtable, передаваемый из приложения при инициализации (Windows DPAPI/Credential Manager, Android Keystore/EncryptedSharedPreferences, Linux libsecret).

**Rationale**: SQLite удобен для офлайн-метаданных и поиска; токен в ОС-хранилище по конституции.

**Alternatives considered**:
- Хранить аудио BLOB-ами в SQLite — плохо для больших файлов и стриминга; отклонено.
- Свой файловый индекс без SQLite — противоречит спецификации; отклонено.

## 6. Windows-клиент

**Decision**: C# .NET 8 + WinUI 3 (Windows App SDK); WASAPI shared/exclusive через NAudio (только обёртка вывода, без обработки звука); SMTC через `SystemMediaTransportControls` (кнопки, метаданные, позиция); медиа-клавиши — через SMTC; трей — Win32 `Shell_NotifyIcon` P/Invoke (без лишней зависимости); SecureStore — DPAPI/Credential Manager.

**Rationale**: Нативный UI и системные интеграции; минимум зависимостей; WASAPI-exclusive поддерживается NAudio.

**Alternatives considered**:
- WPF — проще, но менее современный нативный стек; WinUI 3 выбран как актуальный нативный UI.
- Прямой COM-интероп WASAPI — быстрее по зависимостям, но существенно больше кода; NAudio оправдан задачей.

## 7. Android-клиент

**Decision**: Kotlin + Jetpack Compose; Media3 `MediaSessionService` с типом foreground service `mediaPlayback`; собственный `Player`-адаптер (на базе `SimpleBasePlayer`/интерфейса Media3) поверх ядра — Media3 отвечает только за сессию, уведомление и медиа-кнопки; декодирование и DSP в ядре; вывод — собственный PCM через `AudioTrack` и/или AAudio (выбор по устройству/задержке); на Android 14+ USB-DAC bit-perfect через `AudioMixerAttributes`/предпочтительные mixer attributes и проверку фактического формата, при неудаче/отключении — fallback в обычный тракт с событием. JNI — тонкий мост к C ABI.

**Rationale**: Соответствие конституции и спецификации; Media3 без ExoPlayer-декодера; полный контроль PCM-вывода для bit-perfect.

**Alternatives considered**:
- ExoPlayer с кастомным AudioSink — тянет декодеры ExoPlayer и размывает границу ядра; отклонено.
- Только AAudio — не на всех устройствах/версиях доступен оптимальный путь; AudioTrack как базовый путь + AAudio где доступно.

## 8. Linux-клиент

**Decision**: Лёгкий нативный UI на GTK4 (Rust, только UI; связь с ядром через C ABI); вывод — PipeWire (pipewire-rs) с fallback на ALSA (alsa-rs), bit-perfect при совпадении формата; токен — libsecret; медиа-клавиши через MPRIS (лёгкий D-Bus интерфейс) и трей, если доступен.

**Rationale**: GTK4 — стандартный лёгкий нативный тулкит Linux; PipeWire/ALSA нативно покрывают требование bit-perfect.

**Alternatives considered**:
- Electron/Tauri/WebView — запрещено/противоречит лёгкости и конституции; отклонено.
- Qt6 — тяжелее по зависимостям; отклонено.

## 9. Дизайн-токены и документация

**Decision**: `design/tokens.json` — единственный источник токенов (цвета, типографика, отступы, радиусы, движения, размеры, семантика состояний). `docs/DESIGN.md` описывает принципы, компоненты (now playing, EQ-график, A/B, индикатор bit-perfect, экран токена), платформенные адаптации и доступность. Приложения получают токены генерацией на этапе сборки (C#/Kotlin/CSS/GTK) или чтением JSON; контрактная проверка сверяет отсутствие расхождений.

**Rationale**: Единый визуальный язык без общей runtime-зависимости между приложениями.

## 10. Разрешение неопределённостей

- Точный заголовок авторизации SoundCloud и формат стримов проверяются в M0 на реальном токене; при расхождении меняется только `core/api`/`core/auth`.
- Android 14+ bit-perfect API проверяется на реальном USB-DAC в M0/M4; если конкретный API недоступен на устройстве — fallback и документирование ограничения.
- Версии зависимостей фиксируются в lock-файлах при старте M0; обновления — отдельными изменениями.
