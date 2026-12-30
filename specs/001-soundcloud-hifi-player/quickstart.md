# Quickstart Validation Guide

Руководство для проверки плана по этапам. Команды/пути появляются по мере реализации; ниже — ожидаемые точки входа и сценарии.

## Предпосылки

- Rust stable (edition 2024), C-тулчейн для `cbindgen`/FFI.
- Windows: .NET 8 SDK, Windows App SDK workload.
- Android: Android Studio/SDK (API 35), NDK для сборки `core` под Android, устройство/эмулятор; для bit-perfect — устройство с Android 14+ и USB-DAC.
- Linux: GTK4 dev, PipeWire и/или ALSA dev, libsecret dev.
- Валидный `oauth_token` SoundCloud для интеграционных проверок (передавать через переменную окружения/ввод, не коммитить).

## M0 Spike Check (1–3 дня, до UI)

1. **Токен**: запустить core-харнес проверки токена (переменная окружения `SC_TOKEN`, в логи не попадает).
   - Ожидание: валидный токен → успех и профиль; невалидный → стабильная ошибка `SOUNDCORE_ERR_AUTH` с кодом, без падения.
2. **Core → PCM**: запустить харнес на локальном FLAC/WAV и на реальном стриме.
   - Ожидание: PCM f32, корректные sample rate/channels; biquad peaking применяется, bypass даёт null-результат.
3. **Windows probe**: `apps/windows` headless-харнес (WASAPI shared) играет поток/файл ≥ 30 с; события `OutputFormat`/`Position` доходят.
4. **Linux probe**: `apps/linux` headless-харнес (PipeWire или ALSA) играет ≥ 30 с; события доходят.
5. **Android probe**: `apps/android` instrumentation/Activity probe (AudioTrack/AAudio) играет ≥ 30 с через JNI/C ABI; события доходят.
6. **RT-аудит**: в audio-callback нет аллокаций/мьютексов/сетевых вызовов; underrun при буфере 512–1024 отсутствует на 60-секундном прогоне.
7. **Пауза**: при паузе нет фоновой сетевой/вычислительной активности и WebView-процессов.

Гейт M0 пройден только при выполнении всех пунктов; результаты фиксируются в `research.md`/PR.

## M1–M2: Core и DSP

После реализации ожидаемые проверки:

- `cargo test --manifest-path core/Cargo.toml` — все тесты зелёные:
  - `tests/dsp_numeric.rs`: АЧХ RBJ-полос (±0.5 дБ, 20 Гц–20 кГц), устойчивость, лимитер (ceiling), ресемплинг 44.1/48/96/192.
  - `tests/dsp_null.rs`: unity EQ + bypass = bit-exact/нулевой остаток; A/B без щелчков (нет выбросов > −60 dBFS на тестовом сигнале).
  - `tests/ffi_contract.rs`: создание/уничтожение, ошибки аргументов, отсутствие паник через FFI, освобождение строк.
  - `tests/events_contract.rs`: монотонность `seq`, порядок событий, `Position`/`Buffer`/`OutputFormat`/`Error`, переполнение очереди.
  - `tests/cache_contract.rs`: миграции, LRU-вытеснение, согласованность файлов и БД.
- `core/include/soundcore.h` соответствует `contracts/core-c-api.h` (проверка диффа при ревью/CI).
- Round-trip пресета: экспорт → импорт → идентичные параметры; невалидный пресет отклоняется без порчи активного.

## M3: Клиенты MVP

- Windows: ввод токена, лента, поиск, плейлист, лайк, play/pause/seek, EQ, A/B bypass; WASAPI shared; SMTC и медиа-клавиши; трей; при паузе нет фоновой активности.
- Android: Compose-экраны, Media3 `MediaSessionService` с `mediaPlayback`, уведомление/медиа-кнопки работают; вывод через AudioTrack/AAudio; ручной токен; нет WebView.
- Linux: GTK4-экраны, вывод PipeWire/ALSA; ручной токен; libsecret.
- Все три UI используют `design/tokens.json` (проверка: нет захардкоженных цветов/отступов вне токенов); визуальная проверка по `docs/DESIGN.md`.

## M4: Локальный Hi-Fi и bit-perfect

- Импорт локальных FLAC/WAV/ALAC разных частот (44.1/48/96/192) и воспроизведение.
- Windows: WASAPI exclusive играет в формате файла; при занятом устройстве/неподдерживаемом формате — fallback в shared с `OutputFormat.fallback_reason`.
- Android 14+ USB-DAC: bit-perfect при совместимом DAC; отключение DAC во время игры → fallback ≤ 2 с, воспроизведение продолжается, событие `OutputFormat` с причиной.
- Linux: PipeWire/ALSA bit-perfect; недоступность → fallback с уведомлением.
- При включённом EQ/preamp/limiter событие `OutputFormat.bit_perfect = false` и явная причина.

## Сквозные проверки спецификации

- Офлайн: после загрузки ленты/трека отключить сеть → метаданные и закэшированный трек доступны.
- Ошибки: 401/403, истёкший stream URL, битый локальный файл, отключение устройства — понятные сообщения, без падений и зависаний.
- Безопасность: токен отсутствует в БД, логах и крэш-репортах; нет прокси/обходов; нет фонового WebView.
