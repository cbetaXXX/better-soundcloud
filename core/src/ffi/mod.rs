//! The only entry point for native applications: the versioned C ABI.
//!
//! Composition root for [`crate::api`], [`crate::auth`], [`crate::cache`],
//! [`crate::decode`] and [`crate::dsp`], plus the lock-free PCM ring, the event queue,
//! error codes and the thin JNI export.
