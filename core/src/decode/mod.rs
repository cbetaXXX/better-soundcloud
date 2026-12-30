//! Decoding of SoundCloud streams and local files to interleaved `f32` PCM with
//! `symphonia`, including the minimal HLS segment parser.
//!
//! Consumes bytes only: no networking, SQLite or DSP.
