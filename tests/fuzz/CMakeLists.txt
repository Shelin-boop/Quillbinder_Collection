# libFuzzer harnesses (0.80.0, tests/fuzz/README.md): one program per reader, with the whole build instrumented
# (CMakeLists.txt adds -fsanitize=fuzzer-no-link,address when QB_FUZZ is ON).
# (0.109.0, item 389: html, the web importer's reader; .github/workflows/fuzz.yml runs every one of them each week)
set(QB_FUZZ_READERS rtf markdown xml zip word97 html)
set(_n 1)
foreach(r IN LISTS QB_FUZZ_READERS)
  add_executable(qb_fuzz_${r} fuzz_reader.cpp ${CMAKE_SOURCE_DIR}/plugins/importers/word97/Cfb.cpp
                 ${CMAKE_SOURCE_DIR}/plugins/importers/word97/WordReader.cpp
                 ${CMAKE_SOURCE_DIR}/plugins/importers/web/Html.cpp ${CMAKE_SOURCE_DIR}/plugins/importers/web/Article.cpp)
  target_link_libraries(qb_fuzz_${r} PRIVATE qbui)
  target_include_directories(qb_fuzz_${r} PRIVATE ${CMAKE_SOURCE_DIR}/plugins/importers/word97 ${CMAKE_SOURCE_DIR}/plugins/importers/web)
  target_compile_definitions(qb_fuzz_${r} PRIVATE QB_FUZZ_TARGET=${_n})
  target_link_options(qb_fuzz_${r} PRIVATE -fsanitize=fuzzer,address)
  math(EXPR _n "${_n} + 1")
endforeach()
