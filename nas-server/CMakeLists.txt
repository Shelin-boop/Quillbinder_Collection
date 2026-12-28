# Quillbinder Server (0.111.0): a small program of its own that takes part in Live Sync without a window, on a computer that runs all the
# time (a NAS). It hosts the projects that are put on it and makes their backups. From Quillbinder it uses Live Sync's service and what
# that needs (qbcore); its setup page is a page in the browser (HttpServer, SetupPage).
# The checks: tests/v0111n_tests.cpp. The container: Dockerfile, compose.yaml, packaging/.
find_package(Qt6 REQUIRED COMPONENTS Core Gui Network)

add_library(qbnascore STATIC
  src/HttpServer.cpp src/HttpServer.h
  src/KeyFile.cpp src/KeyFile.h
  src/KeyPlace.cpp src/KeyPlace.h
  src/LockBox.cpp src/LockBox.h
  src/Locks.cpp src/Locks.h
  src/NasServer.cpp src/NasServer.h
  src/PagePassword.cpp src/PagePassword.h
  src/LocksPage.cpp
  src/Token.cpp src/Token.h
  src/SetupPage.cpp src/SetupPage.h)
target_include_directories(qbnascore PUBLIC src)
target_link_libraries(qbnascore PUBLIC qbcore Qt6::Core Qt6::Gui Qt6::Network)

# (an object library, like the program's own resources: a static library's resources would be left out)
add_library(qbnasresources OBJECT resources/server.qrc)
target_link_libraries(qbnasresources PRIVATE Qt6::Core)

add_executable(quillbinder-server src/main.cpp $<TARGET_OBJECTS:qbnasresources>)
target_link_libraries(quillbinder-server PRIVATE qbnascore)
set_target_properties(quillbinder-server PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/nas-server)

# For the container only (packaging/build-image.sh asks for this component by its name; the program's own install leaves it out):
# the server finds the libraries that stand beside it.
set_target_properties(quillbinder-server PROPERTIES INSTALL_RPATH "$ORIGIN/../lib")
install(TARGETS quillbinder-server RUNTIME DESTINATION bin COMPONENT nas-server EXCLUDE_FROM_ALL)
