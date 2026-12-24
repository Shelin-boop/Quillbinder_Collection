# Quillbinder Translation Server: a small program of its own that translates for the writer's other devices with a model on this
# computer's graphics card. It shares with Quillbinder: the encrypted link and the pairing (src/core/collab/net, in qbcore), the wire
# format (src/core/translation), the choice of the device (src/core/AiEngine.h), the engine (qbai.dll of addons/ai-engine) and the
# models' catalog and download of the Translation Helper (addons/translation-proofreading/source).
# The Linux line has the same program (translation-server/ there); different here: Autostart, Firewall, the engine's place, the end for an
# update, the icon. Built, tested and packed by packaging/windows/win-translation-server.sh, apart from Quillbinder.
find_package(Qt6 REQUIRED COMPONENTS Widgets Network Svg)

set(QBTS_HELPER ${CMAKE_SOURCE_DIR}/addons/translation-proofreading/source)
add_library(qbtscore STATIC EXCLUDE_FROM_ALL
  src/Autostart.cpp src/Autostart.h
  src/EngineWorker.cpp src/EngineWorker.h
  src/Firewall.cpp src/Firewall.h
  src/AllowDialog.cpp src/AllowDialog.h
  src/ServerCore.cpp src/ServerCore.h
  src/ServerKeys.cpp src/ServerKeys.h
  src/ServerWindow.cpp src/ServerWindow.h
  src/Status.cpp src/Status.h
  src/Worker.h
  ${QBTS_HELPER}/src/ModelStore.cpp ${QBTS_HELPER}/src/ModelStore.h)
target_include_directories(qbtscore PUBLIC src PRIVATE ${CMAKE_SOURCE_DIR}/src/tools)
target_include_directories(qbtscore PUBLIC $<BUILD_INTERFACE:${QBTS_HELPER}/src>)
target_link_libraries(qbtscore PUBLIC qbcore Qt6::Widgets Qt6::Network Qt6::Svg ole32 oleaut32 uuid shell32)

# (an object library, like the program's own resources: a static library's resources would be left out)
add_library(qbtsresources OBJECT EXCLUDE_FROM_ALL resources/server.qrc)
target_link_libraries(qbtsresources PRIVATE Qt6::Core)

add_executable(quillbinder-translation-server EXCLUDE_FROM_ALL src/main.cpp $<TARGET_OBJECTS:qbtsresources>
  resources/quillbinder-translation-server.rc
  ${CMAKE_SOURCE_DIR}/resources/app/quillbinder-utf8.manifest)   # (the engine opens the model's file by a narrow name)
target_link_libraries(quillbinder-translation-server PRIVATE qbtscore)
set_target_properties(quillbinder-translation-server PROPERTIES WIN32_EXECUTABLE ON
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/translation-server)

if(QB_BUILD_TESTS)
  # qb_translation_server_tests.exe <folder for pictures>
  add_executable(qb_translation_server_tests EXCLUDE_FROM_ALL tests/server_tests.cpp $<TARGET_OBJECTS:qbtsresources>
    ${CMAKE_SOURCE_DIR}/resources/app/quillbinder-utf8.manifest)
  target_link_libraries(qb_translation_server_tests PRIVATE qbtscore)
  target_compile_definitions(qb_translation_server_tests PRIVATE QB_TEST_ENGINE="${CMAKE_BINARY_DIR}/qbai/qbai.dll"
    QB_TEST_SERVER_EXE="${CMAKE_BINARY_DIR}/translation-server/quillbinder-translation-server.exe")
  set_target_properties(qb_translation_server_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/translation-server)
  add_dependencies(qb_translation_server_tests quillbinder-translation-server)
endif()
