kind: defect
areas: ui, behavior
files: src/android/MobileTouch.cpp, src/android/MobilePen.cpp, src/android/Mobile.h, packaging/android/package/src/io/github/shelin_boop/quillbinder/PenActivity.java
suites: 
state: finished

A tap with a pen or a mouse goes through the small help text beside the pointer, which took the tap for itself on the tablet; on a busy tablet a quick tap no longer reaches a button in the wrong order (pressed, but without effect).
