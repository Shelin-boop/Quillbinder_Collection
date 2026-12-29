kind: fixed
areas: other
files: .github/workflows/android.yml
suites: handover
state: finished

The build of the app fetches ONNX Runtime (the engine of handwriting recognition) from the repository's own copy, and makes that copy from Maven Central when it is not there yet. Until now the build could not reach the copy, and the engine was missing in the app whenever Maven Central had too much to do.
