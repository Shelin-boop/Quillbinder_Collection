kind: fixed
areas: ui, behavior
files: src/ui/ProjectCryptoUi.cpp, src/ui/MainWindow.h, translations/quillbinder_de.*
suites: ls9
state: finished

"Encrypted project" in File > Options > Encryption is refused while Live Sync shares the project, also with Live Sync turned off, and the message names Stop Sharing (on the hosting device) or Leave (on a joined one). Before, the files were converted while the service went on with the files it knew: text written afterwards on the hosting device was lost, and a joined device's copy could not be opened any more.
