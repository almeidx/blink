cmake_minimum_required(VERSION 3.25)
# Release version (semver, may carry a -alpha.N/-beta.N/-rc.N suffix). Bumped by
# .github/scripts/bump-version.sh together with packaging/; project() only takes the numeric part.
set(BLINK_VERSION 1.1.1)
string(REGEX MATCH "^[0-9]+\\.[0-9]+\\.[0-9]+" BLINK_VERSION_NUMERIC "${BLINK_VERSION}")
# C for the Wayland protocol glue that wayland-scanner generates.
project(blink VERSION ${BLINK_VERSION_NUMERIC} DESCRIPTION "Screenshots and screen recordings for KDE Plasma" LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON) # build/compile_commands.json, which clangd finds

include(GNUInstallDirs)
include(CheckIPOSupported)
check_ipo_supported(RESULT BLINK_IPO LANGUAGES CXX)

# LayerShellQt 6.6 itself needs Qt 6.10 (its QT_MIN_VERSION); the floor cannot be lower than that.
find_package(Qt6 6.10 REQUIRED COMPONENTS Widgets DBus Network WaylandClient)
find_package(KF6GlobalAccel 6.0 REQUIRED)
find_package(KF6GuiAddons 6.0 REQUIRED)
find_package(KF6ItemViews 6.0 REQUIRED)
# 6.6 added Window::setScreen, which recording.cpp and regionselector.cpp use to pin layer surfaces to a screen.
find_package(LayerShellQt 6.6 REQUIRED)
find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(Wayland REQUIRED IMPORTED_TARGET wayland-client)
# 1.0: capture.cpp targets the screencast stream with PW_KEY_TARGET_OBJECT (0.3.44) and relies on node.dont-fallback,
# which WirePlumber honours from 0.5 (PipeWire 1.0.2+).
pkg_check_modules(PipeWire REQUIRED IMPORTED_TARGET libpipewire-0.3>=1.0)
# FFmpeg 7.1 or newer: avcodec_get_supported_config replaced AVCodec::pix_fmts.
pkg_check_modules(FFmpeg REQUIRED IMPORTED_TARGET libavcodec>=61.19 libavformat libavfilter libavutil libswscale)
qt_standard_project_setup()

add_compile_options(-Wall -Wextra -Wpedantic)

set(BLINK_RECORDER_PATH "${CMAKE_INSTALL_FULL_LIBEXECDIR}/blink/blink-recorder")

# Screen recorder, run by the tray app for each recording: plain C++, no Qt. PipeWire in, FFmpeg out.
add_executable(blink-recorder
    recorder/audioencoder.cpp recorder/audioencoder.h
    recorder/capture.cpp recorder/capture.h
    recorder/clock.h
    recorder/diagnostic.h
    recorder/events.cpp recorder/events.h
    recorder/ffmpeg.cpp recorder/ffmpeg.h
    recorder/framequeue.cpp recorder/framequeue.h
    recorder/main.cpp
    recorder/mixer.cpp recorder/mixer.h
    recorder/muxer.cpp recorder/muxer.h
    recorder/thumbnail.cpp recorder/thumbnail.h
    recorder/videoencoder.cpp recorder/videoencoder.h
    shared/recorderprotocol.h
)
target_include_directories(blink-recorder PRIVATE shared)
target_link_libraries(blink-recorder PRIVATE PkgConfig::PipeWire PkgConfig::FFmpeg Threads::Threads)
target_link_options(blink-recorder PRIVATE -Wl,--as-needed)

qt_add_executable(blink
    shared/recorderprotocol.h
    src/app.cpp src/app.h
    src/appname.cpp src/appname.h
    src/autostart.cpp src/autostart.h
    src/clipboard.cpp src/clipboard.h
    src/colors.h
    src/frozenscreens.cpp src/frozenscreens.h
    src/kwinscreenshot.cpp src/kwinscreenshot.h
    src/librarymodel.cpp src/librarymodel.h
    src/librarywindow.cpp src/librarywindow.h
    src/logging.cpp src/logging.h
    src/main.cpp
    src/notifier.cpp src/notifier.h
    src/pathpattern.cpp src/pathpattern.h
    src/pngencoder.cpp src/pngencoder.h
    src/recorderclient.cpp src/recorderclient.h
    src/recording.cpp src/recording.h
    src/regionselector.cpp src/regionselector.h
    src/screencast.cpp src/screencast.h
    src/settings.cpp src/settings.h
    src/settingsdialog.cpp src/settingsdialog.h
    src/threadpool.h
    src/thumbnailer.cpp src/thumbnailer.h
    src/uploader.cpp src/uploader.h
    src/windowlist.cpp src/windowlist.h
)
target_include_directories(blink PRIVATE shared)
if(QT_KNOWN_POLICY_QTP0006) # Qt 6.12+: keep the generated protocol symbols internal
    qt_policy(SET QTP0006 NEW)
endif()
# From plasma-wayland-protocols 1.21, which added the PipeWire object serial to zkde_screencast_stream_unstable_v1.
# Kept here because Ubuntu 26.04 ships 1.20.
qt6_generate_wayland_protocol_client_sources(blink FILES ${CMAKE_CURRENT_SOURCE_DIR}/protocols/zkde-screencast-unstable-v1.xml)
qt_add_resources(blink resources PREFIX / BASE data FILES data/windowlist.js data/icons/hicolor/scalable/apps/blink.svg)
target_link_libraries(blink PRIVATE
    Qt6::Widgets Qt6::DBus Qt6::Network Qt6::WaylandClient
    KF6::GlobalAccel KF6::GuiAddons KF6::ItemViews LayerShellQt::Interface
    PkgConfig::Wayland ZLIB::ZLIB
)
target_link_options(blink PRIVATE -Wl,--as-needed)
target_compile_definitions(blink PRIVATE
    BLINK_VERSION="${BLINK_VERSION}"
    BLINK_RECORDER_PATH="${BLINK_RECORDER_PATH}"
    # Where the package puts blink. Only that binary manages the start-at-login entry, see applyAutostart() in src/autostart.cpp.
    BLINK_INSTALLED_PATH="${CMAKE_INSTALL_FULL_BINDIR}/blink"
    QT_NO_CAST_FROM_ASCII
    QT_NO_CAST_TO_ASCII
    QT_NO_URL_CAST_FROM_STRING
    QT_NO_KEYWORDS
    QT_NO_FOREACH
    QT_USE_QSTRINGBUILDER
)

if(BLINK_IPO)
    set_target_properties(blink blink-recorder PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
endif()

install(TARGETS blink RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(TARGETS blink-recorder RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/blink)
configure_file(data/blink.desktop.in blink.desktop @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/blink.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(DIRECTORY data/icons/hicolor/ DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor)

# The Debian package: cpack -G DEB in a build configured with -DCMAKE_INSTALL_PREFIX=/usr. The Arch and RPM packages
# are packaging/PKGBUILD and packaging/blink-capture.spec.
set(CPACK_PACKAGE_NAME blink-capture)
set(CPACK_PACKAGE_CONTACT "almeidx <github@almeidx.dev>")
# '~' sorts a prerelease before its release, as in the RPM.
string(REPLACE "-" "~" CPACK_DEBIAN_PACKAGE_VERSION "${BLINK_VERSION}")
set(CPACK_DEBIAN_PACKAGE_RELEASE 1)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/almeidx/blink")
set(CPACK_DEBIAN_PACKAGE_SECTION graphics)
# dpkg-shlibdeps adds the libraries.
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_DEPENDS "hicolor-icon-theme")
include(CPack)
