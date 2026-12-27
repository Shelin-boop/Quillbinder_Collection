# The test apps' Android package (Android 0.106.0, items 340 to 344): the program's package (QB_ANDROID_PACKAGE_DIR) with what only
# a test app has, never the program's APK:
#  - the five child activities (tests/android/java/ChildActivity*.java) in the processes ":child1" to ":child5", which Qt starts with
#    "--qb-child <n>" (tests/android/childrun.h);
#  - the app's own activity keeps running while a child's window is in front (android.app.background_running);
#  - the launcher libqbchild.so (tests/android/childlauncher.cpp), a program in the app's library folder, and the libraries extracted
#    into that folder at the install (Qt's build.gradle with useLegacyPackaging).
# qb_test_package(<target> <folder>): makes <folder> and gives it to <target>, with the launcher among its libraries.
set(QB_TEST_ANDROID_DIR "${CMAKE_CURRENT_LIST_DIR}")
if(NOT TARGET qbchild)
  # (the suites app wraps add_executable to make a suite a library: CMake's own command then is _add_executable)
  if(COMMAND _add_executable)
    _add_executable(qbchild "${QB_TEST_ANDROID_DIR}/childlauncher.cpp")
  else()
    add_executable(qbchild "${QB_TEST_ANDROID_DIR}/childlauncher.cpp")
  endif()
  # (a program with the name of a library: Android installs only lib*.so files into the folder an app may start files from)
  set_target_properties(qbchild PROPERTIES OUTPUT_NAME "libqbchild.so" SUFFIX "" AUTOMOC OFF
                        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qbchild")
  target_link_options(qbchild PRIVATE -static-libstdc++)
endif()

function(qb_test_package target folder)
  file(REMOVE_RECURSE "${folder}")
  file(COPY "${QB_ANDROID_PACKAGE_DIR}/" DESTINATION "${folder}")
  file(GLOB java "${QB_TEST_ANDROID_DIR}/java/*.java")
  file(COPY ${java} DESTINATION "${folder}/src/io/github/shelin_boop/quillbinder")
  file(READ "${folder}/AndroidManifest.xml" manifest)
  # the app's own activity: on while a child's window is in front (its first meta-data block is its arguments')
  string(FIND "${manifest}" "android.app.arguments" at)
  if(at LESS 0)
    message(FATAL_ERROR "qb_test_package: the manifest has no android.app.arguments")
  endif()
  string(REGEX REPLACE "(android:name=\"android.app.arguments\"[^/]*/>)"
         "\\1\n            <meta-data android:name=\"android.app.background_running\" android:value=\"true\" />" manifest "${manifest}")
  set(children "")
  # (0.111.0) the fifth is put away by Android as the program's own activity is (no background_running): a case asks for it with
  # QB_CHILD_PAUSES=1 (tests/android/childlauncher.cpp)
  foreach(n 1 2 3 4 5)
    set(runs "\n            <meta-data android:name=\"android.app.background_running\" android:value=\"true\" />")
    if(n EQUAL 5)
      set(runs "")
    endif()
    string(APPEND children "
        <!-- the test app's second process ${n} (tests/android/TestPackage.cmake) -->
        <activity
            android:name=\"io.github.shelin_boop.quillbinder.ChildActivity${n}\"
            android:process=\":child${n}\"
            android:configChanges=\"orientation|uiMode|screenLayout|screenSize|smallestScreenSize|layoutDirection|locale|fontScale|keyboard|keyboardHidden|navigation|mcc|mnc|density\"
            android:launchMode=\"standard\"
            android:excludeFromRecents=\"true\"
            android:exported=\"false\">
            <meta-data android:name=\"android.app.lib_name\" android:value=\"-- %%INSERT_APP_LIB_NAME%% --\" />
            <meta-data android:name=\"android.app.arguments\" android:value=\"--qb-child ${n}\" />${runs}
        </activity>")
  endforeach()
  string(REPLACE "</application>" "${children}\n    </application>" manifest "${manifest}")
  # (ChildActivity.toFront: a second process's window in front, for Android's keys and pointer)
  string(REPLACE "<application" "<uses-permission android:name=\"android.permission.REORDER_TASKS\" />\n    <application" manifest "${manifest}")
  # the libraries as files in the app's library folder, where Android lets the app start the launcher and where the fake engines are
  # opened by path: Android keeps them inside the APK otherwise (the probe of 2026-12-15: no second process started, "The AI engine
  # is not installed"). The Android Gradle plugin refuses the manifest's android:extractNativeLibs (the run of 2026-12-15) and wants
  # its own setting: Qt's own build.gradle, with that one line added, goes into the package folder (androiddeployqt then takes it)
  set(_tpl "")
  foreach(c "${QT6_INSTALL_PREFIX}/src/android/templates/build.gradle" "${Qt6Core_DIR}/../../../src/android/templates/build.gradle")
    if(NOT _tpl AND EXISTS "${c}")
      set(_tpl "${c}")
    endif()
  endforeach()
  if(NOT _tpl)
    message(FATAL_ERROR "qb_test_package: Qt's build.gradle template was not found (QT6_INSTALL_PREFIX ${QT6_INSTALL_PREFIX})")
  endif()
  file(READ "${_tpl}" gradle)
  string(FIND "${gradle}" "\nandroid {" at)
  if(at LESS 0)
    message(FATAL_ERROR "qb_test_package: Qt's build.gradle has no android block (${_tpl})")
  endif()
  # (a block of its own at the end: Gradle applies the android blocks in order, so this setting wins over one of the template)
  string(APPEND gradle "\n// Quillbinder's test apps (tests/android/TestPackage.cmake): the libraries extracted at the install\n"
         "android {\n    packagingOptions.jniLibs.useLegacyPackaging = true\n}\n")
  file(WRITE "${folder}/build.gradle" "${gradle}")
  file(WRITE "${folder}/AndroidManifest.xml" "${manifest}")
  set_property(TARGET ${target} PROPERTY QT_ANDROID_PACKAGE_SOURCE_DIR "${folder}")
  set_property(TARGET ${target} APPEND PROPERTY QT_ANDROID_EXTRA_LIBS "$<TARGET_FILE:qbchild>")
  add_dependencies(${target} qbchild)
endfunction()
