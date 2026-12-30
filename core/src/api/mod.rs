//! SoundCloud HTTP API: client, models, stream resolve and pagination.
//!
//! May use the HTTP transport and [`crate::auth`] for the token. Must not use SQLite,
//! decoding, DSP or FFI (plan.md "Hard Layer Boundaries").
