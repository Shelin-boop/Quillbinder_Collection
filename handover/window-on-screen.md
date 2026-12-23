kind: defect
areas: ui, behavior
files: src/android/MobileShown.cpp, src/android/Mobile.h, src/android/MobileCare.cpp, packaging/android/package/src/io/github/shelin_boop/quillbinder/WindowOnScreen.java, CMakeLists.txt
suites: 
state: finished

Now and then a new window or submenu was open for the program and not on the screen, and no tap reached it: the order to show it got lost between Qt and Android. The program now asks Android a moment after each window or menu opens whether its view can be seen and tapped, has Qt give the order again if not, and writes what was wrong into the log.
