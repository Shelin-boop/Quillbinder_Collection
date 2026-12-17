# 0.100.0: libqbkokoro, the wrapper inside the Kokoro engine package (addons/kokoro-engine): Kokoro-82M through ONNX Runtime (opened
# with dlopen; only the C header src/third_party/onnxruntime is needed) with espeak-ng for text -> phonemes, behind src/tools/QbKokoro.h.
# espeak-ng: tools/get-espeak.sh builds it static into build/espeak-ng (QB_ESPEAK_DIR); without it a system libespeak-ng (Ubuntu's
# libespeak-ng-dev) is used for local work only (the package's check refuses a library that needs more than the base system).
# The program never links this library: it opens it with QLibrary (core/KokoroEngine.h). Linux only in this part.
if(DEFINED ENV{QB_ESPEAK_DIR})
  set(QB_ESPEAK_DIR "$ENV{QB_ESPEAK_DIR}")
else()
  set(QB_ESPEAK_DIR "${CMAKE_SOURCE_DIR}/build/espeak-ng")
endif()
set(QB_KOKORO_ESPEAK_STATIC OFF)
# Windows 0.100.0: qbkokoro.dll with the static espeak-ng of packaging/windows/win-espeak.sh (espeak-ng.lib)
if(WIN32)
  if(NOT (EXISTS "${QB_ESPEAK_DIR}/lib/espeak-ng.lib" AND EXISTS "${QB_ESPEAK_DIR}/include/espeak-ng/espeak_ng.h"))
    message(STATUS "Kokoro engine: not built (packaging/windows/win-espeak.sh's pack, QB_ESPEAK_DIR, then configure again)")
    return()
  endif()
  add_library(qbkokoro SHARED kokoro.cpp phonemize.cpp phonemize.h npz.cpp npz.h vocab.h ${CMAKE_SOURCE_DIR}/src/tools/QbKokoro.h)
  target_include_directories(qbkokoro PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR})
  target_include_directories(qbkokoro SYSTEM PRIVATE "${QB_ESPEAK_DIR}/include")
  # ESPEAK_NG_STATIC: espeak-ng's headers mark nothing for import (win-espeak.sh); advapi32: its data-path lookup in the registry
  target_compile_definitions(qbkokoro PRIVATE ESPEAK_NG_STATIC NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(qbkokoro PRIVATE "${QB_ESPEAK_DIR}/lib/espeak-ng.lib" advapi32)
  set_target_properties(qbkokoro PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF OUTPUT_NAME qbkokoro
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qbkokoro LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qbkokoro)
  message(STATUS "Kokoro engine: qbkokoro.dll with espeak-ng (${QB_ESPEAK_DIR})")
  return()
endif()
if(EXISTS "${QB_ESPEAK_DIR}/lib/libespeak-ng.a" AND EXISTS "${QB_ESPEAK_DIR}/include/espeak-ng/espeak_ng.h")
  set(QB_KOKORO_ESPEAK_INCLUDE "${QB_ESPEAK_DIR}/include")
  set(QB_KOKORO_ESPEAK_LIBS "${QB_ESPEAK_DIR}/lib/libespeak-ng.a")
  set(QB_KOKORO_ESPEAK_STATIC ON)
else()
  find_path(QB_KOKORO_ESPEAK_INCLUDE espeak-ng/espeak_ng.h)
  find_library(QB_KOKORO_ESPEAK_LIB espeak-ng)
  if(NOT QB_KOKORO_ESPEAK_INCLUDE OR NOT QB_KOKORO_ESPEAK_LIB)
    message(STATUS "Kokoro engine: not built (tools/get-espeak.sh, then configure again)")
    return()
  endif()
  set(QB_KOKORO_ESPEAK_LIBS "${QB_KOKORO_ESPEAK_LIB}")
  message(STATUS "Kokoro engine: espeak-ng of the system (${QB_KOKORO_ESPEAK_LIB}); the package needs the static one of tools/get-espeak.sh")
endif()
add_library(qbkokoro SHARED kokoro.cpp phonemize.cpp phonemize.h npz.cpp npz.h vocab.h ${CMAKE_SOURCE_DIR}/src/tools/QbKokoro.h)
target_include_directories(qbkokoro PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR})
target_include_directories(qbkokoro SYSTEM PRIVATE "${QB_KOKORO_ESPEAK_INCLUDE}")
target_link_libraries(qbkokoro PRIVATE ${QB_KOKORO_ESPEAK_LIBS} ${CMAKE_DL_LIBS})
if(QB_KOKORO_ESPEAK_STATIC)
  # (libespeak-ng.a is built position independent by tools/get-espeak.sh; its symbols stay inside this library)
  target_link_options(qbkokoro PRIVATE "-Wl,--exclude-libs,ALL")
endif()
set_target_properties(qbkokoro PROPERTIES
  AUTOMOC OFF AUTOUIC OFF AUTORCC OFF
  VERSION 1.0.0 SOVERSION 1
  CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON
  LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qbkokoro
  BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN" SKIP_BUILD_RPATH OFF BUILD_WITH_INSTALL_RPATH ON)
message(STATUS "Kokoro engine: libqbkokoro with espeak-ng (${QB_KOKORO_ESPEAK_LIBS})")
