kind: defect
areas: ui, behavior
files: src/android/MobileShown.cpp, src/android/Mobile.h, src/android/MobileCare.cpp, packaging/android/package/src/io/github/shelin_boop/quillbinder/WindowOnScreen.java, CMakeLists.txt
suites: 
state: finished

Once in the system test a window was open for the program and not on the screen, and no tap reached it; the cause is not known. The program now asks Android a moment after each window or menu opens whether its view can be seen and tapped, puts it right if not, and writes what was wrong into the log.
