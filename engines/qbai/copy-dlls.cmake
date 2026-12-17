# Copies every DLL of FROM into TO (engines/qbai and engines/kokoro on Windows, Windows 0.100.0): the engine's libraries
# beside qbai.dll in the build folder, as in the package, so that the suites can load it from there.
file(GLOB _dlls "${FROM}/*.dll")
foreach(f ${_dlls})
  file(COPY "${f}" DESTINATION "${TO}")
endforeach()
