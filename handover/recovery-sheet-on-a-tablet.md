kind: changed
areas: ui, behavior
files: src/ui/RecoverySheet.cpp, src/ui/RecoverySheet.h, src/ui/ChangeOver.cpp
suites: v0113u, v0113c
state: finished

On a tablet the recovery sheet is written by hand: it has no Print..., because a tablet can print only into a PDF file, and the six words would lie readable in a folder. The on-screen keyboard is asked not to learn the words. Test: the system test's case A-W11 (the windows of the keys by finger and pen).
