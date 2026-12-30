//! `oauth_token` lifecycle, `/me` validation and the `SecureStore` adapter.
//!
//! The token is persisted only through the secure store handed in by the application
//! and is never logged or written to SQLite (constitution II).
