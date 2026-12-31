# The system test on Android (2026-11-14).
#
# The system test (crash safety and usability) as an Android app of its own, from the one harness of every system
# (tests/crashsafe, the Android forms inside Q_OS_ANDROID and crashsafe/cs_plat.cpp, Android 0.100.0; Android's own
# cases in crashsafe/cs_android.cpp), built with Qt's command for Android apps, with the tablet's own interface code
# (src/android) in it as in the program. A script on the build machine (packaging/android/android-system-test.sh)
# installs it on an emulated tablet and starts it once per case, with the case's name as the app's arguments;
# tests/android/st_android.cpp is what an app needs for that (arguments in place of the environment, the case's
# output into a file). Only for Android (the root CMakeLists.txt adds this folder inside if(ANDROID), when asked
# with -DQB_ANDROID_SYSTEM_TEST=ON, which needs -DQB_TEST_SWITCHES=ON as the Linux test builds do).
find_package(Qt6 REQUIRED COMPONENTS Test)
set(QB_ST_APP qb_system_test)
set(CS ${CMAKE_SOURCE_DIR}/tests/crashsafe)
# (the Linux list of tests/CMakeLists.txt, without the LD_PRELOAD library driver.cpp, with faultinject.cpp in the app's own form
# (Android 0.106.0, item 342), with Android's own cases and the ZIP helpers that stand in for unzip and tools/make-package.py)
set(QB_ST_SOURCES ${CMAKE_SOURCE_DIR}/tests/crashsafe_tests.cpp ${CS}/cs_plat.cpp ${CS}/cs_common.cpp ${CS}/cs_tables.cpp
  ${CS}/cs_cases.cpp ${CS}/cs_process.cpp ${CS}/cs_sync.cpp ${CS}/cs_list.cpp ${CS}/cs_component.cpp ${CS}/cs_component2.cpp
  ${CS}/cs_component3.cpp ${CS}/cs_sys_common.cpp ${CS}/cs_sys_projects.cpp ${CS}/cs_sys_writing.cpp ${CS}/cs_sys_writing2.cpp
  ${CS}/cs_sys_views.cpp ${CS}/cs_sys_more.cpp ${CS}/cs_sys_rest.cpp ${CS}/cs_usability.cpp ${CS}/cs_faults.cpp
  ${CS}/cs_roundtrip.cpp ${CS}/cs_audit.cpp ${CS}/cs_new090.cpp ${CS}/cs_enc099.cpp ${CS}/cs_new099.cpp ${CS}/cs_new099b.cpp
  ${CS}/cs_new099c.cpp ${CS}/cs_new099d.cpp ${CS}/cs_livesync.cpp ${CS}/wl_fake_input.cpp ${CS}/cs_new0100.cpp
  ${CS}/cs_new0100b.cpp ${CS}/cs_new0100c.cpp ${CS}/cs_android.cpp ${CS}/cs_android2.cpp ${CS}/cs_hands.cpp ${CS}/cs_zip.cpp
  # (Windows 0.106.0, item 313) the cases of rc6 (U-32 to U-35, cs_new0106.cpp, missing here since rc6: the app is a library on
  # Android, which links with names it does not hold, so the build did not show it)
  ${CS}/cs_new0106.cpp
  # (Android 0.106.0, item 342) the fault rules, in the app: put into the libraries' call tables by a sub-run with faults
  ${CS}/faultinject_android.cpp plthook.cpp plthook.h
  # (items 341 to 344) the second processes (childrun.h), the driver of real programs and the program's own main(), which a second
  # process runs as "the program" (renamed qb_program_main here)
  childrun.cpp childrun.h ${CS}/driver.cpp ${CMAKE_SOURCE_DIR}/src/main.cpp
  # (item 343) the window, key and pointer functions of the platform layer on the tablet
  ${CS}/cs_plat_android.cpp)
qt_add_executable(${QB_ST_APP}
  ${QB_ST_SOURCES} ${CS}/cs.h ${CS}/cs_plat.h
  ${CMAKE_SOURCE_DIR}/plugins/tools/speech-transcription/SpeechLogic.cpp
  st_android.cpp st_android.h
  # the tablet's own interface code, as in the program
  ${CMAKE_SOURCE_DIR}/src/android/Mobile.h ${CMAKE_SOURCE_DIR}/src/android/MobileBars.cpp
  ${CMAKE_SOURCE_DIR}/src/android/MobileTouch.cpp ${CMAKE_SOURCE_DIR}/src/android/MobileHandles.cpp
  ${CMAKE_SOURCE_DIR}/src/android/MobileFiles.cpp
  ${CMAKE_SOURCE_DIR}/src/android/MobileStart.cpp ${CMAKE_SOURCE_DIR}/src/android/MobileOpen.cpp
  ${CMAKE_SOURCE_DIR}/src/android/MobileCare.cpp ${CMAKE_SOURCE_DIR}/src/android/MobilePen.cpp
  ${CMAKE_SOURCE_DIR}/src/android/MobileWords.cpp
  ${CMAKE_SOURCE_DIR}/src/android/MobileRoom.cpp ${CMAKE_SOURCE_DIR}/src/android/MobileShown.cpp
  ${CMAKE_SOURCE_DIR}/src/android/MobileSecret.cpp
  ${QB_RESOURCES_QRC} ${CMAKE_SOURCE_DIR}/translations/translations.qrc)
target_include_directories(${QB_ST_APP} PRIVATE ${CS} ${CMAKE_SOURCE_DIR}/tests ${CMAKE_SOURCE_DIR}/plugins/tools ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(${QB_ST_APP} PRIVATE qbui Qt6::Test Qt6::Network Qt6::GuiPrivate Qt6::WidgetsPrivate)
set_source_files_properties(${CMAKE_SOURCE_DIR}/src/main.cpp PROPERTIES COMPILE_DEFINITIONS "main=qb_program_main")
set_source_files_properties(${CS}/driver.cpp PROPERTIES SKIP_AUTOMOC ON)
# (item 342) faultinject.cpp: without _FORTIFY_SOURCE (its inline forms of open clash with the wrappers' declarations)
set_source_files_properties(${CS}/faultinject_android.cpp PROPERTIES COMPILE_OPTIONS "-U_FORTIFY_SOURCE;-fno-exceptions"
  SKIP_PRECOMPILE_HEADERS ON SKIP_AUTOMOC ON)
# The build machine's folders mean nothing on the tablet: the script names the tablet's ones when it starts a case
# (QB_CS_BUILD, QB_CS_SOURCE; tests/crashsafe_tests.cpp).
target_compile_definitions(${QB_ST_APP} PRIVATE QB_TEST_BUILD_DIR="/qbst/build" QB_TEST_SOURCE_DIR="/qbst/source")
set_target_properties(${QB_ST_APP} PROPERTIES
  QT_ANDROID_PACKAGE_SOURCE_DIR "${QB_ANDROID_PACKAGE_DIR}"
  QT_ANDROID_PACKAGE_NAME "io.github.shelin_boop.quillbinder.systemtest"
  QT_ANDROID_APP_NAME "Quillbinder System Test"
  QT_ANDROID_APP_ICON "@mipmap/ic_launcher"
  QT_ANDROID_VERSION_NAME "${APP_VERSION_SHOWN}, system test"
  QT_ANDROID_VERSION_CODE "${QB_ANDROID_VERSION_CODE}"
  QT_ANDROID_MIN_SDK_VERSION 28
  QT_ANDROID_TARGET_SDK_VERSION 36
  QT_ANDROID_COMPILE_SDK_VERSION 36)
# Qt Multimedia, as the program's APK carries it (root CMakeLists.txt): the parts Speech Transcription and Media Playback need
# it, and a part cannot bring Qt's own libraries into the app's library folder (without it the speech part installed but its
# library did not load: S-R01, S-R05, S-R06, U-23)
if(TARGET Qt6::Multimedia)
  target_link_libraries(${QB_ST_APP} PRIVATE Qt6::Multimedia)
endif()
# the plug-ins the program's APK carries (root CMakeLists.txt, QB_APK_PLUGINS): the cases meet the same program
if(QB_APK_PLUGINS)
  add_dependencies(${QB_ST_APP} ${QB_APK_PLUGINS})
  set_property(TARGET ${QB_ST_APP} PROPERTY QT_ANDROID_EXTRA_PLUGINS "${CMAKE_BINARY_DIR}/apk-plugins")
endif()
# (Android 0.106.0, items 341 to 344) the test app's own package: the second processes and their launcher (TestPackage.cmake)
include(TestPackage.cmake)
qb_test_package(${QB_ST_APP} "${CMAKE_BINARY_DIR}/android-package-st")
# (Android 0.106.0, item 344) the fake AI engine and the fake voice engine of the Linux build, built for the tablet: the app's own
# libraries libqbfakeai.so and libqbfakevoice.so (plat::fakeAiEngine, plat::fakeVoiceEngine), for the Read Aloud, model and Speech
# Transcription cases (S-J, S-G05, U-23, S-R06, S-R07, X-14)
add_library(qbfakeai SHARED ${CMAKE_SOURCE_DIR}/tests/fakeqbai/FakeQbAi.cpp)
target_include_directories(qbfakeai PRIVATE ${CMAKE_SOURCE_DIR}/src)
set_target_properties(qbfakeai PROPERTIES CXX_VISIBILITY_PRESET hidden AUTOMOC OFF)
add_library(qbfakevoice SHARED ${CMAKE_SOURCE_DIR}/tests/fakeqbvoice/FakeQbVoice.cpp)
target_include_directories(qbfakevoice PRIVATE ${CMAKE_SOURCE_DIR}/src)
set_target_properties(qbfakevoice PROPERTIES CXX_VISIBILITY_PRESET hidden AUTOMOC OFF)
add_dependencies(${QB_ST_APP} qbfakeai qbfakevoice)
set_property(TARGET ${QB_ST_APP} APPEND PROPERTY QT_ANDROID_EXTRA_LIBS "$<TARGET_FILE:qbfakeai>" "$<TARGET_FILE:qbfakevoice>")
# (Android 0.106.0, items 341, 344) the real parts of S-F12 and S-F14: libqbwan (the internet) and libqbvoice (Read Aloud's small voices),
# when the build made them (packaging/android/android-system-test.sh); the cases find them in the app's library folder
if(EXISTS "${QB_QBWAN_DIR}/lib/libqbwan.so")
  set_property(TARGET ${QB_ST_APP} APPEND PROPERTY QT_ANDROID_EXTRA_LIBS "${QB_QBWAN_DIR}/lib/libqbwan.so")
endif()
# (Android 0.106.0) OpenSSL's two libraries, as the program's APK carries them (root CMakeLists.txt): Qt's TLS for the cases' https,
# Live Sync's certificates and the second processes (the probe of 2026-12-15: "secure connections (https) DO NOT WORK" in this app)
if(QB_ANDROID_OPENSSL AND EXISTS "${QB_ANDROID_OPENSSL}/lib/libssl_3.so" AND EXISTS "${QB_ANDROID_OPENSSL}/lib/libcrypto_3.so")
  set_property(TARGET ${QB_ST_APP} APPEND PROPERTY QT_ANDROID_EXTRA_LIBS
    "${QB_ANDROID_OPENSSL}/lib/libcrypto_3.so" "${QB_ANDROID_OPENSSL}/lib/libssl_3.so")
endif()
set(QB_QBVOICE_DIR "" CACHE PATH "libqbvoice's folder for the system test app (tools/build-qbvoice.sh android)")
if(QB_QBVOICE_DIR AND EXISTS "${QB_QBVOICE_DIR}/lib/libqbvoice.so")
  set_property(TARGET ${QB_ST_APP} APPEND PROPERTY QT_ANDROID_EXTRA_LIBS "${QB_QBVOICE_DIR}/lib/libqbvoice.so")
endif()
