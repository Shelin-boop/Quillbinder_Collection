cmake_minimum_required(VERSION 3.16)

# ---------------------------------------------------------------------------
# The application name lives in exactly one place. Change APP_NAME /
# APP_ID to rename the program everywhere (window titles, data folders, the APK's name).
# ---------------------------------------------------------------------------
set(APP_NAME "Quillbinder")
set(APP_ID   "quillbinder")
# The Android line (a code base of its own since 2026-12-17; Linux and Windows have theirs): one version line. The first two
# numbers (the functional level) match the other lines' when the programs work alike and open each other's projects; the last
# number counts this line's own fixes. Scripts read APP_VERSION_ANDROID and APP_VERSION_LABEL_ANDROID from this file (the
# Python tools take --system android); the build takes them as APP_VERSION and APP_VERSION_LABEL, so that the program, the
# packages and AppInfo.h see one number. A word after the number ("beta"; empty for a normal release) is shown in Help > About
# and System Information and is never part of version comparisons. The user, 2026-12-22: no rc after 0.109.2 rc4, only beta and
# stable, as on Linux and Windows; 1.0.0 is the first stable version.
set(APP_VERSION_ANDROID "0.114.0")
set(APP_VERSION_LABEL_ANDROID "beta")
set(APP_VERSION "${APP_VERSION_ANDROID}")
set(APP_VERSION_LABEL "${APP_VERSION_LABEL_ANDROID}")
if(APP_VERSION_LABEL)
  set(APP_VERSION_SHOWN "${APP_VERSION} ${APP_VERSION_LABEL}")
else()
  set(APP_VERSION_SHOWN "${APP_VERSION}")
endif()
# Identifies the set of libraries the program is built with: The Qt Company's build of QB_QT_VERSION for Android inside the
# APK. No program updates: a new version is a new APK; add-ons with libraries (packages for android-arm64 / android-x86_64,
# since 0.91.3) name the runtime they were built for (tools/make-package.py). Qt 6.12.0 (0.80.0 to 0.92.x): android-qt6.12-r1;
# Qt 6.12.1 since 0.93.0: -r2. Change it whenever the libraries change (new Qt, new modules).
set(APP_RUNTIME "android-qt6.12-r2")
# the first program version of that runtime: add-ons with libraries built for it need it (tools/make-package.py)
set(APP_RUNTIME_SINCE "0.93.0")
# The Qt of the build: The Qt Company's own binaries of this version for Android (packaging/android/android-qt.sh). The runtime
# id above names it; change both together.
set(QB_QT_VERSION "6.12.1")
# 0.93.1 (to-do item 48): Qt PDF is no longer part of Qt's source release since Qt 6.12: it is a "Qt Extensions" module
# of Qt WebEngine, released with its own version (the Qt PDF the build takes with Qt 6.12, packaging/android/android-qt.sh). Its
# source is qtwebengine-everywhere-src-<this>.tar.xz.
set(QB_QTPDF_VERSION "6.140.0")
# The day that Qt version was released (its tag in qt/qtbase): Help > System Information shows the runtime's age
# (the external audit of 2026-11-09, X-7).
set(APP_RUNTIME_DATE "2026-11-23")
# The public project page (0.50): downloads, and the release "Third-party source code" with the
# source of every library the APK and the add-ons carry (Help > Third-Party Licenses).
set(APP_HOMEPAGE "https://github.com/Shelin-boop/Quillbinder_Collection")

project(${APP_ID} VERSION ${APP_VERSION} LANGUAGES C CXX) # C: Monocypher (src/core/third_party, 0.65.0)
# the Android line builds for Android only (Qt's toolchain file for Android; packaging/android/android-ci.sh)
if(NOT ANDROID)
  message(FATAL_ERROR "The Android line builds for Android only: configure with Qt's toolchain file for Android "
                      "(packaging/android/android-ci.sh). Linux and Windows have code bases of their own.")
endif()

# Trial builds have an id of their own. The public APK's id is permanent (the writer, 2026-11-16):
# io.github.shelin_boop.quillbinder.app, set by .github/workflows/release-android.yml with its own key.
set(QB_ANDROID_PACKAGE "io.github.shelin_boop.quillbinder.trial" CACHE STRING "The Android app's id (package name)")
# The version Android shows in its app information (the public APK: "<version> experimental", 2026-11-16)
set(QB_ANDROID_VERSION_NAME "" CACHE STRING "The version name of the APK (empty: the version and the build number)")
# A number that grows from build to build: Android installs an APK only over one with the same or a lower
# version code (the workflow passes its run number).
set(QB_ANDROID_BUILD "0" CACHE STRING "Build number of the APK (0 to 999), the last part of its version code")

# Switches of the tests that load plugins from other folders or leave checks out (QB_PLUGIN_PATH,
# QB_SPEECH_SOURCE, QB_SPEECH_ACCEPT_CHANGED, QB_SPEECH_SKIP_TEST, QB_TEST_SIGNING_KEY, unsigned program
# updates): 0.70.0 (audit A S-04) off unless asked for, so that a program built as the README says behaves
# like a release (signatures required). The test runs build with -DQB_TEST_SWITCHES=ON.
option(QB_TEST_SWITCHES "Honor the test switches that load plugins from other folders or skip checks (test builds only)" OFF)
if(QB_TEST_SWITCHES)
  add_compile_definitions(QB_TEST_SWITCHES=1)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
# Qt comes from Qt's toolchain file for Android (packaging/android/android-ci.sh).
# Network: local sockets between running instances, Live Sync.
find_package(Qt6 REQUIRED COMPONENTS Core Gui Xml Widgets Svg PrintSupport Pdf PdfWidgets Network)
# Page view sets the page margins of a text layout through a private Qt class
# (src/text/PageLayout.cpp) and FontFaces.cpp: the private headers of the same Qt.
set(QT_NO_PRIVATE_MODULE_WARNING ON) # (Qt 6.10 and later warn about private modules; used knowingly)
find_package(Qt6 QUIET COMPONENTS GuiPrivate WidgetsPrivate)
if(NOT TARGET Qt6::GuiPrivate OR NOT TARGET Qt6::WidgetsPrivate)
  message(FATAL_ERROR "The private Qt GUI headers are missing (Qt ${QB_QT_VERSION}: packaging/android/android-qt.sh).")
endif()
if(NOT Qt6_VERSION VERSION_EQUAL QB_QT_VERSION)
  message(FATAL_ERROR "Qt ${Qt6_VERSION} found in ${Qt6_DIR}; the runtime ${APP_RUNTIME} needs Qt ${QB_QT_VERSION} "
                      "(packaging/android/android-qt.sh)")
endif()
find_package(ZLIB REQUIRED)
# 0.99.0 (to-do item 113): the built-in encryption, OpenPGP through RNP with Botan, linked statically from a prefix
# (QB_CRYPTO_DIR, default build/crypto) so that the program gets no new shared library. The prefix comes from
# packaging/android/android-crypto.sh (the NDK's static .a files, one prefix per ABI). RNP takes the NDK's own zlib (-lz) and
# the pack's bzip2; the archives' symbols are not exported by the program (--exclude-libs), so that no library the program
# loads binds to them.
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
  # the file names: lib<name>.a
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
  # archives, because CMake keeps only the first place of the zlib that qbcore names before them: the NDK's zlib)
  target_link_libraries(qb_rnp INTERFACE ${QB_CRYPTO_FILES} -lz Threads::Threads
                        "-Wl,--exclude-libs,librnp.a:libsexpp.a:libbotan-3.a:libjson-c.a:libbz2.a")
  message(STATUS "Encryption: RNP and Botan from ${QB_CRYPTO_DIR}")
  # Live Sync (0.99.0): Botan's own headers (TLS 1.3, X.509, Argon2) for src/core/collab and the wallet; a pack built
  # without the modules x509 and tls13 (packaging/android/android-crypto.sh) has no tls.h: then those parts build as "not available"
  if(EXISTS "${QB_CRYPTO_DIR}/include/botan-3/botan/tls.h" AND EXISTS "${QB_CRYPTO_DIR}/include/botan-3/botan/argon2.h")
    set(QB_HAVE_BOTAN_TLS ON)
    target_include_directories(qb_rnp SYSTEM INTERFACE "${QB_CRYPTO_DIR}/include/botan-3")
    message(STATUS "Live Sync: Botan TLS 1.3, X.509 and Argon2 are in the pack")
  else()
    message(WARNING "The encryption pack has no Botan TLS or Argon2 (packaging/android/android-crypto.sh builds them): Live Sync and the wallet are not in this build")
  endif()
else()
  message(WARNING "The encryption libraries are missing in ${QB_CRYPTO_DIR} (${QB_CRYPTO_MISSING}; "
                  "packaging/android/android-crypto.sh): this build has no encryption, and the suite v0990e fails")
endif()
# Hunspell: the Android build names it with QB_HUNSPELL_INCLUDE and QB_HUNSPELL_LIB (packaging/android/android-hunspell.sh).
find_path(QB_HUNSPELL_INCLUDE hunspell/hunspell.h)
find_library(QB_HUNSPELL_LIB NAMES hunspell-1.7 libhunspell-1.7 hunspell)
if(QB_HUNSPELL_INCLUDE AND QB_HUNSPELL_LIB)
  add_library(qb_hunspell INTERFACE)
  target_include_directories(qb_hunspell INTERFACE ${QB_HUNSPELL_INCLUDE})
  target_link_libraries(qb_hunspell INTERFACE ${QB_HUNSPELL_LIB})
  # (a static Hunspell may also need libiconv)
  find_library(QB_ICONV_LIB NAMES iconv libiconv)
  find_library(QB_CHARSET_LIB NAMES charset libcharset)
  foreach(lib QB_ICONV_LIB QB_CHARSET_LIB)
    if(${lib})
      target_link_libraries(qb_hunspell INTERFACE ${${lib}})
    endif()
  endforeach()
  set(QB_HUNSPELL_TARGET qb_hunspell)
endif()

configure_file(src/app/AppInfo.h.in ${CMAKE_BINARY_DIR}/generated/AppInfo.h @ONLY)

# Core library: project model, text formats, compile, import (no widgets).
file(GLOB_RECURSE CORE_SOURCES CONFIGURE_DEPENDS
  src/core/*.cpp src/core/*.h src/text/*.cpp src/text/*.h
  src/compile/*.cpp src/compile/*.h src/import/*.cpp src/import/*.h)
add_library(qbcore STATIC ${CORE_SOURCES}
  # package signatures (0.65.0): Monocypher's Ed25519 check, unchanged third-party C code
  src/core/third_party/monocypher/monocypher.c src/core/third_party/monocypher/monocypher-ed25519.c)
target_include_directories(qbcore PUBLIC src ${CMAKE_BINARY_DIR}/generated)
target_link_libraries(qbcore PUBLIC Qt6::Core Qt6::Gui Qt6::Xml Qt6::Network ZLIB::ZLIB) # (Network: Live Sync, src/core/collab)
target_link_libraries(qbcore PRIVATE Qt6::GuiPrivate)
# 0.99.0: the encryption layer (src/core/crypto): RNP (above), the system's key store through QtKeychain 0.18.0
# (src/third_party/qtkeychain, static, with this Qt; the Android Keystore)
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

# Android (2026-11-14): the same resources with the license list of what the APK ships (resources/licenses-android,
# packaging/android/collect-licenses-android.py); the resource file is written into the build folder.
execute_process(COMMAND python3 ${CMAKE_SOURCE_DIR}/packaging/android/android-resources.py
                        ${CMAKE_SOURCE_DIR}/resources/resources.qrc ${CMAKE_SOURCE_DIR}/resources/licenses-android
                        ${CMAKE_BINARY_DIR}/resources-android.qrc
                RESULT_VARIABLE QB_ANDROID_RESOURCES_RC)
if(NOT QB_ANDROID_RESOURCES_RC EQUAL 0)
  message(FATAL_ERROR "packaging/android/android-resources.py failed")
endif()
# (Android 0.109.0: this line was lost when the Linux parts left the file, and the APK of 2026-12-19 run 50493954094 had no icons,
# manual, welcome project or license list; the check below stops a build without them)
set(QB_RESOURCES_QRC ${CMAKE_BINARY_DIR}/resources-android.qrc)
if(NOT EXISTS "${QB_RESOURCES_QRC}")
  message(FATAL_ERROR "The program's resource list ${QB_RESOURCES_QRC} is missing")
endif()
# 2026-11-15 (build optimization P6): the resources (about 1,800 files) are compiled once, into an object library that
# the program and every test program take their objects from, instead of one copy per test program (54 copies of an
# 11 MB generated file, about 5 s each). Built only for a target that needs it: the suites' app (tests/android/suites); the
# program keeps its own.
add_library(qb_resources OBJECT EXCLUDE_FROM_ALL ${QB_RESOURCES_QRC})
target_link_libraries(qb_resources PRIVATE Qt6::Core)
set(QB_RESOURCES_OBJECTS $<TARGET_OBJECTS:qb_resources>)
# 0.70.0: the German texts (translations/README.md)
set(QB_TRANSLATIONS_QRC ${CMAKE_SOURCE_DIR}/translations/translations.qrc)
# Android: Qt's own command makes the program a library that the app's Java part loads, and
# adds the targets that pack the APK (androiddeployqt; "cmake --build <dir> --target quillbinder_make_apk").
# The package's own files (manifest, icons) are in packaging/android/package.
if(COMMAND qt_policy)
  qt_policy(SET QTP0002 NEW) # paths in the APK's settings as they are written (Qt warns when this is not set)
endif()
qt_add_executable(${APP_ID} src/main.cpp ${QB_RESOURCES_QRC} ${QB_TRANSLATIONS_QRC})
# Android's own interface code (2026-11-14): toolbar rows fitted to the screen's width, scrolling by finger, zoom
# with two fingers. Only this program contains it (src/android is in none of the libraries).
target_sources(${APP_ID} PRIVATE src/android/Mobile.h src/android/MobileBars.cpp src/android/MobileTouch.cpp
  src/android/MobileHandles.cpp src/android/MobileFiles.cpp src/android/MobileStart.cpp
  src/android/MobileOpen.cpp src/android/MobileCare.cpp src/android/MobilePen.cpp src/android/MobileWords.cpp
  src/android/MobileRoom.cpp src/android/MobileShown.cpp src/android/MobileSecret.cpp)
# (Android 0.93.0: MobileWindows.cpp, the guard for new windows while the keyboard program calls, a fault of
# Qt 6.12.0 repaired in Qt 6.12.1, is gone.) (Android 0.109.2: MobileTouch.cpp gives Qt a pen's events once more, with the right
# place on the screen, through a private header of the same Qt.)
string(REPLACE "." ";" QB_VERSION_PARTS "${APP_VERSION}")
list(GET QB_VERSION_PARTS 0 QB_V_MAJOR)
list(GET QB_VERSION_PARTS 1 QB_V_MINOR)
list(GET QB_VERSION_PARTS 2 QB_V_PATCH)
# 0.91.1, build 7 -> 9101007 (Android's limit is 2,100,000,000)
math(EXPR QB_ANDROID_VERSION_CODE
     "${QB_V_MAJOR} * 100000000 + ${QB_V_MINOR} * 100000 + ${QB_V_PATCH} * 1000 + ${QB_ANDROID_BUILD}")
# The package's own files are copied into the build folder, where the build adds the APK's assets to them
# (QB_ANDROID_ASSETS: a folder whose content goes into the APK as it is; the workflow puts the spelling
# dictionaries there, which the program copies into its data folder at the start, android/MobileStart.cpp).
set(QB_ANDROID_ASSETS "" CACHE PATH "A folder whose content becomes the APK's assets (the dictionaries)")
# (0.111.0) the name under the app's icon: a trial build stands beside the released app on a tablet, so it has a name of its own
set(QB_ANDROID_APP_LABEL "${APP_NAME}")
if(QB_ANDROID_PACKAGE MATCHES "\\.trial$")
  set(QB_ANDROID_APP_LABEL "${APP_NAME} Test")
endif()
set(QB_ANDROID_PACKAGE_DIR "${CMAKE_BINARY_DIR}/android-package")
file(REMOVE_RECURSE "${QB_ANDROID_PACKAGE_DIR}")
file(COPY "${CMAKE_SOURCE_DIR}/packaging/android/package/" DESTINATION "${QB_ANDROID_PACKAGE_DIR}")
if(QB_ANDROID_ASSETS AND IS_DIRECTORY "${QB_ANDROID_ASSETS}")
  file(COPY "${QB_ANDROID_ASSETS}/" DESTINATION "${QB_ANDROID_PACKAGE_DIR}/assets")
endif()
# (Android 0.106.0) the writing tools' data: the Name Generator's 62 lists and the licence of
# the lists they come from (the tool itself is a library inside the APK, below; ui/ToolHost.cpp finds them in assets/tool-data/names).
# Before, the tablet's Name Generator had no lists.
file(COPY "${CMAKE_SOURCE_DIR}/addons/tool-name-generator/payload/names" DESTINATION "${QB_ANDROID_PACKAGE_DIR}/assets/tool-data")
if(QB_ANDROID_VERSION_NAME)
  set(QB_ANDROID_VERSION_SHOWN "${QB_ANDROID_VERSION_NAME}")
else()
  set(QB_ANDROID_VERSION_SHOWN "${APP_VERSION_SHOWN}, build ${QB_ANDROID_BUILD}")
endif()
set_target_properties(${APP_ID} PROPERTIES
  QT_ANDROID_PACKAGE_SOURCE_DIR "${QB_ANDROID_PACKAGE_DIR}"
  QT_ANDROID_PACKAGE_NAME "${QB_ANDROID_PACKAGE}"
  QT_ANDROID_APP_NAME "${QB_ANDROID_APP_LABEL}"
  QT_ANDROID_APP_ICON "@mipmap/ic_launcher"
  QT_ANDROID_VERSION_NAME "${QB_ANDROID_VERSION_SHOWN}"
  QT_ANDROID_VERSION_CODE "${QB_ANDROID_VERSION_CODE}"
  QT_ANDROID_MIN_SDK_VERSION 28      # Android 9, the oldest Qt ${QB_QT_VERSION} supports
  QT_ANDROID_TARGET_SDK_VERSION 36   # Android 16 (Qt ${QB_QT_VERSION} supports Android 9 to 17, API 28 to 37; the target stays 36: item 348)
  QT_ANDROID_COMPILE_SDK_VERSION 36) # built against the same SDK platform, not the newest one on the machine
target_link_libraries(${APP_ID} PRIVATE qbui Qt6::GuiPrivate Qt6::WidgetsPrivate) # (MobileTouch.cpp: the pen, the menus)
if(QB_HUNSPELL_TARGET)
  target_link_libraries(qbcore PUBLIC ${QB_HUNSPELL_TARGET})
  target_compile_definitions(qbcore PUBLIC QB_HAVE_HUNSPELL=1)
endif()
# Plugins must see the exporter interface symbols of the executable.
set_target_properties(${APP_ID} PROPERTIES ENABLE_EXPORTS ON)

# (the program is a library inside the APK; nothing is installed from here)
# The command plugins beside the program in the build folder.
file(COPY plugins/command/ DESTINATION ${CMAKE_BINARY_DIR}/plugins FILES_MATCHING PATTERN "*.json")

# Example C++ exporter plugin (Markdown). Shows how third parties add formats.
option(QB_BUILD_EXAMPLE_PLUGIN "Build the example exporter plugin (Markdown)" ON)
if(QB_BUILD_EXAMPLE_PLUGIN)
  add_subdirectory(plugins/markdown-exporter)
endif()

# Writing tools (tools/ToolApi.h): libraries inside the APK (below).
option(QB_BUILD_TOOL_PLUGINS "Build the writing tools" ON)
if(QB_BUILD_TOOL_PLUGINS)
  add_subdirectory(plugins/tools)
endif()

# 0.99.0: libqbai, the wrapper inside the AI engine package (addons/ai-engine), against the pack of
# packaging/android/android-ai-engine.sh (the environment's QB_AI_ENGINE_DIR). The program does not link it (it opens it with
# QLibrary); packaging/android/android-engines.sh packs it, it is no part of the APK. Read Aloud's engine is libqbvoice
# (engines/qbvoice, tools/build-qbvoice.sh), built outside CMake.
add_subdirectory(engines/qbai)

# Importers (src/import/ImporterApi.h): .doc files and web pages, add-ons as well (addons/import-*).
option(QB_BUILD_IMPORTER_PLUGINS "Build the importer add-ons' plugins" ON)
if(QB_BUILD_IMPORTER_PLUGINS)
  add_subdirectory(plugins/importers)
endif()

# Media playback (src/media/MediaApi.h): a part (addons/media-playback, packaging/android/android-media.sh).
# Needs Qt Multimedia.
find_package(Qt6 QUIET COMPONENTS Multimedia)
option(QB_BUILD_MEDIA_PLUGIN "Build the media playback add-on's libraries" ${Qt6Multimedia_FOUND})
if(QB_BUILD_MEDIA_PLUGIN)
  add_subdirectory(plugins/media)
endif()

# 1.0 (item 164): where tools/build-qbwan.sh put libqbwan, the WAN library of Live Sync over the internet (no link-time
# dependency: core/WanEngine opens it while WAN sync is on): .qbwan/<abi>
set(QB_QBWAN_DIR "${CMAKE_SOURCE_DIR}/.qbwan/${ANDROID_ABI}" CACHE PATH "libqbwan's folder (tools/build-qbwan.sh)")

# Android: the APK is one full package: the writing tools, the importers and the Markdown exporter are
# built into one folder, and Qt's
# androiddeployqt puts that folder's libraries beside the program's inside the APK (QT_ANDROID_EXTRA_PLUGINS),
# where compile/PluginManager.cpp finds them by their names.
set(QB_APK_PLUGINS "")
foreach(plugin markdown-exporter qb-name-generator qb-scratch-pad qb-sticky-notes qb-story-arc qb-text-statistics qb-transcription-model qb-import-word97 qb-import-web)
  if(TARGET ${plugin})
    set_target_properties(${plugin} PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/apk-plugins")
    list(APPEND QB_APK_PLUGINS ${plugin})
  endif()
endforeach()
if(QB_APK_PLUGINS)
  add_dependencies(${APP_ID} ${QB_APK_PLUGINS})
  set_property(TARGET ${APP_ID} PROPERTY QT_ANDROID_EXTRA_PLUGINS "${CMAKE_BINARY_DIR}/apk-plugins")
  message(STATUS "Android: plug-ins inside the APK: ${QB_APK_PLUGINS}")
endif()
# https (File > Import > Web Page): Qt's TLS plug-in for Android loads OpenSSL's two libraries from the APK
# (packaging/android/android-openssl.sh builds them; libcrypto first: libssl needs it).
set(QB_ANDROID_OPENSSL "" CACHE PATH "The folder of OpenSSL for this ABI (lib/libcrypto_3.so, lib/libssl_3.so)")
if(QB_ANDROID_OPENSSL AND EXISTS "${QB_ANDROID_OPENSSL}/lib/libssl_3.so" AND EXISTS "${QB_ANDROID_OPENSSL}/lib/libcrypto_3.so")
  set_property(TARGET ${APP_ID} PROPERTY QT_ANDROID_EXTRA_LIBS
    "${QB_ANDROID_OPENSSL}/lib/libcrypto_3.so" "${QB_ANDROID_OPENSSL}/lib/libssl_3.so")
  message(STATUS "Android: OpenSSL inside the APK: ${QB_ANDROID_OPENSSL}")
endif()
# 1.0 (item 164): libqbwan inside the APK (tools/build-qbwan.sh android <abi> .qbwan/<abi>)
if(EXISTS "${QB_QBWAN_DIR}/lib/libqbwan.so")
  set_property(TARGET ${APP_ID} APPEND PROPERTY QT_ANDROID_EXTRA_LIBS "${QB_QBWAN_DIR}/lib/libqbwan.so")
  message(STATUS "Android: libqbwan inside the APK: ${QB_QBWAN_DIR}")
endif()
target_link_libraries(${APP_ID} PRIVATE Qt6::Network) # (android/MobileStart.cpp tells in the log whether https works)
# Android 0.100.0: Speech Transcription and Media Playback are parts (packages installed from assets/builtin-addons) whose
# libraries need Qt Multimedia; an add-on cannot bring Qt's own libraries into the app's library folder, so the APK
# carries Qt Multimedia (androiddeployqt takes it, and its plug-ins, from the program's link)
if(TARGET Qt6::Multimedia)
  target_link_libraries(${APP_ID} PRIVATE Qt6::Multimedia)
  # 1.0 (card N4): the camera scanner of Live Sync's invitations (the QR code)
  target_sources(${APP_ID} PRIVATE src/android/MobileScan.cpp)
  target_compile_definitions(${APP_ID} PRIVATE QB_HAVE_QR_SCANNER=1)
  message(STATUS "Android: Qt Multimedia inside the APK (for the parts Speech Transcription and Media Playback)")
endif()

# Tests: the suites and the system test as apps for the emulated tablet (no build of them for a PC)
if(QB_ANDROID_SYSTEM_TEST)
  # Android (2026-11-14): the system test as an app for the emulated tablet (tests/android; asked for by the
  # system test's workflow with -DQB_ANDROID_SYSTEM_TEST=ON, together with the test switches)
  add_subdirectory(tests/android)
endif()
if(QB_ANDROID_SUITES)
  # Android 0.100.0: the full test's suites as an app for the emulated tablet (tests/android/suites; asked for by
  # packaging/android/android-tests.sh with -DQB_ANDROID_SUITES=ON)
  add_subdirectory(tests/android/suites)
endif()

