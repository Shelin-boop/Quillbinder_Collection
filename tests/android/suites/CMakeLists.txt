# The full test on Android (Android 0.100.0): the Linux suites (tests/CMakeLists.txt) as one app for the emulated tablet.
#
# An app cannot be a set of programs: each suite of tests/CMakeLists.txt becomes a library of this app (lib<suite>.so;
# its main() renamed qb_suite_main, reached through suite_entry.cpp's qb_suite_run), and the app's own main (launcher.cpp)
# runs the one suite that packaging/android/android-tests.sh names in an arguments file, one start of the app per suite,
# as tests/android/st_android.cpp does for the system test. The program's libraries (qbui with qbcore and the
# resources) are one shared library of the app (qbsuitebase), so that the suites stay small.
#
# The commands of tests/CMakeLists.txt are taken as they are; three of CMake's commands are wrapped here for that folder:
#   add_executable              a suite becomes a library of the app (its sources without the resources' objects)
#   target_link_libraries       qbui and qbcore become qbsuitebase
#   target_compile_definitions  the build machine's folders become the tablet's (/sdcard/Download/qbsuites/source and
#                               .../build; the script puts there what the suites read)
# Only for Android, when asked for with -DQB_ANDROID_SUITES=ON (with -DQB_TEST_SWITCHES=ON, as on Linux); the
# root CMakeLists.txt adds this folder after everything else, and QB_BUILD_TOOLS must be OFF in that build.
find_package(Qt6 REQUIRED COMPONENTS Test Network)
set(QB_SUITES_DEVICE "/sdcard/Download/qbsuites")
# (Android 0.106.0, item 340) the build folder of the suites is the app's own folder, not the shared storage: libraries there can be
# loaded (the fake engines, the plug-ins), which the shared storage does not allow. The launcher fills it at its start: the fake
# engines from the app's library folder, the rest from <shared storage>/qbsuites/build, where packaging/android/android-tests.sh
# puts it (launcher.cpp)
set(QB_SUITES_PRIVATE "/data/user/0/io.github.shelin_boop.quillbinder.suites/files")
set(QB_SUITES_HERE "${CMAKE_CURRENT_SOURCE_DIR}")
set_property(GLOBAL PROPERTY QB_SUITE_TARGETS "")

function(add_executable name)
  set(sources "")
  foreach(s IN LISTS ARGN)
    if(s MATCHES "TARGET_OBJECTS:qb_resources" OR s STREQUAL "EXCLUDE_FROM_ALL" OR s STREQUAL "WIN32")
      continue()
    endif()
    list(APPEND sources "${s}")
  endforeach()
  add_library(${name} SHARED ${sources} "${QB_SUITES_HERE}/suite_entry.cpp")
  _target_compile_definitions(${name} PRIVATE main=qb_suite_main)
  # suite_entry.cpp adds the test fonts through Qt GUI (some suites link only Qt Core and Test)
  _target_link_libraries(${name} PRIVATE Qt6::Gui)
  set_target_properties(${name} PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/suite-libs")
  set_property(GLOBAL APPEND PROPERTY QB_SUITE_TARGETS ${name})
endfunction()

function(target_link_libraries tgt)
  get_property(suites GLOBAL PROPERTY QB_SUITE_TARGETS)
  set(args "")
  foreach(a IN LISTS ARGN)
    if(tgt IN_LIST suites AND (a STREQUAL "qbui" OR a STREQUAL "qbcore"))
      list(APPEND args qbsuitebase)
    elseif(a STREQUAL "pthread" OR a STREQUAL "-lpthread")
      # (Android's C library has the threads itself: there is no libpthread)
    else()
      list(APPEND args "${a}")
    endif()
  endforeach()
  _target_link_libraries(${tgt} ${args})
endfunction()

function(target_compile_definitions tgt)
  get_property(suites GLOBAL PROPERTY QB_SUITE_TARGETS)
  if(tgt IN_LIST suites)
    # (the build folder first: it lies inside the source folder)
    string(REPLACE "${CMAKE_BINARY_DIR}" "${QB_SUITES_PRIVATE}/build" args "${ARGN}")
    string(REPLACE "${CMAKE_SOURCE_DIR}" "${QB_SUITES_DEVICE}/source" args "${args}")
    _target_compile_definitions(${tgt} ${args})
  else()
    _target_compile_definitions(${tgt} ${ARGN})
  endif()
endfunction()

# the program's libraries and resources as one shared library of the app
# (with the tablet's own interface code, as the program has it: qbui calls it on Android)
add_library(qbsuitebase SHARED "${QB_SUITES_HERE}/base.cpp" $<TARGET_OBJECTS:qb_resources>
  ${CMAKE_SOURCE_DIR}/src/android/Mobile.h ${CMAKE_SOURCE_DIR}/src/android/MobileBars.cpp
  ${CMAKE_SOURCE_DIR}/src/android/MobileTouch.cpp ${CMAKE_SOURCE_DIR}/src/android/MobileHandles.cpp
  ${CMAKE_SOURCE_DIR}/src/android/MobileFiles.cpp ${CMAKE_SOURCE_DIR}/src/android/MobileStart.cpp
  ${CMAKE_SOURCE_DIR}/src/android/MobileOpen.cpp ${CMAKE_SOURCE_DIR}/src/android/MobileCare.cpp
  ${CMAKE_SOURCE_DIR}/src/android/MobilePen.cpp ${CMAKE_SOURCE_DIR}/src/android/MobileWords.cpp
  ${CMAKE_SOURCE_DIR}/src/android/MobileRoom.cpp ${CMAKE_SOURCE_DIR}/src/android/MobileShown.cpp
  ${CMAKE_SOURCE_DIR}/src/android/MobileSecret.cpp
  # (Android 0.106.0, item 340) the fault shim of the suites' child runs and the call-table hooks it is put in place with
  "${QB_SUITES_HERE}/../faultshim_android.cpp" "${QB_SUITES_HERE}/../plthook.cpp")
set_source_files_properties("${QB_SUITES_HERE}/../faultshim_android.cpp" PROPERTIES COMPILE_OPTIONS "-U_FORTIFY_SOURCE;-fno-exceptions"
  SKIP_AUTOMOC ON)
# qbui and qbcore only inside qbsuitebase (PRIVATE): linked PUBLIC, every suite carried its own whole copy of them (the
# third and fourth runs filled the build machine's disk); the suites take their folders and definitions from here
_target_link_libraries(qbsuitebase PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,qbui,qbcore>" Qt6::GuiPrivate Qt6::WidgetsPrivate)
_target_link_libraries(qbsuitebase PUBLIC Qt6::Core Qt6::Gui Qt6::Widgets
  Qt6::Svg Qt6::PrintSupport Qt6::Pdf Qt6::PdfWidgets Qt6::Network Qt6::Xml Qt6::Test ZLIB::ZLIB)
target_include_directories(qbsuitebase PUBLIC "${CMAKE_SOURCE_DIR}/src" "${CMAKE_BINARY_DIR}/generated"
  "$<TARGET_PROPERTY:qbui,INTERFACE_INCLUDE_DIRECTORIES>" "$<TARGET_PROPERTY:qbcore,INTERFACE_INCLUDE_DIRECTORIES>")
_target_compile_definitions(qbsuitebase PUBLIC "$<TARGET_PROPERTY:qbui,INTERFACE_COMPILE_DEFINITIONS>"
  "$<TARGET_PROPERTY:qbcore,INTERFACE_COMPILE_DEFINITIONS>")

# the four files that include Botan's headers are compiled with hidden symbols for the program (CMakeLists.txt); the
# suites call into them through qbsuitebase, so here they keep only their C++20
set_source_files_properties(
  ${CMAKE_SOURCE_DIR}/src/core/crypto/Wallet.cpp ${CMAKE_SOURCE_DIR}/src/core/collab/net/DeviceIdentity.cpp
  ${CMAKE_SOURCE_DIR}/src/core/collab/net/TlsLink.cpp ${CMAKE_SOURCE_DIR}/src/core/collab/net/Pairing.cpp
  DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTIES COMPILE_OPTIONS "-std=c++20")

# the suites, as tests/CMakeLists.txt makes them
add_subdirectory("${CMAKE_SOURCE_DIR}/tests" suites-build)

# the app: its main runs one suite
get_property(QB_SUITES_ALL GLOBAL PROPERTY QB_SUITE_TARGETS)
qt_add_executable(qb_suites "${QB_SUITES_HERE}/launcher.cpp"
  # (Android 0.106.0, item 340) the second processes (tests/android/childrun.h) and the program's own main(), which a second process
  # runs as "the program" (renamed qb_program_main here)
  "${QB_SUITES_HERE}/../childrun.cpp" "${QB_SUITES_HERE}/../childrun.h" "${CMAKE_SOURCE_DIR}/src/main.cpp")
set_source_files_properties("${CMAKE_SOURCE_DIR}/src/main.cpp" PROPERTIES COMPILE_DEFINITIONS "main=qb_program_main")
_target_link_libraries(qb_suites PRIVATE qbsuitebase)
set(QB_SUITE_FILES "")
foreach(s IN LISTS QB_SUITES_ALL)
  list(APPEND QB_SUITE_FILES "$<TARGET_FILE:${s}>")
endforeach()
# (Android 0.106.0, item 340) the fake AI engine and the fake voice engine of tests/CMakeLists.txt in the app's library folder: the
# launcher copies them to <build>/tests/fake-ai-engine and fake-voice-engine, where the suites look for them (245)
foreach(fake qb-fake-qbai qb-fake-qbvoice)
  if(TARGET ${fake})
    list(APPEND QB_SUITE_FILES "$<TARGET_FILE:${fake}>")
    add_dependencies(qb_suites ${fake})
  endif()
endforeach()
# 1.0 (item 164): libqbwan for the suite wan1 (tools/build-qbwan.sh android x86_64 .qbwan/x86_64)
if(EXISTS "${QB_QBWAN_DIR}/lib/libqbwan.so")
  list(APPEND QB_SUITE_FILES "${QB_QBWAN_DIR}/lib/libqbwan.so")
endif()
# (Android 0.106.0) OpenSSL's two libraries, as the program's APK carries them: Qt's TLS for the suites' https and certificates
if(QB_ANDROID_OPENSSL AND EXISTS "${QB_ANDROID_OPENSSL}/lib/libssl_3.so" AND EXISTS "${QB_ANDROID_OPENSSL}/lib/libcrypto_3.so")
  list(APPEND QB_SUITE_FILES "${QB_ANDROID_OPENSSL}/lib/libcrypto_3.so" "${QB_ANDROID_OPENSSL}/lib/libssl_3.so")
endif()
add_dependencies(qb_suites ${QB_SUITES_ALL})
set_target_properties(qb_suites PROPERTIES
  QT_ANDROID_PACKAGE_SOURCE_DIR "${QB_ANDROID_PACKAGE_DIR}"
  QT_ANDROID_PACKAGE_NAME "io.github.shelin_boop.quillbinder.suites"
  QT_ANDROID_APP_NAME "Quillbinder Test Suites"
  QT_ANDROID_APP_ICON "@mipmap/ic_launcher"
  QT_ANDROID_VERSION_NAME "${APP_VERSION_SHOWN}, test suites"
  QT_ANDROID_VERSION_CODE "${QB_ANDROID_VERSION_CODE}"
  QT_ANDROID_MIN_SDK_VERSION 28
  QT_ANDROID_TARGET_SDK_VERSION 36
  QT_ANDROID_COMPILE_SDK_VERSION 36
  QT_ANDROID_EXTRA_LIBS "${QB_SUITE_FILES}")
# (Android 0.106.0, item 340) the test app's own package: the second processes and their launcher (../TestPackage.cmake)
include("${QB_SUITES_HERE}/../TestPackage.cmake")
qb_test_package(qb_suites "${CMAKE_BINARY_DIR}/android-package-suites")
# Qt Multimedia, as the program's APK carries it (root CMakeLists.txt): the parts Speech Transcription and Media Playback need it
if(TARGET Qt6::Multimedia)
  _target_link_libraries(qb_suites PRIVATE Qt6::Multimedia)
endif()
if(QB_APK_PLUGINS)
  add_dependencies(qb_suites ${QB_APK_PLUGINS})
  set_property(TARGET qb_suites PROPERTY QT_ANDROID_EXTRA_PLUGINS "${CMAKE_BINARY_DIR}/apk-plugins")
endif()
list(LENGTH QB_SUITES_ALL QB_SUITES_COUNT)
message(STATUS "Android: ${QB_SUITES_COUNT} suites in the app qb_suites")
