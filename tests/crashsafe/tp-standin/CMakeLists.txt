# The system test's case S-A08 (0.100.0): the Translation Helper's own plug-in, built from the add-on's source with its test switches,
# and a stand-in for its engine (the add-on's LockingEngine.h: the real engine's locking, answers by what the model is told, a load and a
# batch that take as long as the case says). No model and no engine library of the add-on are needed. tools/run-crashsafe.sh builds it:
#   cmake -S tests/crashsafe/tp-standin -B build/tp-st -G Ninja -DCMAKE_PREFIX_PATH=<Qt> && cmake --build build/tp-st
cmake_minimum_required(VERSION 3.21)
project(QbTranslationStandin LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(TP_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/../../../addons/translation-proofreading/source)
set(TP_TEST_SWITCHES ON CACHE BOOL "" FORCE)
set(TP_DEPS_DIR "${CMAKE_BINARY_DIR}/no-engine-libraries" CACHE PATH "" FORCE)   # (the add-on's real engine is not built)
add_subdirectory(${TP_SOURCE} addon-build)
find_package(Qt6 REQUIRED COMPONENTS Core)
add_library(qb-tp-standin MODULE standin.cpp)
target_include_directories(qb-tp-standin PRIVATE ${TP_SOURCE}/src ${TP_SOURCE}/tests)
target_link_libraries(qb-tp-standin PRIVATE Qt6::Core)
set_target_properties(qb-tp-standin PROPERTIES OUTPUT_NAME qb-tp-engine PREFIX "lib" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/engine
  CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON AUTOMOC OFF)
# (Windows 0.106.0, item 304) the name the add-on loads there, qb-tp-engine.dll (TranslateTool.cpp), in the same folder
if(WIN32)
  set_target_properties(qb-tp-standin PROPERTIES PREFIX "" RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/engine)
endif()
