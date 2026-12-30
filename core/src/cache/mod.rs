//! SQLite schema and migrations, plus the audio-file cache with LRU eviction.
//!
//! File-system and `rusqlite` access only: no networking, decoding or DSP.
