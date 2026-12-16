# Nanami Browser

A minimal, ultra light personal browser built for Windows (native Win32 C++20 + WebView2) and Android (native Kotlin + Jetpack Compose + System WebView), powered by a shared Rust core (`nanami-core`).

## Philosophy (v0.1)
- **Zero tabs**: One window equals one page. Press `Ctrl+N` on Windows or tap **New** on Android to open another window (using Windows Taskbar / `Alt+Tab` and Android Document Recents as your natural switcher).
- **Nanami Sidebar Rail + Spotlight**: Slim OLED dark left rail (`#0A0A0D` + `#10B981` emerald) with a centered Spotlight overlay (`Ctrl+L` or click **Go**) for URLs, search bangs (`!g`, `!yt`, `!gh`, `!w`, `!ddg`), and quick commands (`:default`, `:new`, `:home`).
- **Default Browser Ready**: Registers `http` and `https` handlers cleanly on both Windows (`HKCU`, no admin prompt) and Android.
- **Built to Grow**: Designed for incremental features, starting with local Wi-Fi LAN interdevice sync in v0.2 inside `core/src/sync.rs`.

## Structure
- `core/` — Shared Rust core (`nanami_core.dll` for Windows C ABI, `libnanami_core.so` for Android JNI)
- `desktop/` — Native Win32 C++20 + Microsoft WebView2 shell
- `android/` — Native Kotlin + Jetpack Compose + Android WebView shell
- `.github/workflows/build.yml` — Automated CI builds for Windows x64 and Android arm64-v8a
