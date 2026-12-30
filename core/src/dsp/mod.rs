//! Pure PCM processing: RBJ biquads, preamp, lookahead limiter, `rubato` resampling,
//! A/B bypass and presets.
//!
//! No I/O, no threads and no allocations after initialisation (constitution III).
//! This module knows nothing about the other core modules.
