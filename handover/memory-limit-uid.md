kind: defect
areas: behavior
files: src/core/SystemMemory.cpp, src/core/SystemMemory.h, src/core/SystemMemoryAndroid.cpp, src/core/ModelMemory.cpp, src/core/ModelMemory.h, src/android/MobileStart.cpp
suites: v0106d
state: finished

On Android 17 the AI models' memory rule now finds the app's memory limit where Android sets it, on the app's own level above its process, and keeps 90 % of it, where Android begins to slow the app down. When Android puts the app away and the app uses more than Android allows an app it does not show, the models not in use are unloaded, so that Android does not end the app for them.
