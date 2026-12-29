kind: fixed
areas: ui
files: src/ui/MainWindow.cpp
suites: v0113c
state: finished

The window that shows the progress of a backup or of its decryption goes as soon as that is done. Before, it stood in front of everything until the whole job was over (a restored project opened, Change Over at its end), and with a backup that takes longer than 0.7 s to decrypt the Cancel of Change Over could not be reached.
