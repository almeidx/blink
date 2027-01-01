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

On Arch Linux, RHEL 10 and Ubuntu 26.04, Blink comes from a package repository and updates with the rest of the system.

### 1. Add the repository

You only need to do this once. [My other apps](https://almeidx.dev/projects) come from the same repository.

```sh
# Arch
curl -fsSL https://pkgs.almeidx.dev/key.asc | sudo pacman-key --add -
sudo pacman-key --lsign-key E24E5216F8F7623055A806469D332CA71800DFB8
grep -q '^\[almeidx\]' /etc/pacman.conf ||
  printf '\n[almeidx]\nServer = https://pkgs.almeidx.dev/arch/$arch\n' | sudo tee -a /etc/pacman.conf
```

```sh
# RHEL 10, AlmaLinux 10, Rocky Linux 10
sudo tee /etc/yum.repos.d/almeidx.repo << 'EOF'
[almeidx]
name=almeidx
baseurl=https://pkgs.almeidx.dev/rpm/$basearch
gpgcheck=1
repo_gpgcheck=1
gpgkey=https://pkgs.almeidx.dev/key.asc
EOF
```

```sh
# Ubuntu 26.04
sudo install -d /etc/apt/keyrings
sudo curl -fsSL https://pkgs.almeidx.dev/key.asc -o /etc/apt/keyrings/almeidx.asc
echo "deb [signed-by=/etc/apt/keyrings/almeidx.asc] https://pkgs.almeidx.dev/apt stable main" |
  sudo tee /etc/apt/sources.list.d/almeidx.list
```

### 2. Install Blink

```sh
# Arch
sudo pacman -Syu blink-capture
```

```sh
# RHEL 10, AlmaLinux 10, Rocky Linux 10, with EPEL enabled
sudo dnf install blink-capture
```

```sh
# Ubuntu 26.04
sudo apt update && sudo apt install blink-capture
```

Arch is the main target. The RPM is built on AlmaLinux 10, where KDE Frameworks, LayerShellQt and FFmpeg come from
[EPEL](https://docs.fedoraproject.org/en-US/epel/), and the Debian package on Ubuntu 26.04. Both get less testing, and
each installs only where FFmpeg has the major version it was built with.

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

Requires Qt 6.10+, KDE Frameworks 6, LayerShellQt 6.6+, PipeWire 1.0+, FFmpeg 7.1+, CMake and a C++23 compiler.

```sh
# Arch
cd packaging && makepkg -sfi

# RHEL 10, with the CRB and EPEL repositories enabled
sudo dnf install rpm-build 'dnf-command(builddep)'
sudo dnf builddep packaging/blink-capture.spec
rpmbuild -bb --build-in-place --define "_topdir $PWD/rpmbuild" packaging/blink-capture.spec
sudo dnf install ./rpmbuild/RPMS/*/blink-capture-[0-9]*.rpm

# Ubuntu 26.04
sudo apt install cmake ninja-build g++ pkg-config file dpkg-dev qt6-base-dev qt6-base-private-dev qt6-wayland-dev \
  libkf6globalaccel-dev libkf6guiaddons-dev libkf6itemviews-dev liblayershellqtinterface-dev libwayland-dev \
  libpipewire-0.3-dev libavcodec-dev libavformat-dev libavfilter-dev libavutil-dev libswscale-dev zlib1g-dev
cmake -S . -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
(cd build && cpack -G DEB)
sudo apt install ./build/blink-capture_*.deb
```

## License

[Apache License 2.0](LICENSE)
