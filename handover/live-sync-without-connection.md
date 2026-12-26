kind: added
areas: ui, behavior, protocol, file-format
files: src/core/collab/, src/core/translation/ServerLink.cpp, translation-server/src/ServerCore.cpp, src/ui/ProjectQuestions.*, src/ui/QuestionsDialog.*, src/ui/DiffHtml.*, src/ui/LiveSyncTab.*, src/ui/LiveSyncUi.*, src/ui/LiveSyncDialogs.*, src/ui/RowMarks.*, src/ui/BinderPanel.*, src/ui/MainWindowLiveSync.*
suites: lsr, v0111r, v0111q, v1101l, ls1, ls4, ls5, ls6, ls7, ls9, ls10
state: finished

Live Sync without a constant connection: every device that may write can always write, also when it cannot reach any other device, and the devices are brought together when they meet again. Which text is newer is decided by a mark that every change carries and not by the clock; when the same thing was changed on two devices, both versions are kept and the writer is asked, in a bar over the text and in the window Changed on Two Devices. Live Sync's protocol is version 3, so devices with 0.110 take part again after their update.
