kind: fixed
areas: ui, behavior
files: src/android/MobileRoom.cpp, src/android/Mobile.h
suites: v0109c
state: finished

In a small window (the six words of a recovery sheet, a passphrase, a name) the buttons were behind the on-screen keyboard. The window now goes up above the keyboard as a whole when there is room for it, and stays there when the keyboard closes, so that no button leaves from under a finger. A taller window with a page that scrolls (Decrypt a Project...) is less tall while the keyboard is open.
