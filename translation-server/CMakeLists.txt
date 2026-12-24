# Quillbinder Translation Server: a small program of its own that translates for the writer's other devices with a model on this
# computer's graphics card. It shares with Quillbinder: the encrypted link and the pairing (src/core/collab/net, in qbcore), the wire
# format (src/core/translation), the choice of the device (src/core/AiEngine.h), the engine (libqbai of addons/ai-engine) and the
# models' catalog and download of the Translation Helper (addons/translation-proofreading/source).
# The checks: tests/v1100t_tests.cpp. The AppImage: packaging/build-appimage.sh.
find_package(Qt6 REQUIRED COMPONENTS Widgets Network Svg)

set(QBTS_HELPER ${CMAKE_SOURCE_DIR}/addons/translation-proofreading/source)
add_library(qbtscore STATIC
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
target_link_libraries(qbtscore PUBLIC qbcore Qt6::Widgets Qt6::Network Qt6::Svg)

# (an object library, like the program's own resources: a static library's resources would be left out)
add_library(qbtsresources OBJECT resources/server.qrc)
target_link_libraries(qbtsresources PRIVATE Qt6::Core)

add_executable(quillbinder-translation-server src/main.cpp $<TARGET_OBJECTS:qbtsresources>)
target_link_libraries(quillbinder-translation-server PRIVATE qbtscore)
set_target_properties(quillbinder-translation-server PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/translation-server)
