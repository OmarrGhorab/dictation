# Releasing

1. Raise `version` in `app/package.blood` and merge that to `main`.
2. In the Actions tab, open **Release**, choose **Run workflow**, turn on **Publish the release** and run it.

It builds the four downloads, opens each one on a clean machine, and publishes only if all four open. Without **Publish the release** it stops before publishing, and the downloads are attached to the run.

| Download | For |
|---|---|
| `Dictation-windows-x64-setup.exe` | Windows 10 and 11, 64-bit |
| `Dictation-macos-arm64.dmg` | Apple Silicon Macs, macOS 15 or newer |
| `Dictation-macos-x64.dmg` | Intel Macs, macOS 15 or newer |
| `Dictation-linux-x64.AppImage` | 64-bit desktops with glibc 2.38 or newer, such as Ubuntu 24.04 |

The names have no version in them, so `https://github.com/OmarrGhorab/dictation/releases/latest/download/<name>` always gives the newest release.

## Not signed yet

Windows SmartScreen and macOS Gatekeeper warn people who download the app, because it is not signed. Fixing that needs a Windows code signing certificate and an Apple Developer ID, stored as repository secrets, and signing steps in `packaging/`.
