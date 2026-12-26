cmake_minimum_required(VERSION 3.16)

# ---------------------------------------------------------------------------
# The application name lives in exactly one place. Change APP_NAME /
# APP_ID to rename the program everywhere (window titles, config folders,
# desktop file, AppImage file name).
# ---------------------------------------------------------------------------
set(APP_NAME "Quillbinder")
set(APP_ID   "quillbinder")
set(APP_VERSION "0.110.0")
# 2026-12-17 (the user): Linux, Windows and Android are three code bases of their own (main, windows/main, android/main), released
# apart and compatible by their first two numbers; this is the Linux line (the AppImage, the tag v<version>[-<label>]).
# A word shown after the version number in Help > About, System Information and the
# AppImage's file name ("alpha", "beta"; empty for a normal release). It is never part
# of version comparisons: the program, the loader and the packages compare APP_VERSION only.
# A normal release has an empty label (names without a word after the number: Quillbinder-1.0.0-x86_64.AppImage, tag v1.0.0).
set(APP_VERSION_LABEL "beta")
if(APP_VERSION_LABEL)
  set(APP_VERSION_SHOWN "${APP_VERSION} ${APP_VERSION_LABEL}")
else()
  set(APP_VERSION_SHOWN "${APP_VERSION}")
endif()
# Identifies the set of libraries inside the AppImage. Program updates
# (.qbpkg "core" packages) only run on the runtime they were built for;
# change it whenever the bundled libraries change (new Qt, new modules).
set(APP_RUNTIME "u2404-qt6.12-r2")
# the first program version of that runtime: add-ons with libraries built for it need it (tools/make-package.py)
set(APP_RUNTIME_SINCE "0.93.0")
# The Qt of the Linux build (0.80.0): The Qt Company's own binaries of this version (tools/get-qt.sh puts them
# into /opt/qt/<version>/gcc_64; the release workflow installs the same with aqtinstall), no longer Ubuntu's
# Qt 6.4.2. The runtime id above names it; change both together.
set(QB_QT_VERSION "6.12.1")
# 0.93.1 (to-do item 48): Qt PDF is no longer part of Qt's source release since Qt 6.12: it is a "Qt Extensions" module
# of Qt WebEngine, released with its own version (the Qt PDF the builds take with Qt 6.12, tools/get-qt.sh). Its source
# is qtwebengine-everywhere-src-<this>.tar.xz (tools/collect-sources.py), its parts' licenses come from that tag
# (tools/get-qt-licenses.sh).
set(QB_QTPDF_VERSION "6.140.0")
# The day that Qt version was released (its tag in qt/qtbase): Help > System Information shows the runtime's age
# (the external audit of 2026-11-09, X-7).
set(APP_RUNTIME_DATE "2026-11-23")
# The public project page (0.50): downloads, and the release "Third-party source code" with the
# source of every library the AppImage and the add-ons carry (Help > Third-Party Licenses).
set(APP_HOMEPAGE "https://github.com/Shelin-boop/Quillbinder_Collection")

project(${APP_ID} VERSION ${APP_VERSION} LANGUAGES C CXX) # C: Monocypher (src/core/third_party, 0.65.0)
# a build must carry its own system's line: stop loudly rather than build a program with another system's number


# Switches of the tests that load plugins from other folders or leave checks out (QB_PLUGIN_PATH,
# QB_SPEECH_SOURCE, QB_SPEECH_ACCEPT_CHANGED, QB_SPEECH_SKIP_TEST, QB_TEST_SIGNING_KEY, unsigned program
# updates): 0.70.0 (audit A S-04) off unless asked for, so that a program built as the README says behaves
# like a release (signatures required). The test runs build with -DQB_TEST_SWITCHES=ON.
# Fuzzing (0.80.0, tests/fuzz/README.md): a build of its own with clang, every part instrumented for libFuzzer.
option(QB_FUZZ "Build the libFuzzer harnesses of the readers (clang only)" OFF)
if(QB_FUZZ)
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR "QB_FUZZ needs clang (CC=clang CXX=clang++)")
  endif()
  add_compile_options(-fsanitize=fuzzer-no-link,address -g)
  add_link_options(-fsanitize=address)
endif()

option(QB_TEST_SWITCHES "Honor the test switches that load plugins from other folders or skip checks (test builds only)" OFF)
if(QB_TEST_SWITCHES)
  add_compile_definitions(QB_TEST_SWITCHES=1)
endif()

# The compiler cache of a Claude Code session (0.91.2, build optimization P5): tools/get-ccache.sh sets ccache up and
# leaves the file ~/.config/ccache/quillbinder; then every build of this tree compiles through ccache, also the builds
# that the packaging scripts configure themselves. Nowhere else (no such file, or a launcher given): no change.
if(NOT CMAKE_CXX_COMPILER_LAUNCHER AND NOT DEFINED ENV{CMAKE_CXX_COMPILER_LAUNCHER}
   AND DEFINED ENV{HOME} AND EXISTS "$ENV{HOME}/.config/ccache/quillbinder")
  find_program(QB_CCACHE ccache)
  if(QB_CCACHE)
    set(CMAKE_C_COMPILER_LAUNCHER "${QB_CCACHE}")
    set(CMAKE_CXX_COMPILER_LAUNCHER "${QB_CCACHE}")
    message(STATUS "Compiler cache: ${QB_CCACHE} (tools/get-ccache.sh)")
  endif()
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
# Linux (0.80.0): build with the Qt named above. QB_QT_DIR (cache or environment) names another folder of the
# same version; tools/get-qt.sh fetches it in a cloud session.
# Not on Android (A0): there Qt comes from Qt's toolchain file (packaging/android/android-ci.sh).
  if(NOT QB_QT_DIR)
    if(DEFINED ENV{QB_QT_DIR})
      set(QB_QT_DIR "$ENV{QB_QT_DIR}")
    else()
      set(QB_QT_DIR "/opt/qt/${QB_QT_VERSION}/gcc_64")
    endif()
  endif()
  set(QB_QT_DIR "${QB_QT_DIR}" CACHE PATH "Qt ${QB_QT_VERSION} for the Linux build (runtime ${APP_RUNTIME})")
  list(PREPEND CMAKE_PREFIX_PATH "${QB_QT_DIR}")
# Network: local sockets between running instances (the AppImage has carried libQt6Network since 0.2.0).
find_package(Qt6 REQUIRED COMPONENTS Core Gui Xml Widgets Svg PrintSupport Pdf PdfWidgets Network)
# Page view sets the page margins of a text layout through a private Qt class
# (src/text/PageLayout.cpp) and FontFaces.cpp: the private headers of the same Qt.
set(QT_NO_PRIVATE_MODULE_WARNING ON) # (Qt 6.10 and later warn about private modules; used knowingly)
find_package(Qt6 QUIET COMPONENTS GuiPrivate)
if(NOT TARGET Qt6::GuiPrivate)
  message(FATAL_ERROR "The private Qt GUI headers are missing (Qt ${QB_QT_VERSION}: tools/get-qt.sh).")
endif()
if(NOT Qt6_VERSION VERSION_EQUAL QB_QT_VERSION)
  message(FATAL_ERROR "Qt ${Qt6_VERSION} found in ${Qt6_DIR}; the runtime ${APP_RUNTIME} needs Qt ${QB_QT_VERSION} "
                      "(tools/get-qt.sh, or -DQB_QT_DIR=<folder of Qt ${QB_QT_VERSION}>)")
endif()
find_package(ZLIB REQUIRED)
# 0.99.0 (to-do item 113): the built-in encryption, OpenPGP through RNP with Botan, linked statically from a prefix
# (QB_CRYPTO_DIR, default build/crypto) so that the program gets no new shared library. The prefix comes from
# tools/get-crypto.sh and
# packaging/android/android-crypto.sh on Android (the NDK's static .a files, one prefix per ABI).
# Linux: RNP takes the system's zlib (already the program's; the pack's own libz.a is for shared objects only) and the
# pack's bzip2; the archives' symbols are not exported by the program (--exclude-libs), so that no library the program
# loads binds to them. Windows: RNP_STATIC (the headers say dllimport without it), vcpkg's zlib (find_package above),
# and the system libraries Botan and RNP call. Android: the NDK's own zlib (-lz) and the same --exclude-libs.
# Without the libraries the layer builds without RNP and every call says "no encryption" (src/core/crypto/OpenPgp.h);
# the suite v0990e then fails.
set(QB_HAVE_RNP OFF)
if(NOT QB_CRYPTO_DIR)
  if(DEFINED ENV{QB_CRYPTO_DIR})
    set(QB_CRYPTO_DIR "$ENV{QB_CRYPTO_DIR}")
  else()
    set(QB_CRYPTO_DIR "${CMAKE_SOURCE_DIR}/build/crypto")
  endif()
endif()
set(QB_CRYPTO_DIR "${QB_CRYPTO_DIR}" CACHE PATH "The encryption libraries (RNP, Botan), tools/get-crypto.sh")
set(QB_CRYPTO_ARCHIVES rnp sexpp botan-3 json-c bz2)
set(QB_CRYPTO_FILES "")
set(QB_CRYPTO_MISSING "")
foreach(lib ${QB_CRYPTO_ARCHIVES})
  set(_names "lib${lib}.a")
  set(_found "")
  foreach(n ${_names})
    if(NOT _found AND EXISTS "${QB_CRYPTO_DIR}/lib/${n}")
      set(_found "${QB_CRYPTO_DIR}/lib/${n}")
    endif()
  endforeach()
  if(_found)
    list(APPEND QB_CRYPTO_FILES "${_found}")
  else()
    list(APPEND QB_CRYPTO_MISSING "${lib}")
  endif()
endforeach()
if(NOT QB_CRYPTO_MISSING AND EXISTS "${QB_CRYPTO_DIR}/include/rnp/rnp.h")
  set(QB_HAVE_RNP ON)
endif()
if(QB_HAVE_RNP)
  add_library(qb_rnp INTERFACE)
  target_include_directories(qb_rnp SYSTEM INTERFACE "${QB_CRYPTO_DIR}/include")
    find_package(Threads REQUIRED)
    # (as link items, not link options: they reach the programs through the static qbcore too; "-lz" once more after the
    # archives, because CMake keeps only the first place of the zlib that qbcore names before them; on Android it is the
    # NDK's zlib)
    target_link_libraries(qb_rnp INTERFACE ${QB_CRYPTO_FILES} -lz Threads::Threads
                          "-Wl,--exclude-libs,librnp.a:libsexpp.a:libbotan-3.a:libjson-c.a:libbz2.a")
  message(STATUS "Encryption: RNP and Botan from ${QB_CRYPTO_DIR}")
  # Live Sync (0.99.0): Botan's own headers (TLS 1.3, X.509, Argon2) for src/core/collab and the wallet; a pack built
  # without the modules x509 and tls13 (tools/get-crypto.sh) has no tls.h: then those parts build as "not available"
  if(EXISTS "${QB_CRYPTO_DIR}/include/botan-3/botan/tls.h" AND EXISTS "${QB_CRYPTO_DIR}/include/botan-3/botan/argon2.h")
    set(QB_HAVE_BOTAN_TLS ON)
    target_include_directories(qb_rnp SYSTEM INTERFACE "${QB_CRYPTO_DIR}/include/botan-3")
    message(STATUS "Live Sync: Botan TLS 1.3, X.509 and Argon2 are in the pack")
  else()
    message(WARNING "The encryption pack has no Botan TLS or Argon2 (tools/get-crypto.sh builds them): Live Sync and the wallet are not in this build")
  endif()
else()
  message(WARNING "The encryption libraries are missing in ${QB_CRYPTO_DIR} (${QB_CRYPTO_MISSING}; tools/get-crypto.sh on "
                  "Linux): this build has no encryption, and the suite v0990e fails")
endif()
find_package(PkgConfig)
# Not on Android (A0): pkg-config there would find the build machine's own Hunspell; the Android build names
# its Hunspell with QB_HUNSPELL_INCLUDE and QB_HUNSPELL_LIB (packaging/android/android-hunspell.sh).
if(PkgConfig_FOUND)
  pkg_check_modules(HUNSPELL IMPORTED_TARGET hunspell)
endif()
if(HUNSPELL_FOUND)
  set(QB_HUNSPELL_TARGET PkgConfig::HUNSPELL)
else()
  # Without pkg-config (Windows, Hunspell from vcpkg): look for the library itself.
  find_path(QB_HUNSPELL_INCLUDE hunspell/hunspell.h)
  find_library(QB_HUNSPELL_LIB NAMES hunspell-1.7 libhunspell-1.7 hunspell)
  if(QB_HUNSPELL_INCLUDE AND QB_HUNSPELL_LIB)
    add_library(qb_hunspell INTERFACE)
    target_include_directories(qb_hunspell INTERFACE ${QB_HUNSPELL_INCLUDE})
    target_link_libraries(qb_hunspell INTERFACE ${QB_HUNSPELL_LIB})
    # a static Hunspell from vcpkg also needs libiconv
    find_library(QB_ICONV_LIB NAMES iconv libiconv)
    find_library(QB_CHARSET_LIB NAMES charset libcharset)
    foreach(lib QB_ICONV_LIB QB_CHARSET_LIB)
      if(${lib})
        target_link_libraries(qb_hunspell INTERFACE ${${lib}})
      endif()
    endforeach()
    set(QB_HUNSPELL_TARGET qb_hunspell)
  endif()
endif()

configure_file(src/app/AppInfo.h.in ${CMAKE_BINARY_DIR}/generated/AppInfo.h @ONLY)

# Core library: project model, text formats, compile, import (no widgets).
file(GLOB_RECURSE CORE_SOURCES CONFIGURE_DEPENDS
  src/core/*.cpp src/core/*.h src/text/*.cpp src/text/*.h
  src/compile/*.cpp src/compile/*.h src/import/*.cpp src/import/*.h)
# 0.99.0: SystemMemoryLinux.cpp, KeepAliveNone.cpp and MulticastLockNone.cpp (the Linux line has no other system's files)
add_library(qbcore STATIC ${CORE_SOURCES}
  # package signatures (0.65.0): Monocypher's Ed25519 check, unchanged third-party C code
  src/core/third_party/monocypher/monocypher.c src/core/third_party/monocypher/monocypher-ed25519.c)
target_include_directories(qbcore PUBLIC src ${CMAKE_BINARY_DIR}/generated)
target_link_libraries(qbcore PUBLIC Qt6::Core Qt6::Gui Qt6::Xml Qt6::Network ZLIB::ZLIB) # (Network: Live Sync, src/core/collab)
target_link_libraries(qbcore PRIVATE Qt6::GuiPrivate)
# 0.99.0: the encryption layer (src/core/crypto): RNP (above), the system's key store through QtKeychain 0.18.0
# (src/third_party/qtkeychain, static, with this Qt; on Linux through Qt D-Bus, which the AppImage carries for Qt GUI)
# and the word list of the passphrase generator (a resource of the library)
if(QB_HAVE_RNP)
  target_link_libraries(qbcore PRIVATE qb_rnp)
  target_compile_definitions(qbcore PRIVATE QB_HAVE_RNP=1)
  if(QB_HAVE_BOTAN_TLS)
    target_compile_definitions(qbcore PRIVATE QB_HAVE_BOTAN_TLS=1)
    # Botan 3 needs C++20; the program is C++17: only the files that include Botan's own headers are compiled as C++20
    set_source_files_properties(
      src/core/crypto/Wallet.cpp src/core/collab/net/DeviceIdentity.cpp src/core/collab/net/TlsLink.cpp
      src/core/collab/net/Pairing.cpp
      PROPERTIES COMPILE_OPTIONS "-std=c++20;-fvisibility=hidden;-fvisibility-inlines-hidden")
    # (hidden: the inline parts of Botan's headers that these files instantiate must not be exported by a program that
    # exports its symbols for plugins; qb_v0990e_tests checks that no Botan name is exported)
  endif()
endif()
option(QB_KEYCHAIN "The system's key store through QtKeychain (off: a build that keeps no passphrase)" ON)
if(QB_KEYCHAIN)
  add_subdirectory(src/third_party/qtkeychain)
  target_link_libraries(qbcore PRIVATE qb_qtkeychain)
  target_compile_definitions(qbcore PRIVATE QB_HAVE_QTKEYCHAIN=1)
endif()
qt_add_resources(qbcore qb_crypto_words PREFIX "/qb-crypto" BASE src/core/crypto/words
  FILES src/core/crypto/words/eff_large_wordlist.txt)

# User interface library (shared by the program and the UI tests).
file(GLOB_RECURSE UI_SOURCES CONFIGURE_DEPENDS src/ui/*.cpp src/ui/*.h)
add_library(qbui STATIC ${UI_SOURCES})
target_link_libraries(qbui PUBLIC qbcore
  Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg Qt6::PrintSupport Qt6::Pdf Qt6::PdfWidgets Qt6::Network)
# 1.0 (card N4): the QR code of Live Sync's invitations, written on all three systems and read on Android: ZXing-C++ 3.1.1
# (src/third_party/zxing-cpp, Apache-2.0, built from that copy of its source and linked statically; C++20 for its own files
# and for ui/QrCode.cpp, which includes its headers; the program stays C++17)
option(QB_ZXING "QR codes through ZXing-C++ (off: the invitation shows the code and the link only)" ON)
if(QB_ZXING)
  add_subdirectory(src/third_party/zxing-cpp)
  target_link_libraries(qbui PRIVATE ZXing)
  target_compile_definitions(qbui PRIVATE QB_HAVE_ZXING=1)
  set_source_files_properties(src/ui/QrCode.cpp PROPERTIES COMPILE_OPTIONS "-std=c++20")
endif()

set(QB_RESOURCES_QRC ${CMAKE_SOURCE_DIR}/resources/resources.qrc)
# 2026-11-15 (build optimization P6): the resources (about 1,800 files) are compiled once, into an object library that
# the program and every test program take their objects from, instead of one copy per test program (54 copies of an
# 11 MB generated file, about 5 s each). Built only for a target that needs it.
add_library(qb_resources OBJECT EXCLUDE_FROM_ALL ${QB_RESOURCES_QRC})
target_link_libraries(qb_resources PRIVATE Qt6::Core)
set(QB_RESOURCES_OBJECTS $<TARGET_OBJECTS:qb_resources>)
# 0.70.0: the German texts (translations/README.md)
set(QB_TRANSLATIONS_QRC ${CMAKE_SOURCE_DIR}/translations/translations.qrc)
add_executable(${APP_ID} src/main.cpp ${QB_RESOURCES_OBJECTS} ${QB_TRANSLATIONS_QRC})
target_link_libraries(${APP_ID} PRIVATE qbui)
if(QB_HUNSPELL_TARGET)
  target_link_libraries(qbcore PUBLIC ${QB_HUNSPELL_TARGET})
  target_compile_definitions(qbcore PUBLIC QB_HAVE_HUNSPELL=1)
endif()
# Plugins must see the exporter interface symbols of the executable.
set_target_properties(${APP_ID} PROPERTIES ENABLE_EXPORTS ON)

install(TARGETS ${APP_ID} RUNTIME DESTINATION bin)
install(FILES packaging/linux/${APP_ID}.desktop DESTINATION share/applications)
install(FILES resources/app/${APP_ID}.svg DESTINATION share/icons/hicolor/scalable/apps)
install(FILES packaging/linux/${APP_ID}-mime.xml DESTINATION share/mime/packages)
install(FILES packaging/linux/${APP_ID}.metainfo.xml DESTINATION share/metainfo RENAME io.github.shelin_boop.Quillbinder.metainfo.xml)
install(DIRECTORY plugins/command/ DESTINATION share/${APP_ID}/plugins FILES_MATCHING PATTERN "*.json")
# Make the command plugins available when running from the build folder.
file(COPY plugins/command/ DESTINATION ${CMAKE_BINARY_DIR}/plugins FILES_MATCHING PATTERN "*.json")

# Example C++ exporter plugin (Markdown). Shows how third parties add formats.
option(QB_BUILD_EXAMPLE_PLUGIN "Build the example exporter plugin (Markdown)" ON)
if(QB_BUILD_EXAMPLE_PLUGIN)
  add_subdirectory(plugins/markdown-exporter)
endif()

# Writing tools (tools/ToolApi.h). They are delivered as add-ons, not with the
# program update: the libraries go to build/tool-plugins, from where
# packaging/linux/build-addons.sh puts them into the add-ons (addons/tool-*).
# Run from the build folder with QB_PLUGIN_PATH=build/tool-plugins QB_TOOL_DATA=addons/tool-name-generator/payload
option(QB_BUILD_TOOL_PLUGINS "Build the writing tools" ON)
if(QB_BUILD_TOOL_PLUGINS)
  add_subdirectory(plugins/tools)
endif()

# 0.99.0: libqbai, the wrapper inside the AI engine package (addons/ai-engine): built when the engine's libraries are there
# (tools/get-ai-engine.sh). The program does not link it (it opens it with QLibrary).
add_subdirectory(engines/qbai)
# 0.100.0: libqbkokoro (Read Aloud's Kokoro): since 0.102.0 libqbvoice (engines/qbvoice, tools/build-qbvoice.sh) is in its place.

# Importers (src/import/ImporterApi.h): .doc files and web pages, add-ons as well (addons/import-*).
option(QB_BUILD_IMPORTER_PLUGINS "Build the importer add-ons' plugins" ON)
if(QB_BUILD_IMPORTER_PLUGINS)
  add_subdirectory(plugins/importers)
endif()

# Media playback (src/media/MediaApi.h): an add-on as well (addons/media-playback).
# Needs Qt Multimedia at build time (Ubuntu: qt6-multimedia-dev); the program itself does not.
find_package(Qt6 QUIET COMPONENTS Multimedia)
option(QB_BUILD_MEDIA_PLUGIN "Build the media playback add-on's libraries" ${Qt6Multimedia_FOUND})
if(QB_BUILD_MEDIA_PLUGIN)
  add_subdirectory(plugins/media)
endif()

# 1.0 (item 164): where tools/build-qbwan.sh put libqbwan, the WAN library of Live Sync over the internet (no link-time
# dependency: core/WanEngine opens it while WAN sync is on): build/qbwan
set(QB_QBWAN_DIR "${CMAKE_BINARY_DIR}/qbwan" CACHE PATH "libqbwan's folder (tools/build-qbwan.sh)")


# 0.110.0: Quillbinder Translation Server, a small program of its own (translation-server/): it translates for the writer's other
# devices with a model on this computer's graphics card. The program does not need it.
option(QB_BUILD_TRANSLATION_SERVER "Build Quillbinder Translation Server" ON)
if(QB_BUILD_TRANSLATION_SERVER)
  add_subdirectory(translation-server)
endif()

# 0.111.0: Quillbinder Server, a small program of its own (nas-server/): it hosts shared projects without a window, on a NAS for example.
# The program does not need it.
option(QB_BUILD_NAS_SERVER "Build Quillbinder Server" ON)
if(QB_BUILD_NAS_SERVER)
  add_subdirectory(nas-server)
endif()

# Tests (headless round-trip checks)
option(QB_BUILD_TESTS "Build tests" ON)
if(QB_BUILD_TESTS AND NOT QB_TEST_SWITCHES)
  message(STATUS "The test suites need the test switches: configure with -DQB_TEST_SWITCHES=ON to run them")
endif()
if(QB_BUILD_TESTS)
    add_subdirectory(tests)
endif()
if(QB_FUZZ)
  add_subdirectory(tests/fuzz)
endif()

# Developer tools (not installed)
option(QB_BUILD_TOOLS "Build developer tools" ON)
if(QB_BUILD_TOOLS)
  add_executable(qb_template tools/qb-template.cpp)
  target_link_libraries(qb_template PRIVATE qbcore)
endif()
