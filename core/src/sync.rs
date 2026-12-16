//! v0.2 Local Wi-Fi LAN Interdevice Sync scaffold.
//!
//! Planned design:
//! - UDP discovery beacon on the local LAN (zero cloud, zero accounts)
//! - Direct peer HTTP/WebSocket sync of open windows, "Send to Device" URLs,
//!   bookmarks, history, and custom bangs
//! - Optional LAN discovery toggle for privacy on public Wi-Fi

pub const LAN_DISCOVERY_PORT: u16 = 47291;
pub const LAN_SYNC_PROTOCOL_VERSION: u16 = 1;
