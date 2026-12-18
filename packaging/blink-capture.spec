Name:           blink-capture
# Version, Release and the changelog are updated by .github/scripts/bump-version.sh when a release is prepared.
Version:        1.1.2
Release:        1%{?dist}
Summary:        Fast screenshots and screen recordings for KDE Plasma
License:        Apache-2.0
URL:            https://github.com/almeidx/blink
Source:         %{url}/archive/v%{version_no_tilde}/blink-%{version_no_tilde}.tar.gz

BuildRequires:  cmake
BuildRequires:  gcc-c++
BuildRequires:  cmake(Qt6Widgets)
BuildRequires:  cmake(Qt6DBus)
BuildRequires:  cmake(Qt6Network)
BuildRequires:  cmake(Qt6WaylandClient)
BuildRequires:  cmake(KF6GlobalAccel)
BuildRequires:  cmake(KF6GuiAddons)
BuildRequires:  cmake(KF6ItemViews)
BuildRequires:  cmake(LayerShellQt)
BuildRequires:  pkgconfig(wayland-client)
BuildRequires:  pkgconfig(wayland-scanner)
BuildRequires:  pkgconfig(libpipewire-0.3) >= 1.0
BuildRequires:  pkgconfig(libavcodec)
BuildRequires:  pkgconfig(libavformat)
BuildRequires:  pkgconfig(libavfilter)
BuildRequires:  pkgconfig(libavutil)
BuildRequires:  pkgconfig(libswscale)
BuildRequires:  pkgconfig(zlib)
BuildRequires:  desktop-file-utils
# Owns the hicolor directories the icons install into.
Requires:       hicolor-icon-theme
# Called blink up to 0.1.1-alpha.1, a name the AUR's Blink SIP client also uses.
Obsoletes:      blink < 0.1.1~alpha.2

%description
Blink takes screenshots of a region, a window or the whole screen and records
the screen with system audio and the microphone, inspired by ShareX. Captures
go straight to the clipboard and can be uploaded to S3-compatible storage. It
lives in the system tray and uses KWin's own capture APIs.

%prep
%autosetup -n blink-%{version_no_tilde}

%build
%cmake
%cmake_build

%install
%cmake_install

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/blink.desktop

%files
%license LICENSE
%doc README.md
%{_bindir}/blink
%dir %{_libexecdir}/blink
%{_libexecdir}/blink/blink-recorder
%{_datadir}/applications/blink.desktop
%{_datadir}/icons/hicolor/*/apps/blink.png
%{_datadir}/icons/hicolor/*/apps/blink.svg

%changelog
* Fri Dec 18 2026 almeidx - 1.1.2-1
- Update to 1.1.2

* Sat Dec 12 2026 almeidx - 1.1.1-1
- Update to 1.1.1

* Mon Dec 07 2026 almeidx - 1.1.0-1
- Update to 1.1.0

* Sun Nov 15 2026 almeidx - 1.0.2-1
- Update to 1.0.2

* Sun Nov 15 2026 almeidx - 1.0.1-1
- Update to 1.0.1

* Tue Nov 03 2026 almeidx - 1.0.0-1
- Update to 1.0.0

* Thu Oct 15 2026 almeidx - 0.1.1~alpha.2-1
- Update to 0.1.1-alpha.2

* Wed Oct 14 2026 almeidx - 0.1.1~alpha.1-1
- Update to 0.1.1-alpha.1

* Tue Oct 13 2026 almeidx - 0.1.0-1
- Initial package
