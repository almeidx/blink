# Blink

Fast, native screenshot and screen recording tool for KDE Plasma, inspired by ShareX.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/screenshot-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="assets/screenshot-light.png">
  <img src="assets/screenshot-light.png" alt="Blink's region capture: an area being selected over a desktop with drawings on it" width="960">
</picture>

## Features

- **Region capture**: freezes the screens; drag an area or click a window.
- **Annotations**: draw rectangles, arrows, freehand lines and numbered steps on the frozen screens, in a choice of
  colours, before picking the area.
- **Window** and **full screen** capture.
- **Screen recording** of a region or window to MP4, with system audio and microphone, GPU-accelerated where available.
- **Clipboard**: every capture is copied, ready to paste.
- **Library** of saved screenshots and recordings, grouped by day, month or year.
- **S3 upload** to any S3-compatible storage, with the link copied to the clipboard.
- **Custom file and upload paths** with date, time and random placeholders.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="assets/library-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="assets/library-light.png">
  <img src="assets/library-light.png" alt="Blink's library of saved screenshots and recordings, grouped by day" width="1000">
</picture>

## Install

On Arch Linux and Fedora, Blink comes from a package repository and updates with the rest of the system.

```sh
# Arch
curl -fsSL https://pkgs.almeidx.dev/key.asc | sudo pacman-key --add -
sudo pacman-key --lsign-key E24E5216F8F7623055A806469D332CA71800DFB8
printf '\n[almeidx]\nServer = https://pkgs.almeidx.dev/arch/$arch\n' | sudo tee -a /etc/pacman.conf
sudo pacman -Sy blink-capture
```

```sh
# Fedora
sudo tee /etc/yum.repos.d/almeidx.repo << 'EOF'
[almeidx]
name=almeidx
baseurl=https://pkgs.almeidx.dev/fedora/$releasever/$basearch
gpgcheck=1
repo_gpgcheck=1
gpgkey=https://pkgs.almeidx.dev/key.asc
skip_if_unavailable=1
EOF
sudo dnf install blink-capture
```

The Fedora package is for Fedora 45. GPU encoding there needs the
[RPM Fusion hardware codecs](https://rpmfusion.org/Howto/Multimedia#Hardware_Accelerated_Codec).

## Usage

Blink lives in the system tray. Shortcuts can be changed in System Settings > Keyboard > Shortcuts.

| Shortcut       | Action                    |
| -------------- | ------------------------- |
| `Print`        | Capture a region          |
| `Shift+Print`  | Capture the full screen   |
| `Meta+Print`   | Capture the active window |
| `Meta+Shift+R` | Start or stop recording   |

During a region capture, the toolbar at the top switches between selecting and drawing, undoes the last drawing and
picks the colour. Right click a drawing to remove it.

| Key       | Action                                                    |
| --------- | --------------------------------------------------------- |
| `S`       | Select the area to capture                                |
| `R`       | Draw rectangles                                           |
| `A`       | Draw arrows                                               |
| `F`       | Draw freehand                                             |
| `N`       | Add numbered steps: each click places the next number     |
| `1` – `6` | Pick the colour                                           |
| `Ctrl+Z`  | Undo the last drawing                                     |
| `Enter`   | Capture what is highlighted, or the screen while drawing  |
| `Esc`     | Cancel                                                    |

## Build from source

Requires Qt 6.10+, KDE Frameworks 6, LayerShellQt 6.6+, plasma-wayland-protocols, PipeWire 1.0+, FFmpeg 7.1+, CMake
and a C++23 compiler.

```sh
# Arch
cd packaging && makepkg -sfi

# Fedora
sudo dnf install rpm-build
sudo dnf builddep packaging/blink-capture.spec
rpmbuild -bb --build-in-place --define "_topdir $PWD/rpmbuild" packaging/blink-capture.spec
sudo dnf install ./rpmbuild/RPMS/*/blink-capture-[0-9]*.rpm
```

## License

[Apache License 2.0](LICENSE)
