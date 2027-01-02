# Live Sync (0.99.0): how it works

Live Sync keeps one project the same on several devices of one network while they are connected. It is built into the program
(`src/core/collab/`, compiled into `qbcore`), off by default, and with it off nothing of it runs. This note says how the parts fit and
why; the details of each part are in the header of its files and in `live-sync-authority.md` (who hosts). The suites are `ls1` to `ls10`
(`test-suites.md`).

## 0.116.1: two changes of the same thing in the same moment (2027-01-02)
- **Found** by Windows' complete run (`v0116w`, two corrections in the same scene at the same moment), about one loss in 300 tries with a busy window; the code was the same on all systems. Windows and Android have the repair in their 0.116.0. Texts were never in danger: a lock stands before them. It is about files without a lock: the
  story tables, the sheets, settings of the project.
- **The board and the word of its own change** (`story::Board::readAgain`, own): that word can come when the folder has the next commit already (the host is one commit ahead; a follower places the files of a whole group before it tells the windows). The board took the file as its own last state, so what the other device had added looked like something
  removed here. `m_sent` keeps what this window wrote and was not told of yet; that is what becomes the known state.
- **What a change was made from, on the device that hosts** (`ClientSession::submit`): the versions are the host's own, but this session, and its window, hear of a commit a moment later. `HostSession::changedSince` names what the commits in between changed: those keys count as not known, so the two are joined, or the writer is asked. A commit of this
  device's own windows is known; **one that its service made (`m_ofService`: two changes brought together) is not**: a third change in just that moment pushed out the other device's. Only while the session is `Ready`: one that begins has no state of its own yet, and its window has read what the folder has (else `v0111q` and `v0114f` fail).
- **A base for the story files** (`story::mergeFiles`, `before`): what the file was goes into the outbox with the change (`was`, as for items and sections), and `Work::commonOf` finds it. Without one, a changed mark never got through, and the window sent it again every half second.
- Checks: `v0116w`, part `moment`: each moment is made on purpose, in the signal of the host's commit, not by luck.

## 0.116.0: the server is the main one of a project that was put on it (2027-01-01)
- **The writer's rule** (2027-01-01): a project that was put on the NAS has the NAS as its main server, as long as the writer does not decide otherwise. Another device only stands in, for a while or for a week, and the project goes back the moment the server can be reached. No votes about that: this is no sync for several authors.
- **Main server** (`Authority::mainServer`): a Quillbinder server (`PeerRecord::server`, `Service::isServer`) that is the *first* in the membership's order of hosts. Nothing new is stored: Put on the Server and Transfer Hosting on the server's page have set that place since 0.111.0. `ServiceControl::transferHosting` (a device's menu) sets it now, too, when the
  project has a main server or the target is a server; before, the server took the project back a minute after the writer had given it to another device.
- **Giving back** (`checkHandback`): the host gives the project to a main server as soon as that has everything (`HostingBackend::holdsAll`: complete, and the peer's `have` is the host's number) and nothing was committed for 3 s; a writer who never pauses is waited for 60 s at the most. `m_hostSince`: a device that has just begun to host counts from there.
  A try that was refused is repeated after 10 s, then 20, 40, 60. For a main device that is no server, the 60 s of before stay. `QB_TEST_HANDBACK_MS` holds it up in the suites.
- **The stand-in is gone without a word** (`checkTakeBack`): the host signs the hand-over to the main server *in advance*, one for each epoch, and sends it as the field `back` of AUTHORITY and HANDOVER_DONE. The server verifies it against its chain and keeps it in `authority.json` (`back`). When it has not heard the host for 2 minutes (`QB_TEST_ALONE_MS`), it appends this proof to the chain and hosts.
  For everybody else this is a hand-over like any other: programs of 0.111 to 0.115 verify it with the code they have. A failover with the server's own vote alone would not do: older devices refuse it when there are three members or more.
- **What the proof cannot know:** it names the number and the state at the time of signing. What the host wrote after that, and the server never got, is found by the versions when they meet (`Meeting`), as after any time without a connection: one side changed is taken over, both sides changed is a question. Nobody is asked while somebody writes in that document (up to 60 s).
- **Two with the same epoch** (the stand-in gives the project to a third device just when the server takes it): the order of the devices decides, as since 0.111.0, and the server is the first.
- **The list of devices at such a meeting** (`onAuthority`): a newer list is now also taken when a host in between signed it, from the last step on that both chains have; before, only the host of either chain. Else: the writer chooses another main device while the server is off, the host of that moment gives the hosting on, and the server, started without a
  connection, hosts by the older list; then both stayed hosts after they met, each by its own order. Two such hosts whose lists have the same number take the one of the two with the lower SHA-256. A former host's list is refused as before (AU-12).
- **Accepted:** a device that can reach the server and the stand-in, which cannot reach each other: after two minutes the server hosts, the others follow it, and the stand-in goes on by itself until it reaches the server.
- **A server that is about to end** (`Service::takeNoMore`, from `NasServer::shutDown`) says in `canHost` that it takes nothing: it hands its projects over, and the new host would give them back at once otherwise.
- **The server's own end** (`NasServer::handOn`): every device that could lead is asked, one after the other, each for a third of the 6 s (`handOverMs`) when another one is there. Before, only the first one was: a PC that sleeps looks connected for a while. Found by `v0112n`, part `ownkeys`, which switches the PC and the server off in the same moment.
- **Votes stay** for projects without a server, and for who stands in while the server is away.
- **Which device needs it:** giving back at once: the one that stands in. Taking over alone: both, the stand-in signs, the server uses it. An encrypted project: nothing moves before the server's locks are open.
- **Tried with the real programs of 0.115.0** (built from its tag): an old tablet beside a new PC and a new server (it follows the server that took over alone), an old PC (gives back after 60 s), an old server with new devices (gets the project back after 3 s). `verifyChain`, `onPrepare`, and `onCommit` are the same in 0.113.0 and 0.114.0 (read, not run).
- Checks: `ls6` (`testMainServer`: a week apart, a server that dies between writing and hosting, an answer that is lost, the third device, a wrong or an old proof), `v0116h`.

## 0.116.0: votes of old rounds no longer keep a host from handing over (2027-01-01)
- **What happened** (reported on Windows 0.115.0 with a server of 0.115.0; rebuilt with the real server program: the same window and text): a project with three members, the server away, the tablet off, the program open on the PC. The PC, a follower, began a round every 15 s, each with the
  next number, and wrote its vote for itself each time (`Election::beginRound`). Nobody was there to vote, so nothing came of it, but the votes stayed in `authority.json`, every one of them (now the last 16, as for the votes for others). Then the server was back, and its next orderly stop made the PC the host with the next number after the server's, far below
  those votes. `Handover::start` refused with "another epoch is under way" as long as there was a vote for a later epoch: for good, and nobody was told. The server got every change all the same.
- **Now** (`Election::voteStands`): a vote for the device itself does not count (its round is over when it hosts, and nobody else has those votes), one for another device counts for 20 s after it was given, or after the start. The votes themselves stay: no epoch gets two of this device.
  An elected host that turns up later has the higher number, and wins as before.
- `Handover::onCommit` ends a round that still runs. Else a vote that came late made this device the host once more, after it had given the project on.
- **No round without voters:** `Election::tick` begins one only when as many devices can be reached as votes are needed. Before, a server that was alone wrote to its drive every 15 s, all night.
- `checkHandback` tells when a hand-over cannot even start (`handoverFinished(false, why)`, at the most once a minute).
- **Which device needs it:** the one that hosts. An updated PC gives back to a server of 0.115.0; for the other direction (the server stops and hands over), the server needs it, too.
- **Way out in 0.115.0** (tried with the real server): close the program on the PC (*Close* in the window), wait, and open the project on the third device. It and the server elect the server about half a minute later. While the PC is away, the server's numbers grow by one each 15 s, so that the
  elected one is above the PC's old votes after some minutes, and then the fault is gone for that project.
- **The server's page** (`SetupPage`) looked at `clientSession()` only. That is the loopback session once the server goes on by itself (`Service::worksAlone`, now public), and it is always Ready: the page said "hosts it. The copy here is up to date." about 2 to 4 s
  after the host was gone. Now it says "cannot be reached now" until the host, or a new one, is there.
- Checks: `ls6` (`testVotesInVain`, and the single device that does not ask), `v0115h` part `votes` (with the page, and the server that hosts as soon as the tablet is on).

## 0.115.0: a login for the sync server, and no choice of its own for the official one (2026-12-31)
- **One server file for everyone** (`packaging/server/install-relay.sh`): iroh-relay knows no users, but its `access.shared_token` takes a list, and a device shows one of the tokens. So a login is a token that both sides work out from the user name and the
  password. No program of our own runs on the server, and the relay's wire is unchanged.
- **The key of a login:** PBKDF2-HMAC-SHA-256, 600000 rounds, 32 bytes, as 64 lowercase hexadecimal digits; the salt is the first 8 bytes of SHA-256("quillbinder-login-1:" + user name in lowercase). The script does it with `openssl enc -pbkdf2 -P` (the same with 3.0 and 3.5), the program
  with `QPasswordDigestor` (Qt Network, no new library): `collab::wanLoginKey`. It takes about a second on a PC, so it runs on a thread (`workOutLogin`). Both sides are held to one example (`v0115a`, `syncserver`). **Never change it:** every login of every server would stop working.
- **What is kept.** Server: `/etc/quillbinder-relay/users` ("name key", root only) and the keys in `relay.toml`. Device: the key in the key store, in the entry of the server's secret ("Live Sync server secret <host>"), so everything that reads the secret works unchanged; the name in `livesync/wanUsers` (host to name).
  No password anywhere. A stolen `users` file lets somebody into the server, as a stolen server code does; the password cannot be read from it, only guessed (hence at least 10 characters).
- **The server code** of a user is `qbserver1~host~pin~<login key>`, so 0.100 to 0.114 can use such a server, too. `qbserver1~host~pin~-` is an address line without a login: a server without a domain name needs it, because its own certificate is pinned. `applyServerCode` leaves the login alone then.
- **Invitations** carry the login key of the host as they carried the secret. A device that has a login of its own for that server keeps it (`joinWithCode`). Shutting out the host's user shuts out the devices that came by its invitations, too.
- **A user who is removed** is refused at the next connection. The server starts anew for each change, so everybody connects anew at once; links between devices that stand already are direct and are not the server's.
- `systemctl reset-failed` before each restart: systemd refuses the sixth start within ten seconds, and seven users in a row are quickly typed.
- **The official server** is an address like any other: the setting `livesync/wanOfficial` of 0.100 to 0.114 is read as `quillbinder.net` (`prefWanServer`) and taken out with the first address that is typed. The Legal Notice (`resources/legal/`) is gone from the program and from the download page.
- **The page's line:** NO_SECRET, DENIED, PIN, and CERT are answers of the server. `serverCheck` is "refused" then, and the line stays; before, the 20 seconds of 0.106.2 went on and said "does not answer".


## 0.115.0: a shared project may lie in the folder of a sync program
- **The writer's rule** (2026-12-31): compatible with OneDrive and the like "from the very beginning"; every function has to work there, shared or not. The program neither refuses nor sends the writer out of the folder.
- **Gone:** the refusal of `cleanup::whyNot` by the folder's name; the question before Share and Put on the Server (`syncedFolderFlow`); the window that warned of the place alone and the way out in it; the last sentence of `Service::tellStrangers`. What stays is the window about what another program did (`tellFolderTouched`).
- **Files of a cleanup that are back** (`cleanup::cameBack`): counted for the Overview by place and size, while the same file still lies aside. Nothing takes them away by itself: the writer may have put them there. The next cleanup offers them again, and `putBack` takes a file that is there already with the same bytes.
- **A file that lies only on the internet** cannot be read while the sync program is off. `whyNot` says so then, in place of "a backup may be needed".
- Checks: `v0114f`, part `cleaned` (both devices; the sync program brings the files back afterward, with an older text, and at once while the cleanup and its undo run). Not tried: OneDrive itself.

## 0.115.0: the hosting goes back to the server, and Quillbinder is closed without a question (2026-12-31)
- **What happened:** the PC hosted a project, the NAS server followed it, and a file in the PC's folder had changed from outside before the PC's first start of 0.114 (an older text, a copy made by a sync program). The host found that at its start, but with no `KnownFiles` list yet (`isNew()`) it
  only followed the folder and told nobody. Both had the same number and other files: every hand-over ended with "other state", each minute, for good. `lookAtFiles` (0.114) did not help: it looks for files that Live Sync never wrote *there*, and on the server nothing was strange.
- **Now** `ServiceHosting::lookAtFiles` calls `ClientSession::compareAll()`: first strange files here as before; when there are none, the state `Compare::Unlike` (saved, so that a restart goes on with it) and one full comparison with the host's list. A file whose versions are *equal* and whose
  content is not becomes a question (`found.other`, as at the first start with an older sharing). A version that is newer on the host is taken without one (`takeStrangers`, `there`), and keys (`keys/`) are never a question: the copy goes to `settings/conflicts`. The next try goes through.
- **Way out in 0.114.0** (tried with the real server): close the program on the host, wait a minute, open it again. The server takes over by the vote, and the PC compares as a copy. A server of 0.114 stays stuck with a PC of 0.115: the repair is in the device that follows.
- **Closing the program** (`MainWindow::liveSyncConfirmClose`, `collab/HandToServer.h`): when this program hosts, without "Keep hosting ..." and with no other window of it, everything of the window is saved and given to the service first, then each hosted project with a connected server (`PeerRecord::server`, may
  host, `copyComplete`) is handed over by the planned hand-over of `Handover.h`. The window closes then as that of a device that follows. A device that is no server is never chosen: a tablet is put away the next moment.
- **It is not tried for long:** 20 s in all, a new try every 2 s after one that was refused (the server has to compare first), given up at once when no server is connected any more. After 0.7 s a small window says what it waits for; *Cancel* there keeps the program open. When nothing came of it, the
  question of before comes, with the reason. Nothing can be lost in between: until this device has signed it hosts, `abort` brings it back, and from then on the proof is resent at the next start (0.99.0).
- **Not changed:** a program that is ended by the system (log out, SIGTERM) saves only, and the vote decides as before. A service process of its own ("Keep hosting ...") goes on hosting. Closing the project with the program left open goes on hosting, too.
- **The moments in which the question still came** (seen first in a run on a machine under load, repaired the same day): (1) the server has said that it hosts, and `Service::followNewHost` changes this device's sessions one turn of the event loop later. When the clock of `HandToServer` was due in the same
  round, it counted the project as handed over, and `isHosting()` was still true. (2) The hosting was on its way already (by itself after a minute, or from the server's page), and signed. (3) The server was connected again a moment ago, and had not said yet that its copy is complete. Now a project
  counts as handed over only when `isHosting()` is false, `projects()` names those in (1) and (2), too, and a server without a complete copy is waited for, 5 s at the most (a first copy may take long). What was written while the hosting moved gets up to 5 s to reach the new host.
- Checks: `v0114f`, part `unlike`; `v0115h`, parts `back`, `close`, `closekeys`, `closenow` (the three moments, each brought about on purpose).

## 0.115.0: other locks of the server need a yes (2026-12-31)
- **The hole:** while the vault is open, the server could seal its key to any device. `POST /locks` did so at once, and the page's password was all it asked for: with it somebody could let in a device of their own, tick it, and read everything.
- **The question** goes the way of the others (`ServerLocks.h`, *open* and *emergency*): kind `change`, `Purpose::Change`. It carries what the writer reads (`LockChange`: the locks, the devices that go on, `added`, `removed`) and a random secret that is encrypted to the keys of the devices
  that the locks allow now (`LockBox::messageForChange`). A yes is this secret, opened with such a key; the page's password does not help to find it. Every choice makes a new secret, so a yes cannot count for another one. Asked are the devices in the file of the locks (`locks.json`), not those of the form, and only
  while they are paired. One yes is enough; one no ends it.
- **Over without a yes:** time (`askMs`, ten minutes), a stop of the server, closed locks, a new choice, **Do Not Change the Locks**. Nothing is written before the yes. No question for the first locks and for the state *lost* (nothing is open then, and what is there is set aside: `Locks::setUpWith`). An emergency opening is not a yes: a change in that time asks once more. A device that was removed from the server while the question stood is taken out of the choice.
- **An older device program** does not know the kind and passes over it; the page says so by the version it sends (`knowsAsks`). An older server never asks a new device.
- **Nobody left:** `Locks::startOver` closes the vault and renames `data/encrypted` to `data/encrypted <day time>`, in one step. It needs no yes on purpose: it opens nothing, and the devices have their own copies. The projects are not in the list of the server any more; the devices take the server off their list
  (`removeDevice`) and pair again, because its second identity, which held the encrypted projects, is a new one.
- Checks: `v0115n`; with the server of 0.114.0, 18 of the part `yes` fail. By hand: devices of 0.114.0 with the new server (`v0112n`, `QB_TEST_DEVICE_PROGRAM`), new devices with the server of 0.114.0.

## 0.115.0: a copy without the owner's public keys (2026-12-31)
- **What happened:** a project of before 0.113 (no `keySet`) on a server; the locks named no device (0.112.0) when a tablet joined. Its copy has a marker that names the owner's two keys and the server's, and none of their public parts, which 0.112.1 writes into the marker only with the readers. After the tick
  the tablet could read, but not write (`livesync-replica.json could not be encrypted`), so not even its state; the server saw a copy that does not follow, ended it, and offered the project anew.
- **Now** the host sends its marker with `JOINED` (`KeyAccess::gift`, the field `marker`, only for such a project on a server), and the device takes it (`takeMarker`) when an owner's key is missing in its ring and the new marker names a key of its own. `Service::takeOwnersKeys` puts the public parts into the ring. Why not with the
  marker's own blob: a blob is stored encrypted, and that is what does not work yet. An older device passes over the field and goes the way of before; an older host does not send it.
- Checks: `v0115n`, part `keys` (3 fail without it).

## 0.115.0: a joined project that cannot be opened is left (2026-12-31)
- **What happened:** a copy could be left only in the window that had it open. One that does not open stayed in `registry.json`, and `fetchRemoteProjects` passes over what is there: never offered again.
- `Service::joinedTrouble()` lists the copies that are not hosted here and not left: *Gone* (no folder), *NoKey*, *Waiting* (`KeyAccess::waitsFor`), *Damaged* (the marker; the session could not begin, `Proj::problem`; or the program could not open it, `noteCannotOpen`, kept until the program ends). A passphrase that was not given,
  or a key store that does not answer, is no reason. The Join window shows them (`LiveSyncControl::cannotOpen`).
- `Service::stopSharing` leaves such a one as any other. New in it: what the outbox holds becomes drafts also when no session has it open, with the folder in the vault (else they would be written in plain text). A folder that is gone is not made again by reading its outbox (`stoppedOutboxOf`).
- `MainWindow::cannotOpen` is the one place for "it does not open" and names the way for a copy.
- Checks: `v0115j`.

## 0.115.0: two snapshots of the same moment (2026-12-31)
- **What happened** (`lsr`, seed 700044): two devices without a connection take a snapshot of the same document in the same hundredth of a second with the same text. The snapshot's file is byte for byte the same, so `Reconcile::oneFile` called it one snapshot, and of the two titles in `index.json` one stayed.
- **Now** `Work::ownTitle` compares the titles first; when they differ, the two go the way of two snapshots of the same second: one is moved on by a second.
- Checks: `v0111r`, and the seed in `lsprobe`.

## 0.114.0: another program writes into the folder of a shared project (2026-12-30)
- **What happened:** a sync program (OneDrive, Dropbox ...) put an older text into the folder of a copy. The window read it, showed it as the newest, and what was typed next was captured with the version of the newer text as its base:
  the host took it for the newest one, and the newer passage was gone on every device, without a question or a snapshot. On the host the same file was published as a change of its own at the next start. An older `.qbx` took titles, places, and new documents back.
- **The list** (`collab/KnownFiles.h`): what Live Sync itself put into the folder, path by path: the SHA-256 of what is there now, of what is on its way (noted before the file is written), and the last 150 before (8 bytes each). It lies outside of the project, beside
  `registry.json` (`files-<uuid>.json` and `.log`), because a sync program brings an older state of everything inside the folder, also of `livesync-replica.json`. A line is appended for each change; the whole list is written anew when the log is long.
- **Told apart** (`KnownFiles::look`, one scan with the cached checksums): *older* = a content that Live Sync had there before; *other* = one that it never wrote; *gone*; *aside* = sync copies (`text-LAPTOP.rtf`, `syncsafe::isCopyNameOf`) and files of documents that the
  index does not have; those are moved to `settings/conflicts`.
- **What the device's own program wrote is never moved** (found when the parts were put together): `look` asks `mine` before it moves an unknown file. `HostSession::compareAtStart` answers from the log of the commits, the open job, and `offline-base.json` (written while Live Sync was off).
  Without that a character sheet or a sticky note of that time went to `settings/conflicts`, because the ids of objects and of a tool's data are never in the binder: that rule is for a document's files and for questions alone now. Only a copy beside a file whose name the program gives itself
  (`text-LAPTOP.rtf`, `Novel-LAPTOP.qbx`) is moved without asking. A tool's data is never taken for such a copy (a tool names its files as it likes). A joined device has no log: after it moved something it compares with the host's list, and a file that it had only not noted any more (a power failure) comes back.
- **A copy** (`ClientSession::takeStrangers`): asks for the full list of the host once more (also from a host of 0.113). An older or missing file is fetched as any other. An unknown one is this device's version beside the host's (`VersionStore::setApart`: a run of its own),
  so the meeting makes a question of it (`Meeting.h`), and the host's version stands until it is answered, also when this device still has the lock from a moment before (`HostSession::writingHere`). Whatever the copy replaces and does not know is kept in `settings/conflicts` first, also when nobody opens the project.
- **A host** (`HostSession::compareAtStart`, `lookForStrangers`): older files get an empty version, so that every device that has the newer one brings it back; unknown ones a lone run. The count goes on by one without a log entry, and the connected devices get `GAP`, which makes them compare
  everything (0.113 knows it, too). When no other device has the newer text, the older one stays: the host has no copy of what a sync program wrote over. The project file is the exception, the host has its last bytes in memory (`keepProjectFile`, before every commit).
- **When it is looked for:** when a window opens the project, before it reads; at the start of a host; before a host's snapshot job and a backup's look for changes; and at the text, notes, or mind map that a window reads later: it tells the checksum at that moment (`W_READ`,
  `Follower::noteRead`, `Gate::tellRead`), and when that was a strange one, what is written on it counts as written without having read the newer text (`Window::strange`, the way of 0.111.0 for changes that a window had not seen).
  A window that has the text in memory already goes on, and its save puts the newest text back. Nothing looks at the files in between: a folder watcher would wake the drive for nothing.
  A copy that no window opens (the NAS server while a PC hosts) looks when it is to become the host and its files are not those of the host (`HostingBackend::lookAtFiles`, after "other state" in `Handover::tryPrepare`): before, one foreign file there
  ended every handover, and the server never hosted the project again. The next try, a minute later, goes through.
- **The first start of 0.114 with an older sharing:** there is no list, so nobody can say how old a file is. The copy compares everything once by content; a text whose version is the host's and whose content is not becomes a question. Nothing is said when all is the same.
- **A shared project whose folder was moved** (`ui/SharedFolder.h`): `elsewhere()` reads the uuid from `livesync-replica.json` or `livesync/state.json`. The list has the project at a place where there is no project file any more: *Go On Sharing From Here* changes `registry.json`, and
  `Service::windowAttach` starts the project from there. The old place still has one: this folder is a copy. The list does not know the uuid: said for a former copy only. After Leave (`stopped`) nothing is asked.
- **Known limits.** On the host an older text of a document that no other device has newer stays as it is; it was the same before. While a joined device takes a snapshot at the very moment in which the host finds a strange file, the device can be told that the host did not answer in time; the
  snapshot is there or can be taken again. `Service::notice` is shown by the NAS server's page only, a desktop shows nothing of it: the new notice has a way of its own (`folderTouched`, `takeFolderNote`).
- Checks: `v0114f`. Without `KnownFiles::look` 34 of its checks fail. With a server and devices as processes of their own, also of 0.113.0: `v0113n`, parts `syncednas` and `syncedhost`. Not tried: OneDrive itself, Windows' file locks while such a program uploads.

## 0.114.0: a full drive while a whole copy is taken in (2026-12-31)
- **What happened** (found by `lsr`, seed 240068; the fault is in 0.113.0, too): `ClientSession::placeFullSync` put the files in place, took over the host's `seq` and revisions, and only then wrote the list of the versions
  (`VersionStore::replaceAll`). With a full drive that write failed and the store went back to the versions of before, but the session already counted as the newest one: the next connection compared nothing, and the old versions were saved for good. The host
  then answered every request on such a file with `VERSION_CHANGED`, and after 40 tries `ClientSettle` made a recovery draft of it, together with the new document in the same request.
- It took a device that ended between the files and its state (then the plan of the next start is empty, and needs no room), a full drive at that start, and a change made then.
- **Now** the versions are written first, right after the files. When that fails, `seq`, the revisions, `KnownFiles::follow` and `m_compare` stay as they were (at least `Compare::Changed`), so the next connection compares again.
- **The open windows are told in any case** (`replicaReplaced`): when the state cannot be saved, at once, because the session goes on from the host's versions, and a window with the older text would have written it on top of the newer one;
  when the versions cannot be saved, with the next whole copy (`m_untold`), as its own plan is empty then.
- Checks: `ls4`, "a full drive while the copy is brought up as a whole" (4 fail without the repair), and the seed in `lsr`. With that seed the device was also ended at each of the changes 1 to 90 of the drive: 0 failures, before 6.

## 0.114.0: a lock that comes after the last window is closed (2026-12-31)
- **What happened** (found by `v0113n` on real Windows; older than 0.113): a host was away for more than `Service::Config::aloneMs` (3 s), the device went on by itself and asked for its locks again when the host was back, and the host answers that only after its
  grace of 5 s. When the project was closed on the device meanwhile, the grant came with no window that would give it up: "being edited on ..." for all others until that program ended. `Service::windowLeft()` saw what was held and what waited, but not a request
  that was on its way, a lock asked for again at the welcome, a document handed over later, or a grant whose answer was lost with the connection.
- **Now** `Proj::left` is kept, and `windowLeft()` looks again with every `lockGranted` and at `readyToUse`. `ClientSession::onJoined()` does not ask again for a lock that is given up already (`m_releasing`), unless the outbox needs it: the release went out
  before the grant came, and the device took a lock for its own that the host had freed. No change of the protocol; a host of 0.113 gets along with it.
- Checks: `ls10`, part `left`; `ls4`, "a lock is given up while the device greets a new host"; `v0113n`, part `syncedhost` (the PC is away for 4.5 s).

## 0.114.0: a folder that an earlier sharing left its marks in (2026-12-30)
- **What happened:** `livesync/authority.json` names the host by its device id, a hash of the key in the system's key store. A device that is set up anew has another id and no `registry.json`, so it took its own
  earlier self for another device, and `Service::shareProject` refused. The message told the writer to delete the folder. Setting everything up once more made it no better, and Save As took the folder along.
- **Now** `Service::earlierSharing(folder)` says who it was (the name out of `membership.json`), when it wrote last, whether that device has this one's name, whether it is paired with this one, and whether the file cannot be read because the
  project's key is locked. `shareProject` still refuses by itself; the two commands ask first (`livesync::earlierSharingFlow`), and `putEarlierSharingAside` moves the folder `livesync` as a whole to `livesync-local/earlier/<date and time>`
  (one rename: all of it or nothing; `livesync-local` is never sent, never in a backup, and never in a copy).
- **A paired host is never put aside:** two hosts in one folder would write over each other. The writer removes that device first if it does not exist any more.
- **What is not carried over,** on purpose: the devices' rights. They are in a file that everybody who reaches the folder can write, and the window for them opens by itself after sharing. The project's own sync server was in the
  registry that is gone.
- **Before,** a locked project let the sharing through without the check, because the file could not be read. It says now that the project has to be opened first.
- **Save As** (`scrivener::saveAsQuillbinder`, `copyAsQuillbinder`, `convertToScrivener`) leaves `livesync`, `livesync-local`, and `livesync-replica.json` behind. What was not sent yet is in the text's own files as well, so the new project has it.
- **The switches of Live Sync** are written into the program's settings file at once (`prefs()` in `ui/LiveSyncControl.cpp`), while the options window in "This project" works on a merged copy (`core/SettingsLayer.h`). OK wrote every
  program-only key of that copy back when it differed, so the older value won. `takeProjectValues()` takes only what the window itself changed since it was opened (or since Apply).
- Checks: `v0113n`, parts `leftlive`, `leftall`, `leftcopy`, `leftwho`, `leftwindow`, `leftswitches`. With a device or a server of 0.113: `QB_TEST_DEVICE_PROGRAM_TABLET` (its `qb_v0113n_tests`) and `QB_TEST_NAS_PROGRAM` (its `quillbinder-server`).

## 0.113.0: a key for every project (2026-12-29)
- **The writer's wish:** whoever has the key to one project must not be able to look into the others; the key goes to one more device by itself when a device with access allows it; each device has a key of its own;
  no general recovery key ("single point of failure"). How the keys work: the heads of `src/core/crypto/ProjectKeys.h` and `src/core/collab/KeyAccess.h`. The files of a project keep their format: the project's key takes the
  place of the writer's in `crypto::Recipients`, the project's recovery key that of the general one.
- **Who may let in** is a right of each device's access file: `Own` (a device of the owner), `LetsIn` (somebody else's, with permission), `Reader`, `Server`. Only the owner, others with
  permission given for each device (the writer's decision, 2026-12-29). Only `Own` may take access away. A server never lets in anybody.
- **`Reseal` does the work** after a new project key, on every device by itself; a file that a device wrote with the earlier key while it was away is encrypted anew at the next look.
- **Change Over...** (`ui/ChangeOver.cpp`): a copy of the folder aside, a backup that is opened again and compared, the sheet with two words typed back, new keys, every file encrypted anew and compared. The old writer's key signs the new keys
  (`projectkeys::createFrom`), and host and members look at that signature before they go by them. The list of the devices is taken when the button is pressed: what a
  device said of itself counts for 12 s (`kSaidMs`), and the copy and the backup of a large project take longer (`v0113s`, part "slow"). The project keeps its backup number, the copy that was put aside gets a new one (`Backup::claimId`).
  A copy on another device gets the marker a moment before its own project file: until that file has come with the new key, `ProjectKeys::open` lets
  the key from before pass, for this set and this one folder (`Record::before`, written by `acceptChangeOver` in the device's own data, never read from the
  project's folder: all old projects have the same old key). Check: v0113s, part "meanwhile", found by the Windows line.
- **Live Sync's own files** (`livesync/`, `livesync-local/`, `livesync-replica.json`) belong to one device, so the host's `Reseal` does not reach them. After a change of the key each device
  writes them again itself (`Service::renewLocalFiles`, started by `refreshKeys`, 40 ms at a time; at most 16 MB each). Without it a project that was changed over did not open after the next
  start of the program ("authority.json is damaged"): nobody unlocks the old key any more. When the program ends in the middle of it, the next start unlocks the old key once more with the passphrase
  that the device keeps (`crypto::unlockForKeyIds`). And an `authority.json` or `membership.json` that cannot be read is taken from its second place in the device's own data (`Authority::load`),
  except while the project's keys are locked (`Config::locked`). Check: v0113s, part "restarted"; found by hand with the packed program.
- **What the hosting's hand-over found** (older than 0.113, in all three programs): the counts of an encrypted project are written up to two seconds after a text. When the hosting was handed over in that time, they came into the project file
  after `Handover::enterPrepared` had named the state. The two devices had different files, `tryPrepare` said "other state" each time, and the project did not go back to the server until somebody wrote. Now the host writes and tells
  everything first (`HostSession::settle`), and from then on its backend writes nothing by itself (`HostBackend::hold`). Checks: `ls8` (held back counts), `v0113n` part `over`.
- **A document that is asked for in the moment between greeting the host and joining** was refused ("JOIN first"), and what was typed just then did not come into the text. It waits now (`ClientSession::lock`). Check: `ls4`.
- **Limits, known and not repaired:** a device that was taken off and can still write into the folder can put a file with an access of its own beside the others; it gets no new key by it, and the list of devices shows it. A folder that is put
  back as a whole to an older state is not noticed. Files that belong to one device alone (`settings/ui-*.json`, `settings/spare-copy*.qbx`) stay encrypted with the earlier key until they are written the next time. Taking a device off on the
  server's page ends what it does there, not its access to the project. Nothing can take back what a device has read already.
- **The released 0.112.0 beside it** (tried by hand with its AppImage, 2026-12-29). A folder of a project with keys of its own: "encrypted to keys whose secret part is not on this device", no file is
  changed (all compared), also with the writer's old keys imported; the old version that was put aside opens. It pairs with the 0.113.0 server, joins and writes in projects of before 0.113, and is refused a
  project with keys of its own (`UNSUPPORTED_VERSION`). When a project is changed over while it is connected, its copy stops, stays as it was, and is read-only. The host's sentence was lost: the host wrote it
  under `msg`, the client looked for `text`; now the host writes both, for 0.112, and the client reads `msg`.
- **An event loop in the middle of a link's work** (a crash, found by hand: 0.112.0 updated in place, paired with the server, its project changed over meanwhile). `pk::readyDeviceKey()` makes the device's key at the first
  need and waits for the system's key store, with an event loop. That ran inside `TlsLink::onReadyRead`; a second call out of the loop stood 20 s at the lock file of the first; the server's heartbeat ran out, and the
  link was freed while it was on the stack. Now: `net::Link::Busy` marks a link at work, and its `DeferredDelete` waits until that is done (Tls, Local, Mem); a second `readyDeviceKey()` in the same thread returns at
  once (`pk::deviceKeyBusy()`), and its callers try again 250 ms later (`KeyAccess::needNow`, `ask`; the server asks again by itself). Whoever adds a question or a wait to a handler of a link has the same case.
  Checks: `ls1` ("a link that the other end closes in the middle of its work"), `v0113k` part `waiting`.
- **The six digits and the place of the hosting.** The two devices compare them by way of the host. 60 s after the first device in the list was back the hosting went to it, and the conversation ended with the connections ("The connection
  ended before the digits were confirmed"). `KeyAccess::talksThrough` holds that back as long as the digits are valid (`PairingWindow::kWindowMs`, two minutes). Check: `v0113s` part `road`, with `QB_TEST_HANDBACK_MS`.
- **A device that waits** gets NEEDS_KEY once more when the project's keys change (`HostSession::tellNeeds`): what the six words open is another file after New Recovery Words..., and it kept the old one until it connected again.
  Check: `v0113s` part `words`.
  It goes only to those that have no access after the change, and a NEEDS_KEY counts only as the answer to the latest JOIN (`ClientSession::m_joinRe`). Before, a device that had just been let in could get one while its new JOIN was on the way:
  the session was ready, the mark `needsKey` stayed, and the project was read-only until the next connection (found by hand, with the six digits). Check: `ls4` ("let in while the host tells what is needed").
- **A copy opens before Live Sync has taken the access** (found by the Android line: 21 of 22 tries were refused within 1.8 s on an emulated tablet). When the new marker came, only `Service::refreshKeys` took this device's
  access, once, and what went wrong there was not tried again. Now `pk::open()` takes it from the folder itself (`takeChangeOver`: the key from before is in `livesync-local/key-before.json`, its secret part has to be here, and
  the project's file has to be signed with it), `refreshKeys` tries again every second for half a minute, and a copy puts the files with the keys in place first, then the marker, then the rest (`ClientSession::placeFiles`).
  Check: `v0113s` part `late`, with `QB_TEST_KEYS_LATE`.

## 0.112.0: no change of the encryption while a project is shared
- `ui::changeProjectEncryption` and the switch of File > Options > Encryption ask `MainWindow::liveSyncShared` (the registry, so also with Live Sync turned
  off). The service keeps its own list of the files' states and knows nothing of a conversion. The guard is in the window's layer, not in
  `crypto::encryptFolder`: nothing else in the program calls that on a shared folder. Check: `ls9`, part `switch`.

## 0.112.1: every allowed device with its own key (2026-12-29)
- **The writer's report:** the locks' page asked for *one* key, so a PC with that key had to be there after every start of the server, although a tablet was in the writer's hand. Wish: "any could unlock", "only an
  allowed device".
- **The lock box** (`LockBox::Allowed`): a list "allowed" with the name, the device id, the writer's and the recovery key's public part of every ticked device. The share of "devices" and the message of the
  Emergency Opening go to all of them. The hash of the list is among the sealed secrets: a list that was changed in the file opens nothing (`isListChanged`), so nobody with write access to the NAS adds a reader.
  A box without the list is one of 0.112.0 and goes on as it was. An entry without a device id (from 0.112.0) stands for any device with this key.
- **Reading.** The server is the host, so it writes the ticked keys into `encryption.json` itself: entries among "servers" with `"reader": true`, and `Reseal` adds them to every file. Older programs (0.112.0) know the
  list "servers" and encrypt to everything in it, so the programs needed no change. Beside them the server vouches for the project's own two public keys, which a device with another
  key does not have. A device is let into a project only when the resealing is through without a problem (`NasServer::letIntoProjects`).
- **Who is asked.** Only ticked devices get the question "open" and the second identity of the server. In an Emergency Opening a device that says "nokey" is asked again with the next allowed device's keys (`m_emergencyTry`), because
  0.112.0 knows one pair of keys per question.
- **A copy from before the tick.** A device that had joined with 0.112.0 and could not read the project is stuck (`STORAGE_FAILED`: its key ring lacks the project's own public keys, so it cannot seal what comes). The server sees
  that a device let in anew does not go on after three tries, takes it out (`Authority::takeOut`: the copy ends there with "no longer shared with this device"), and offers the project anew (`livesync/unread.json`).
- **Without a server.** `Service::keepOwnKey`: when the server's keys leave a project, a device that reads only by its tick keeps its own key in the marker, or it would lock itself out. This is code of the program; Windows and
  Android have it with their next version. Until then such a device cannot open its copy after the project has left the server; the other devices can.
- **Found with it:** `NasServer::keepPlaces` wrote only the addresses of the devices that had called since the start, so after two starts in a row nobody asked the others.
- **A device that is let go while it hosts** (found by a repetition, once in about 14 runs). When the server stops, it hands its projects to a device that is there, and gets them back a minute after its start (`kHandbackMs`). A device whose
  pairing was taken away in that minute never gave them back: it stayed the host for the others, the server's `setReaders` could not run, and what the others wrote still went to it. `NasServer::removeDevice` now waits (`m_leaving`, for the
  ordinary server kept in `livesync/leaving.json`) until the server hosts the project again, three minutes at most, and only when the server is the first in the order. `waitsForReaders` gives the page its sentence.
- **A hand-over that was aborted refused all later ones** (in the core since 0.103.0; it hid the fault above in most runs). `Handover::start` raises `AuthorityRecord::highest` to the number that it offers, and refused to start when
  `highest` was above the epoch. After an abort nobody has a proof for that number, so only votes count there now. The hosting that goes back by itself uses the same function: a device whose first try failed kept the project until it was
  switched off. Check: `ls6` (six checks fail without it). **Windows and Android have the fault until their next version.**
- **The list of readers has to be known before the first look at the projects** (found by many starts in a row, once in about 250, before 0.112.1 was released). `NasServer::start` calls `letIntoProjects`, and the
  list of the ticked devices came right after it (`Locks::tellVault`). When the server hosted a project at its start (after a power failure, or when no device was there to take it), it took every reader out of the
  marker and put them in again: two commits of the marker, and every file encrypted anew at each start. A device that opened its copy between the two found it encrypted without its key. Now nothing is changed before the list is
  there (`m_readersTold`). Check: `v0112n`, part `ownkeys`, "back after a power failure" (the server is killed, and no file may be written at its start; it fails in every run without the repair).
- Checked with the released 0.112.0 on every device (a build of its tag, `QB_TEST_DEVICE_PROGRAM`) against the new server: parts `ownkeys`, `road`, `from0112`. **Not checked:** a real tablet over a real VPN.

## 0.112.0: encrypted projects on a server (2026-12-27)
- **The idea.** A host has to read a project's files. The server has an OpenPGP key of its own, a third recipient beside the writer's key and the recovery key
  (`Recipients::servers`, `encryption.json`, "servers"). The two secrets the server needs (the passphrase of that key, and the device key of its second name, below) are in
  `encrypted/locks.json` (`nas-server/src/LockBox`), sealed with a random key K; K is sealed with a key made from one share of every lock (a logical "and"). No share is on
  the NAS: that of "devices" is an OpenPGP message to the writer's key, which a device opens and gives back; that of "file" is sealed with the content of the key file. K is there as an
  OpenPGP message to the writer's key and the recovery key, too: the Emergency Opening. Other locks mean a new K and new shares around the same two secrets, so no project is encrypted anew. A
  third kind, the token, is described below.
- **Two names.** The server's ordinary name and key lie in `data/keys` as a plain file: whoever copies the disk can pass for it. So the encrypted projects are hosted by a
  second `NasServer` with an identity of its own, a port of its own (50577), and folders of its own (`encrypted/`). It exists only while
  the locks are open. Devices trust it because the ordinary name told them of it over a pairing that exists (`VaultPeer`; `PeerRecord::vaultOf`), and lists show the two as one device
  except where the access to an encrypted project is given.
- **The way of the question** (`core/collab/ServerLocks`, `ServiceVault.cpp`): the server asks in PROJECT_LIST, beside the question which projects a device has for it, and the device answers beside its list;
  versions of before 0.112.0 pass over both. A device gives the share of "open" by itself only when the link runs over a network card or Wi-Fi of its own into that card's network (`isAtHome`: no VPN) and
  its key needs no passphrase; otherwise `LiveSyncUi` shows a window. An Emergency Opening is always asked. The message names the server that may have the share, so another server's question gets nothing.
- **The device has to be there.** Live Sync starts only when it is used (0.103.0, item 212), so a program with any other project open never heard the server (found by the Android line, its case A-L02).
  `ServiceControl::startIfEnabled` wakes by itself after 2 s when `peers.json` has a server's other name (`PeerRecord::vaultOf`). A device that has not met the server with open locks yet has none: the server's page says "press Start Now".
- **Where a server is.** `PeerRecord::address`, `port` (peers.json): where a server answered last, never an address of the internet connection. `Service::start()` learns it from there, so that a
  device that was started again calls its server in a network that does not carry discovery, too (another VLAN, some routers). An encrypted project's registry entry names the server's second
  identity alone (from the Windows line; v0112n, part `found`).
- **Names.** An encrypted project's file is "project.qbx" (0.109.0), so every one was called "project" on the other devices; `Service::shareProject` and `openProject` take the folder's name then (`titleOf`).
- **Putting it there** (`PutOnServer`, step `Encrypting`): the host adds the server's key to `encryption.json` first, then `Reseal` goes through all files in pieces and adds the recipient to
  each (`HostSession::replaceSealed`: the bytes change, the content and its version do not), then the access and the hosting go over. Files that are written meanwhile get
  the third key anyway. A device without the capability `kCapServerKeys` is not let into such a project (it would write files that the server cannot read) and is told to update.
- **The window does not wait for it.** Whoever decrypts a large file takes the device's key ring as a `SharedRing` (`ProjectCrypto.h`) and lets others have it every 25 ms,
  between two pieces of the text (`KeyRing::decryptTo`, `between`): with the plain lock a save stood still for 20 s beside a file of 500 MB. `Reseal` also reads the checksums of both files in its
  own thread and hands them over (`Resealed::known`), and the new file is moved, not copied: 10 s less in the window's thread. `Resealed::read` is what the old file looked like when it was read: one that
  another program has written since is passed over and looked at again. Whether a file is encrypted is asked of the bytes that were read; one that cannot be read ends the run with an error,
  and one that is damaged, also in its first bytes (`vault::hasDamagedStart`), stays as it is: the others go on, and `Sealing::problem` names it at the end.
- **Closing** (key file gone for ten minutes, or the server stops): the hosting goes to a device that is there, the service ends, the keys are wiped. `m_server` goes on.
- **In between.** On a NAS there is no private folder in the memory (`XDG_RUNTIME_DIR` is on the disk there). `crypto/Veil` encrypts what must lie on a disk for a while with a key that exists in the
  process alone: the parts of a transfer (`Blobs`) and the ZIP file an encrypted backup is made of. The compose text's `ulimits: memlock` lets the server lock its memory
  (`Locks::keepMemory`: from the start when there are locks, before the first secret when they are set up; the log says whether it may; `packaging/check-image.sh` looks at `VmLck`).
- **The token** (`nas-server/src/Token`, the board's program `nas-server/token/quillbinder-token/quillbinder-token.ino`; since 2026-12-28). An ESP32-C3 with a secret number s on Curve25519 and S = s·G.
  Making a lock: a random c; the server keeps C = c·G and forgets c; the share is sealed with K = c·S. Asking: a random r, X = r·C goes to the token, Y = s·X comes back, K = r⁻¹·Y (`crypto_x25519_inverse`). So the
  token never sees K, and what goes over the network is new every time. Pairing (the button BOOT, two minutes, the first server counts; two tokens that answer: none is taken) gives both a common key; every packet is signed with it
  (HMAC-SHA256), and the token says nothing at all to anybody else. UDP, no TLS: the token listens on 50579, the server's answers come to 50578; the last address first, then a broadcast on every network card, and an
  address can be typed. Asked every minute, gone for ten: as with the key file. Several tokens: the share is sealed once for each. The common key lies in `locks.json`, so a copy of the NAS **in** the home
  network could ask the token; that is in the manual. **Boards:** every second try for the Wi-Fi is made with 8.5 dBm, because many "Super Mini" boards cannot connect with full power (their antenna). The program
  needs only what the board package brings (libsodium is in it: 3.3.13 and 4.0.0 seen).
- **The token's setup page** (in the same sketch). Without a stored Wi-Fi it looks which ones there are, then opens its own (`WIFI_AUTH_WPA2_WPA3_PSK`, so that a phone that can do WPA3 cannot be read along by
  somebody who knows the password, which stands in the source) on the channel of the strongest one, because the chip has one radio: when the home Wi-Fi has another channel, the token's own moves there and the phone
  can lose it for a moment; the page and the light say so. The new Wi-Fi is stored only after it has worked; until then the memory keeps the old one. Then 30 s for the page, and a restart without web server, name
  server, or access point: nothing is open in daily use. The button for 5 s sets the flag `setup` and restarts (ten minutes without use: back to the old Wi-Fi). The loop's watchdog (5 s) runs only in daily use,
  since the board's `WebServer` waits up to 5 s for a browser. Names of Wi-Fis are foreign text: they go through `shown()`.
- **The key file** (`nas-server/src/KeyPlace`): `smbclient` as a process with the password in its environment, or plain HTTP; only addresses of the home network, 4 KiB at most.
- **Found with it, in 0.111.0 as released:** `BlobStore::readHostsFile`. A device that had been away compares the host's project file with its own; the file comes sealed from the host and was parsed
  as it was. So in an encrypted project two devices that had both been changed never came together ("the project file of the host cannot be read"). Check: `v0112n`, part `apart` (fails
  without it), and `apart0` with a project that is not encrypted.
- **Where a device is now.** The encrypted projects' part of the server has no discovery of its own; `NasServer::takeDevicesOf` tells it (`setPeerAddress`). `Service::connectClient` passed over that when an
  address of before was in the registry, and knocked there for ever (a device with a new address or port, found by `v0112t`: four of twelve runs). Now it is one of the addresses, and each is there once.
- A server that is stopped a moment after it was given a project hands it back: presence goes out as soon as a link is ready, not only with the next tick.
- Checks: `v0112n`, `v0112t` (see `test-suites.md`). **Not checked:** a router's own SMB server, a real NAS, a home network with several subnets, a real ESP32 board and its Wi-Fi.

## 0.111.0: every way a project comes into a window (2026-12-27)
- `LiveSyncUi::setProject()` was reached only from `MainWindow::openProject()` (and once from `liveSyncInstallUi()`, for a project that is there before the window's Live Sync parts).
  File > New Project, the welcome project, File > Import > Scrivener Project and Save As call `adoptProject()` alone, so the menu knew no project: Share This Project... and Put on
  the Server... stayed off, and the project's own fonts and its open questions (`ProjectFonts`, `ProjectQuestions`) were not there after a Save As. `liveSyncAdopted()` and
  `projectfonts::addAll()` are part of `adoptProject()` now. **A new way into a window goes through `adoptProject()`, and nothing that a project needs belongs in `openProject()` alone.**
- `LiveSyncUi::refreshMenu()` asks for `scrivenerPath` too: what the window has of a project in Scrivener's format is the working copy, and sharing that would leave the .scriv
  behind. The program's start with a .scriv had both commands on.
- Checks: `ls7`, `testEveryWay` (each way; 8 of its checks were seen to fail without the repair); `ls5`, part `newproject` (the welcome project is made, shared with the real service, and joined).

## 0.111.0: paired again after Remove on one device only (2026-12-27)
- **Remove** takes the pairing away on one side; the other device is not told. When the one that forgot the other dials for a new pairing, the side that dials is still in the list
  there (`Trust::Paired`) or in the signed list of a shared project (`Trust::Member`). So it got a connection as that device, no `PAIR_COMMIT` came, and the listener closed the
  silent link after 10 s ("LINK": "the connection broke"). Dialed the other way round it worked, but not when the joined device had removed the host (the host is a member of the project there).
- `Service::memberTrust` sets `pairsAgain` now, which the translation server has had since 0.110.0, and `TlsLink` lets it count for `Member` too. A pairing is only asked for with
  `asksPairing`, and only while the pairing window is open; the six digits are compared as always, and `PeerStore::add` puts the new keys in the place of the old ones.
- Checks: `ls10`, part `pairagain` (removed by either side, by both or by nobody, dialed from either side, with and without a shared project: 16 cases, 10 of them seen to fail without the
  repair; the closed window), and `v0111n` (the device removed the NAS server, the server still lists the device).

## 0.111.0: a drive that was put back as a whole (2026-12-27)
- When a device's whole drive is put back (a system image), its count goes back with it, and the other side notices it: it knows a higher count of that device than
  the device has itself (`Meeting::begin`, `HostSession::inDoubt`). Versions say nothing then, so everything that differs was made a question. But the
  device stayed in doubt after that, took each answer of the host as different again and sent the same questions anew, without end (`lsr`, seed 10057: 628 requests in 30 s,
  each with four new questions).
- Now each doubt has a beginning: `ReconcileInput::doubtSince` and `changedHere` hold this device's count when it was found. A key whose version on the host has a
  higher one was put together since then, and its versions count again (`Work::putTogetherSince`, `changed`, `doubted`). `state.json` keeps `"doubtSince"` beside
  `"doubt"`.
- With it: a **host** that was put back and written in afterwards. The other device's version was `Newer` by its numbers and replaced the new text without a question;
  the later clock makes it `Apart` now (`Work::way`). And a deletion whose version would have stayed the same made the host refuse the whole request.
- A brake for faults of this kind that nobody has found yet: after `Meeting.cpp`'s `kMostRounds` (10) plans in a row that send something while nothing changes here,
  the next one waits a minute. With the repair switched off the same run made about 150 questions, not thousands.
- **Known limit:** a device is only noticed as put back while it counts less than the one it meets knows of it. One that has saved as many changes again as it had lost, before
  it meets a device that knows more, looks like one that was never put back: the same numbers then stand for two contents, and one of them can go without a question. `v0111r`
  leaves such changes out on purpose (`known()`; 10,000 runs with drives that are put back without a failure). The manual says that such a computer should meet another device before much is written on it. The cure would be a
  mark on the drive that an image cannot bring back, and there is none.
- Checks: `v0111r` ("a drive is put back", "the drive of the host is put back", and the random part "many, with drives that are put back"; by hand `--runs N --images`), `lsr`.

## 0.111.0: a lock that waits for another document (2026-12-27)
- A change that is set aside (`ClientSettle.cpp`) can hold several documents. When another device writes in one of them, all of it waits up to `kYieldMs` (60 s), and a lock
  for one of the others got neither yes nor no; the editor lets the typed keys go after 12 s. The answer is no at once now, with the name of the device that writes
  (`ClientSession::m_asideFor`). Found by `lsr`, seed 10198, right after a host's drive had room again.
- The same after an answer to a question (seed 11043): the text cannot be typed in before the answer is with the host, and the network had fallen silent just then. A
  lock that waits here counts like one that was asked for now, so the silence is noticed after 7 s, not 15 (`ClientSession::tick`).

## 0.111.0: two devices that wait for each other (2026-12-27)
- Two devices came back at the same time. Each had a document open (it holds the lock during the meeting) and had renamed the document that was open on the other one. A
  title needed the document's lock (`resourcesOfOp`), so the host refused both requests with LOCK_HELD for ever, and both devices worked by themselves
  from then on (`lsr`, seed 11042: 378 refusals each in 20 minutes; in the builds of 0.111 only).
- The host takes the fields of an item without its lock now when the request brings versions (`HostSession::onCommit`, `onlyFields`): they were compared, and
  the text is not touched. A document that gives way (`ReconcileInput::yield`) makes a question of its texts only; its title and its place have versions of
  their own (`Work::way`).
- What stays: when somebody has a document open there for more than a minute, a text that was changed only here becomes a question as well, because what is typed
  there goes on from the older text.

## 0.111.0: nobody hosts for good, 3 (2026-12-26)
- A copy that goes on by itself writes `livesync/state.json` as it begins (`writeHostState`), but `"solo"` came into it only with its first change. When the
  device was ended before that, it did not know after its next start which state of the host's it goes on from (`Proj::based`, `baseSeq` 0). Needed once: the host had
  signed a hand-over to this device and the connection broke before it arrived. The device refused the proof with BEHIND, the old host may not host
  any more, and every device worked by itself from then on. `writeHostState` writes `"solo"` at once now.
- Found by one of 40 random runs with five devices and 100 steps (`lsr`, seed 9029, in `kKnown`); `v1101l`, part `missed`, reads the file.
- With it: the locks held before a break are asked for again in requests of at most `proto::kMaxLocksPerRequest` (64) each. They were in one request, which a host
  that had lost its list (a new start within a few seconds) refused when there were more (`ls4`, 197 locks).

## 0.111.0: a device that missed much (2026-12-26)
- `FrameReader` closed a link after 200 control messages in one second (`RATE_LIMIT`). A device that comes back asks for every change it missed
  (`RESYNC`), and the host sends them at once: with 450 missed changes the link was closed three times on the way, with 2500 the device did not come to the
  end (every new connection began where the last one was cut). In 0.110 as well. Found by a check of `v1101l` (part `way`) that failed
  once on GitHub's machines: there it was the window's link.
- Now: `kMaxControlPerSecond` is 5000, as for the messages of files; a device that missed more than `kReplayMost` (500) changes gets GAP and compares its
  copy with the host's list of files, which was there before for 10,000 (`HostSession::onResync`).
- A window and its service, and a device and its own host, are one program: their links have no limit (`Link::setOwnProgram`). A window whose link was closed
  this way said "The connection to the Live Sync service was lost" and could only be read until it was opened again.
- Checks: `v1101l`, part `missed` (400 and 600 changes missed, 400 made on the way, 300 documents asked for without a pause), `ls1`. The random test makes
  few changes, so every run with an odd seed compares the files after 1 to 3 missed changes (`--replay`, `Service::Config::replayMost`).
- With it: a change that another device's writing had held up (`ClientSettle::asideResult`) told nobody that the host's drive is full, so a lock that waited for
  it got no answer, and the device did not go on alone (`hostCannotSave`; `lsr`, a run in `kKnown`). And two devices that write in the same document
  without a pause for more than a minute after they met: the question came only when one of them paused; a document in `yield` gives way now also when it is in
  `writing` (`Reconcile.cpp`, `v0111r`; found while Windows was made).

## 0.111.0: an id read after it was freed (2026-12-26, found while Windows was made)
- `Service::onWindowFrame` gave `finishSubmit` a reference to the key of the window's `submits`; `finishSubmit` erases that entry and then answers
  with the id (SUBMITTED, "re"). When the freed memory was in use again, the window did not know the answer (`ServiceClient::onSubmitted`) and sent
  none of its later changes until it was closed. In 0.110 as well. `finishSubmit` takes the id by value now.
- It showed with a Windows program under Wine as the second device, and on Linux with `MALLOC_PERTURB_=85` (glibc writes over freed memory):
  `lsr` had 9 failures in its first run, `v0111q` stood still in its part "devices". `tools/run-all-tests.sh`, `tools/run-crashsafe.sh` and
  `lsr` itself set the variable from now on, so every suite looks for this kind of fault.
- A build with the compiler's address checks finds the line at once: `-DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-sanitize=vptr -g1"`,
  the same for C and as linker flags, `ASAN_OPTIONS=detect_leaks=0`.

## 0.111.0: a connection that falls silent (2026-12-26, found while Android was made)

- Fault (all systems, 0.110 too): the main connection between a device and its host ended only when the socket ended. A device that sleeps,
  a Wi-Fi that goes away without a word, or a tablet whose program Android has put away as the host close nothing; the device took itself
  for connected (seen for 70 s with a relay that stopped passing bytes; TCP itself gives up after about 15 minutes), did not go on alone,
  and a document's lock got no answer. The tests cut the network with `ls-block.txt`, which closes the connections.
- Now both ends send HB every 3 s (`HostSession::hearPeers`, `ClientSession::tick`), and `SilenceWatch` (`Locks.h`) says when the other end was
  not heard for 15 s (any frame counts, parts of files too), or for 7 s while the answer to a lock request is due (the editor holds typed
  keys for 12 s). The end that notices it closes the connection; the client goes through `detach()`, so that the locks it asked for and the
  outbox are carried over. `Service::lookWhoIsAlone` counts from the last frame then, so the device goes on alone at once.
- After a time in which this device itself did not look (asleep, busy with a large save) the other end has 5 s to be heard.
- Checks: `ls4` ("a connection that falls silent"), `v0111q` ("the network between them falls silent", real TLS through a relay). `ls4`'s old
  cases with a device that sends nothing for 30 s were changed: such a device is not connected any more.
- The random test has a rule for it: **T**, a writer who types is answered within 12 s (the editor lets the keys go after that). It found, on
  the same day, without any silent connection:
  - **A host with a full drive.** A lock was held back while a change of this device to the same document was on its way, so a new document on
    another device never took a letter. Now only a change that the open window has not read holds a lock back (`Config::notRead`,
    `Service::notReadHere`), and a lock that waits for such a change is refused with a reason when the host cannot save (`hostCannotSave`).
    After three refusals in a row (`hostFull()`, about 15 s) the device goes on alone (`goAlone`); the meeting is tried again every 5 s.
  - **A host that was killed during a snapshot** gave the document's text a new version at its next start, because its list of files was already
    that of the changed folder. Another device's change to the text then became a question. `job-pending.json` says now what the document's
    files were (`was`), and a job whose commit is in the log is not published again.
- When the last window of a project closes, the locks of its documents that are held or waited for are given back (`Service::windowLeft`).
- Seven more faults that wide random runs and the suites found on the same day, each with a run in `kKnown` or a check:
  - **Nobody hosts for good, 1**: the old host was killed just after it had signed the hand-over, and the target had gone on by itself meanwhile and
    refused the proof with BEHIND. A target that went on from exactly the proof's state takes it (`HostingBackend::wentOnFrom`; `ls6`).
  - **Nobody hosts for good, 2**: a device was given the hosting and could not begin with it (its lock file named nobody after a power cut, or its drive was
    full). Its copy went on, and nothing tried it again. `startAgain` and `goAlone` see now that the signed list names this device (`Authority::isHost`).
    A device that is reached and answers UNKNOWN_PROJECT is as good as none: this one goes on by itself after `aloneMs`.
  - **The version just chosen was written over**: a question was answered while the host was silent, so the answer waited in the outbox, and the window went on
    in the text from before it. `Service::answerQuestion` puts the answer on the windows' `unread` list now: what is typed on the old text is
    a second version and becomes a question of its own.
  - **A document without an answer when the device comes home**: `detach()` forgot the locks that were granted while the copy was still behind (`m_grants`), and never
    took an answered request out of `m_lockReqs`, so that after each connection every document was asked for again (`v1101l`, part `way`).
  - Locks that wait are asked for one by one: the host grants all of a request or none, and names one of them only.
  - A window that opens does not count a change as "not read" that its own host has committed already (`HostSession::hasCommitted`).
  - `VERSION_CHANGED` while the copy is behind the host is no failed try (`ClientSettle`): with a full drive of its own a device made recovery drafts for nothing.
- Known and left as it is, no text is lost in any of them: the writer is asked once more than needed when (a) a document is deleted for good on one device,
  changed on a second and written in on a third while all three are apart; (b) a device is killed while it takes a change over, starts again
  without the host and is written in, in that very document; (c) a folder was put back from an old copy and another device was killed or had a full drive.
- Known as well: two devices that are apart take a snapshot of the same text in the same second. One snapshot is left after the meeting, with one of the two
  titles (`lsr --seed 3200 --steps 80 --devices 2`).

## 0.111.0: Quillbinder Server, a device without a window (`nas-server/`)

- **What it is**: `Service` of `qbcore` in a program without a window, in a Docker container on a NAS. For the other devices it is a member like
  any, first in the order of hosts; `Service::Config::server` makes it tell so (`"server"` in the pairing and in the list of projects;
  `PeerRecord::server`, kept in `peers.json`). Nothing in the authority, the sessions or the backups is special for it.
- **Parts** (`nas-server/src`): `NasServer` (what a person does on a device it does by itself: takes the projects it is offered, lets every
  paired device into the projects it hosts, leaves a project whose host gives it no access any more), `SetupPage` (the page and
  everything that guards it), `HttpServer` (as little of HTTP/1.1 as the page needs), `PagePassword`, `KeyFile` (a `KeyStore` in one file, 0600),
  `main` (the environment variables, the signals). On the writer's device: `PutOnServer` (qbcore, no window), `PutOnServerDialog`,
  `LiveSyncControl::servers/putOnServer`.
- **Put on the Server**: share the project, give the server the role Editor and the first place, call it (`fetchRemoteProjects`: the server answers
  the question and then asks back what it was given: signal `projectListAsked`, the port in the question's `"port"`), wait until it says that
  its copy is complete (`"complete"` in the presence, `Service::copyComplete`), `transferHosting`. A hand-over that did not come about is tried
  again. When the window is closed or the server does not answer, nothing is undone: the project stays shared and the server takes it later.
- **Stop** (SIGTERM, `docker stop`): the page closes, every project whose copy is complete on a connected device is handed over (6 s at most), then
  the service stops. Without a device the server leads on at its next start. Measured: 0.1 to 0.8 s.
- **Locks in a container**: `QLockFile` names the process and the host. Every start of a container has the same process id, so a lock left by a
  kill -9 looks held by the new server itself; a container that was made anew has another host name, so its lock would never be given
  back. The server therefore holds one `flock` on `<data>/server.lock` (the system gives it back) and then removes what is left in its own folder.
- **The key** (`<data>/keys/device.key`) is a file for the server's user alone, because nobody is there to type a password after a power cut. When
  it is gone while the device's certificate is still there, the server does not start instead of taking a new key silently.
- **The page's guards**: only addresses of a private network; `Host` has to be an address, a name without a dot or one of a home network (DNS
  rebinding); a password (PBKDF2; five wrong ones of one address, forty in all, then a wait); a session cookie (HttpOnly, SameSite=Strict); a
  token in every form, and `Origin` equal to `Host`. `Referrer-Policy` has to be `same-origin`: with `no-referrer` browsers send `Origin: null` for
  the page's own forms. The digits are answered with the digits that were shown, so a late click never answers for another device.
- **Not possible**: an encrypted project (the host reads the files; the list of projects marks it with `"enc"`, and the page names it).
- **The image** (`nas-server/packaging/build-image.sh <release build> <folder>`): Ubuntu 24.04, its packages, the server with its parts of Qt. The
  start script takes the user from PUID and PGID or, when they are empty, from the owner of the data folder; it changes owners only in empty
  folders and in the server's own. `QUILLBINDER_CONTAINER=1`: without the two folders mounted the server does not start, because everything
  would be gone with the next update of the container.
- **How the image reaches the NAS**: the compose texts name `ghcr.io/shelin-boop/quillbinder-server:<first two numbers of the version>` (`build-image.sh` writes
  the number), and Docker fetches it when the project is deployed. `release.yml`'s job `nas-registry` puts it there after the release is published
  (`publish-image.sh`: the names `0.111.0`, `0.111`, and `latest`), with the workflow's own token. The first two numbers, so that a server gets corrections but never a version its
  devices do not have. **Once, after the first release with it**: GitHub makes a new package private, and only its owner can make it public (profile > Packages >
  quillbinder-server > Package settings > Change visibility); the job warns as long as it is not (GitHub's documentation, read on 2026-12-27). The image is on the
  release as a file, too, with the same names inside: imported by hand it is found by the same compose text.
- **Leaving**: a host that took the server's access away answers NO_ACCESS. After 10 s of that the server leaves the project (`stopSharing`; the copy
  stays). It must not wait longer: without a word from a host for 30 s (`kFailoverMs`) the server, first in its old list, begins an election.
- **The limit on new connections** (`TlsServer::take`; check: `v0111n`, the part `many`): ten a minute from one address, and refused ones counted.
  Every project has a link of its own, so with 14 projects not one came in, for good. Now an attempt that this limit refuses does not
  count, nor one of a link that got Ready as Paired or Member. A server holds up to 512 links, 16 of them not ready (`setLimits`).
- **Two more faults of the core found with it** (checks in `v0111n`, the part `full`): `BlobHub::handleData` did not see that a small piece was not
  written (it lay in the file's buffer), so a full disk came out only at the end as "not whole"; and `ClientSession` counted the host's
  BLOB_MISSING, which follows from that, as a fault of the content and gave the change up after three tries (a recovery draft).
## 0.111.0: the fonts of a project travel with it

- **The files.** `fonts/<first 32 hex digits of the content's SHA-256>.<ttf|otf|ttc|otc>`, class `PathKind::Font`, resource `font:<hash>`,
  written by editors, replicated, in every backup, sealed in an encrypted project. The name is the content: two devices that add the
  same font write the same file, and the host skips a put of a file it has. `settings/fonts.json` (`{"v":1,"removed":[names]}`, class
  Settings) holds the fonts a writer took out, so that no device adds them again.
- **Untrusted input.** A font from another device is parsed by `core/FontFile` first (own reader, every offset checked: header, table directory,
  no table outside the file, `head`/`maxp`/`name`/`OS/2`, at most 64 MiB and 64 faces), on the host at the commit (`BAD_OP`) and again on
  every device before Qt sees it; name and content must agree. Qt (FreeType) opens it only in a program with a window, from the bytes that
  were checked, never from the file (`text/ProjectFontFiles`). A host without a window stores fonts and never opens them.
- **Older devices** know no such path. They are not let in (protocol 3, 0.111.0), so nothing has to be left out for them. Fonts are no part
  of the hash the election compares: a font is nothing that was written.
- **Which fonts** (`core/FontUse`, no window needed): the names in the texts, notes, styles, comments, objects, mind maps, and the project's
  settings, read in a thread of the lowest priority 2.5 s after opening, 3 s after an own save, 20 s after another device's; only files
  that changed are read again. An encrypted project is read in the window's thread, 6 ms at a time and only while nobody types: its key
  may have to be asked for. `ui/ProjectFonts` compares that with the fonts here and in the folder, asks (`barFonts`; the answer
  is `livesync/fonts/<uuid>` in the device's settings), and hands the files over one by one, in a pause of the typing.
- **`safesave::writeFile` outside a save waits for the next save:** the follower's capture is handed on at the end of a batch. A part that writes
  one file by itself calls `follower()->capture().flush()` (`ProjectFonts::handOver`).
- **Never sent:** OS/2 `fsType` bit 1 (one such face is enough to keep the family back), fonts without an sfnt file, files over
  64 MiB. A family that is in the project in another version is not added beside it.
- **For Windows and Android:** `fontfaces::filesOf` finds the files of a family through Qt's FreeType list. Where Qt uses another font list it
  returns nothing: received fonts work, but none is sent until the system's own way is built in (DirectWrite; `/system/fonts` needs no
  sending). `separate()` does nothing there either. The rest is plain Qt.
## 0.111.0: writing without a connection, and the meeting (2026-12-26)

Until 0.110 a device that did not reach the host could only read, and after a split all changes of one side became drafts. Now every device
that may write always writes, and two copies are put together when they meet. Protocol version 3 (`proto/Messages.h`): devices of 0.110 are
refused with the message for another version. The parts, each explained in the head of its header:

- **`Versions`**: every file (`f:<path>`) and every part of the project file (`i:<id>` an item's fields, `p:<id>` its place, `s:<name>` a section) has a version
  vector: one counter for each device (and run: a new one after a folder was set back) that changed it. It alone says what is newer; revisions
  (the host's commit numbers) still say which state of the host a change was made from. Kept in `state.json` and in the replica's state, sent with the manifest and
  with every commit. A deleted item keeps a version that holds what its writer knew, so a deletion never beats a change it did not know.
- **A solo session** (`Service::goAlone`, `HostSession::Options::solo`): after `Config::aloneMs` (3 s) without the host a device goes on with a `HostSession` of
  its own on its copy. The windows notice no difference: every save is a commit there. It is no host for the authority: no new epoch, nobody
  joins it. It makes the hourly backup of its copy. `mayGoAlone`: an editor whose copy has versions, that is, a copy from 0.110 has to meet
  its host once before; the bar says so (`ProjectStatus::onlyReadsAway`).
- **`Meeting`** (a second `ClientSession`, `Proj::meet`, beside the solo session): when the host is back, `Reconcile` (a pure function) compares both
  states key by key. What is newer here goes to the host as commits that name the versions they were made from (compare and swap: the host takes
  them only if its versions are still those); what both changed becomes a question; then the host's files are fetched, and the copy becomes the host's
  state in one step. The writer goes on meanwhile. An interruption loses nothing: the next meeting compares anew.
- **`ClientSettle`**: a change that a connected host refuses (`BASE_MISMATCH`, a lock taken over) is set aside in the outbox and goes the same way. Before, it
  became a draft. A document that somebody holds is waited for up to 60 s (`kYieldMs`), then the host's version stands and a question arises.
- **`Questions`** (`conflicts/<id>.json` and `.dat` in the project): the version that does not stand, who wrote it and when. They are replicated like any
  file, so every device asks, and the answer is one commit (`answer:<id>`, `answerFor`); two devices that answer apart from each other end in one state. In the program:
  `ProjectQuestions` (the list, the words, the answer), `QuestionsDialog`, `DiffHtml`, the bars `barQuestion`, `barQuestions`, `barMet`, the marks in the binder.
- **Elections**: `votesNeeded` stays the majority, but min(majority, the members that can be reached) are enough, two at least (`fewestVotes`). Two hosts in one epoch are
  possible then: the order of the devices decides, and the copies of the loser's followers are made anew (`leaveLine`). A host that was replaced goes on
  alone and meets the new one like any device; nothing becomes a draft (`Authority::adopt`).
- **"Everything sent" and "Last active device"**: a peer tells the host up to where it has everything on its drive (`HAVE`); `RegistryEntry::seen` keeps when each device
  was there last, and travels in the presence. `StatusModel.h`: `projectStateText`, `lastActiveName`.
- **A window takes a copy that was brought up to date as an ordinary event** (`W_EVENT` with the operations and paths, when the service knows them). Before, every
  connection that went or came back closed and opened the project in the window. An event too big for one message becomes `W_REPLACED`.
- **A content that the host no longer has** (a newer commit changed the file before this device had fetched it, usual with the project file when a large
  save goes in parts): the host keeps the project file and the list of titles of each commit in memory for a minute (`HostSession::keepRecent`, 32 MB at
  most). If it is gone all the same, the commits are asked for once more (`RESYNC`; they are told with the files as they are now). Before, the whole copy was
  made again each time. Only after five such rounds without a step forward it still is (`ClientSession::onBlobFailed`).
- **A document that is asked for while there is no connection** (`ClientSession::lock`): since a device may write without the host, its windows ask then, too.
  A request that cannot be sent, or whose answer is lost with the connection, stays in `m_waitingLocks`: it is asked again when the session is ready, or by the
  session that follows it (`Service::Proj::locksAsking`: the device goes on by itself, comes home, hosts). Before, what was typed in the about
  three seconds until the device works by itself waited in the editor for an answer that never came, and was not written (found by `S-F16`).
  A request also waits while a change of this device to the same document is on its way; not when another device holds the document: then the answer is
  "no" at once (else it came when that device gave the document up, and the document jumped back by itself: `S-F02`, `v1101l` part `handed`).
- **What a window counts as its own** (`ServiceClient::Taken`): what it handed over and has not been told as a commit yet. It is what the next save is compared
  with, so nothing may fall out of it too early: a change that is set aside stays in it until `settled`, and a copy that was made again names the
  requests that are in it (`with`). Without the first, an item that was deleted while its creation waited came back; without the second,
  the window went back to an earlier text of its own. The check plays the service itself (`v1101l`, part `played`). An item that comes back because another
  device wrote in it is taken in although this window deleted it: only what this window itself made and deleted is passed over (`isMadeAndRemoved`).
- **Compare** (`compare::compareVersions`): two versions of one document are compared as one pair of texts, however different they are.
- Decided: nothing is merged inside one text, a title or any other field, not even when the two changes are far apart (the writer, 2026-12-26). A project's
  folder that was set back by hand gets the newer state from the other devices again; an older state comes back only through a restored backup.

## 0.111.0: the faults that the random test found (2026-12-26)

Written before the section above: where it says that a change becomes a recovery draft, it is brought together or becomes a question now.
Drafts are still made of what a folder that was set back had beyond the host's state, when it cannot be compared.

The suite `lsr` (`test-suites.md`) found 19 faults in 0.110.0 and about 30 more while they were repaired. In the code the changes are
marked `(0.111.0)`; each fault has its short run in `kKnown` (`tests/lsprobe_tests.cpp`), and the parts have their checks in `v1101l`. By what
they are about:

**Which state a change was made from.** The rule of all of it: a window or a replica says for every resource which revision it had seen,
and the host refuses (BASE_MISMATCH) what was made from an older one. A refused change becomes a recovery draft; nothing is merged.
- `Service`: EVENT and REPLACED to a window carry a number, SUBMIT carries the last one the window had taken in (`seen`). `Window::unseen` holds
  what the window has not seen, `unread` the service's own requests that were on their way when the window opened the project. What a window
  changes there gets the base -1 (`proto::kNotRead`: "not made from anything the host has"). It stands in the outbox only; the message to the
  host has `kNoSuchRevision` instead, because a host of 0.110.0 refuses a whole request with a negative base.
- What a window was told before it read the project (`Project::open` calls `Follower::setIndexRead`) is in what it read: `ServiceClient::projectRead`.
- `TakeIn` (new, was in `LiveSyncGlue::onEvent`): the window's own unsaved changes are handed over first, as changes of the state before; then the
  operations go into the project in memory, and what both changed in the index is put together by parts (`IndexDiff`: `IndexParts`,
  `mergeParts`). `Follower::setIndexRead` holds the index the window's changes are compared with.
- A document whose text is still arriving takes no keys; a lock is asked for only when no own change of the document is on its way
  (`ClientSession::m_waitingLocks`).
- `Outbox::split` keeps what is left of a refused request at its place in the order.

**Deleting.** `ChangeUnits::withoutRemovals`: a refused deletion is taken back as a whole (the item, what is in it, its files), the window is told
(`notRemoved`), and `takeBack()` puts the items back at their places. A deletion carries the revisions of the item's text, notes, mind map and
snapshots. Files of items moved out of a folder that is deleted in the same request stay. `PathClass::classifyTree` lets a replica remove a
document's picture folder.

**Nothing counts as saved before the service has it on the drive.** `ServiceClient::handOver()` waits for it when a project closes; `refused` and
`takenAgain` tell the window; `Gate::hasUnsent` / `writeUnsent` bring it into the emergency copy. `Authority`, `Registry` and the replica try a file that
could not be written again every 10 s (`writeFailed`, `adoptLater`, `lockHost`). A lock file without a content (power loss) goes after 5 s.

**A host that ends in the middle of a commit.** `HostBackup::markPending` and `Service::completeLedger` complete the ledger from the files;
`CommitLedger` holds a commit once. A snapshot that the host made for another device (`"job"` in the log record and the event) stands in the host's ledger, too:
the other device has it only when it arrives there. After a connection all missed events are placed in one batch (`nextEvents()`), so a replica is never in a
state between two of them.

**A folder that was put back** (a backup or a sync program). What must not go back with it is kept in the program's data folder
(`Registry::sideFile`): `count-<uuid>.json`, the highest commit number ever given, and `authority-<uuid>.json`, a second copy of `authority.json` and
`membership.json` (`AuthorityRecord::saves` says which is newer).
- The host (`HostSession::goOnAfterSetBack`) goes on counting after the highest number, every revision is new, and `setBacks` in `state.json` and JOINED
  tells the replicas from where on their copy is newer; they keep that part as drafts (`Authority::keepBeforeOlder`, reason `older`) before the full sync.
- A folder from an earlier epoch than the second record is treated as a device that was away (`Authority::readSecond`).
- Not covered: a device whose program data folder is set back together with the project (a whole disk image). It cannot know that it had
  counted further.

**Two hosts, and the way back to one.** `Authority::adopt`: the fork is the lowest `baseSeq` of all changes of the host since the known epoch.
Drafts are made of every kind of resource (`Drafts::makeSplitDrafts`), and `putBack()` brings such a draft into the project. While commits are not
accepted (a handover) no snapshot is made either. The registry remembers the addresses of all members, so that a new host is found
without a pairing with it, and without announcements.

**The host's own Project** (`ProjectHostBackend`). A save that its timer asks for (the first opening of a day starts a writing session) goes through
`Project::setTimedSave` to `saveByItself()`, which writes and then publishes the project file. Before, the file changed behind the manifest: the
host offered it with the old hash, and a replica that had to fetch it threw it away every time.

**Large changes.** `ChangeUnits::dividedChange` (800 resources or 300 KB for a request) and `divideDeletions` (200 items, the innermost first);
`ServiceClient::sendNext` sends one part after the other. `HostSession::onCommit` looks the bases up once for the whole request (`named`) and builds
`IndexParts` once, so 2,500 documents take about 3 s. A refusal names its item (`"item"` in `rejects`), and `withoutRemovals` keeps only those
back. `ServiceClient::expectedIndex()` is the index with everything that is on its way; `takeBack()` compares with it.

**A request that is divided on its way.** `Outbox::split` gives the kept part an id of its own; the service tells the window
(RESULT `"divided"`: `other`, `ops`) before the refused part becomes a draft, so that the window knows the later commit as its own. `ClientSession::toDraft`
tells `rejected` only when the draft is on the drive; if it cannot be written, the request stays in the outbox and is tried again.

**Between versions.** A host says in WELCOME (`"trees"`) that it knows the removal of a folder; to one of 0.110.0 it is not sent. `setBacks` stays in the state at
every commit and travels in JOINED and in the replica's state, so a replica that becomes the host passes it on. `Registry::forgetState` removes
the side files of a project that is left, joined again or shared anew.

**The end of a window or of the sharing.** `LiveSyncGlue::keepAsOwn` writes what the service has not taken into the project, now this device's own, and tries
again while the drive is full (`ServiceClient::unsent`, `forgetUnsent`). `MainWindow::saveForTermination` waits up to 4 s for the service, then makes the
emergency copy. A second `closeProject()` while the first one waits does nothing.

**An outbox entry that cannot be read just now** (the drive, a locked key) stays where it is; only a damaged one is set aside among the drafts.

**Taking over while the connection to the other host is being made** (`Service::startHosting`): a connection that is not joined is closed, not kept
as the way to the old host; before, the proof of the new host went into it and both hosted on. A host tells members that are connected and do not follow it
once a minute again (`Authority::tick`).

**Time.** Everything that measures a span uses `net::runningMs()` (`net/RunningTime.h`, a clock that cannot be set), not the date.

## 0.110.0: after a takeover the other device could get the document back by itself; every address of a host is tried

- **The takeover.** `LiveSyncGlue::onLockResult` asks again for a refused lock while the editor holds keys and the other writer is quiet
  (0.106.2, `coop::askAgain`; `sinceMoved` -1: never seen). After a takeover the new writer had not written yet, so the device that
  had lost the document asked every 400 ms for up to 8 s with the keys typed since. The new writer's window gives the token up 5 s after the
  grant when nothing is written. Usually its last full copy came first and counted as a move, and the keys were let go; when the
  asking window stood still for a moment just then, its question arrived after the token was free: it got the document back, typed the
  waiting keys, and the first keys of the one who had taken over were refused. Now a takeover (and a handover) counts as the other
  writer's move (`LiveSyncGlue::sinceOther`, `m_takenAt`): such keys are refused at once. Found by S-F02 on two emulated tablets, once in
  six complete runs; on Linux 8 of 8 with Desk standing still for 1.5 s, 4.7 s after the takeover. S-F02 does that now
  (`standStill` of the driver); `v0105a` (`keysAfterTakeover()`): three checks fail without the change.
- **The addresses.** `fetchRemoteProjects()` and `askToJoin()` dialed one address (`addressOfPeer`: the first that discovery named, else
  the last one learned). A host with a virtual network adapter names that one too, in the system's order. `addressesOfPeer()` gives
  every known address, the same one first, and `fetchFrom()` and `askAt()` go on to the next when the connection ends with
  CONNECT_FAILED or HANDSHAKE_TIMEOUT (one connection at a time for each device; where it answered last is tried first). A joined project tried all of them already. Check:
  `ls5` (`testAsking()`): four checks fail without the change.

## 0.109.4: a letter typed as the lock came went ahead of the waiting ones ("aLptop"; from Android 0.109.0)

- `TextEditor::keyPressEvent` holds the keys typed while the edit lock is asked for (`m_heldKeys`) and replays them when the answer
  comes. When the lock was there (`needsLock()` false) before the answer reached the editor, a key typed in that moment went in at
  once, ahead of the held ones. It now joins them and they are replayed in order. v0106b ("Guest La", not "Guesta L"): fails on
  0.109.3. Android found it in S-F10 and S-F11 on the tablets; never seen in the Linux system test.

## 0.109.4: a window's own change, told again after a broken connection, set its text back (lost words; from Android 0.109.2)

A replica's files hold the host's newest text only; what a window saved since waits in the outbox. When the connection breaks after the
host took a change and before its answer came, the change is sent again after the reconnect and the host answers with the same commit,
`"replayed": true`. `ClientSession::applyEvent` hands that on with `own` false (right for a window opened since), and
`LiveSyncGlue::onEvent` had the document read again (`DocumentStore::reload`): autosave had run, so the words typed since the break were
gone from the editor, and with the next save (a whole-file put) from the project. Android's S-F01 on two emulated tablets found it.

`ServiceClient` now remembers the operations this window asked for (`m_wrote`, from SUBMITTED to the commit): `own` in `eventApplied`
means "this window wrote it"; the service's own word counts for the host's windows alone. A change of this device that waited since
before the program was started again is now read into the open window (before, it came with `own` true and the window kept the older
text). Same code as Android's 779ce7e. Check: `v0105a` (`ownChangeRepeated()`): three of its checks fail on Linux 0.109.3's code.
The workaround for 0.109.3 (do not type, close and open the project again) was tried on that code with the same stand-in for the service:
the file holds the words once the outbox has delivered them, closing writes nothing back, and the reopened document has them; a
key typed before closing sends the whole older text (a put of the file).

## 0.109.3: each message leaves at once (TCP_NODELAY; found by S-F09 on Android's emulated tablets)

Co-Op sends a small message about every 80 ms while someone writes. With Nagle's rule a TCP socket holds a small message
back until the other side has acknowledged the one before, and a receiver that has nothing to send delays its
acknowledgement (up to some 200 ms). S-F09 timed 0.55 to 0.8 s from Desk's key to Laptop's editor on two emulated tablets.
`TcpStream` now sets `QAbstractSocket::LowDelayOption` on both ends (an accepted socket that is already open, and a
connecting one when it connects). ls1 checks both ends; it fails without the change. From Android 0.109.1 (4362cb1).

## 0.109.3: no Take Over before the host has answered an edit request (found by S-F08 on Android's emulated tablets)

`ClientSession::editWaitMs` returned 0 for a resource that had no EDIT_STATUS from the host yet, while `Service::lockInfo`
counts the request as open from the moment of asking. In between, the asker's bar (`LiveSyncBars`) and the inspector's
Live Sync tab took "no time left" for "no answer" and offered Take Over; a click there sent EDIT_FORCE, which the host
refused because its own 20 s had not run out, so nothing was taken over. On a computer the moment is short; on the
emulated tablets S-F08 clicked into it. `askToEdit` now sets the whole waiting time (`kEditWaitMs`) at once; the host's
EDIT_STATUS replaces it as before. ls4 checks it (it fails without the fix). The fix came from Android 0.109.1 (e61d174).

## Windows 0.106.0: a lock asked for again is answered (S-F12 with a Windows host)

The service tells a window a lock is granted (LOCK_EVT) and sends its state with the window's locks a moment later
(`scheduleState`). A key typed between the two found `holds()` false, asked again, and `ClientSession::lock` sent nothing for a
lock it holds: no answer came, and the editor let the held key go after 12 s. Over the internet the guest's second letter was
lost ("Guest is ready." arrived as "uest is ready."). `ClientSession::lock` now grants a held lock at once (in the next turn of
the event loop). Check: `ls4` lock rules.

## 0.106.2 rc8: a watcher's first keys over the internet (found by S-F12)

- The editor holds the keys typed while it asks for a document's lock for up to 12 s (1.5 s before: over the internet the answer
  came later and the first letters were lost). `LiveSyncGlue::onLockResult` asks again, every 400 ms for up to 8 s, when a lock is
  refused while an editor holds keys (the Co-Op writer gives the token up only after its last copy reached the host); the refusal
  is told only after that. `TextEditor::holdsKeys`; v0106b checks a slow answer.
- Only when the other writer has been quiet for 4 s (`coop::askAgain`, `CoOpWindow::sinceMoved`: the last change or cursor move
  of the writer as the watcher saw it; a full copy of the same text is none). Keys typed while the other writes are let go at once,
  as before: the first version asked again in every case, and S-F11 (two computers in one network) found the keys typed while Desk
  wrote coming in once Desk stopped. v0106b checks the rule and the window's measure.

## 0.106.2 rc8: colors, Live Sync switched off with a project open, the server check, a long join (items 262 to 264, 270, 274, 280)

- Co-Op's colors are the host's (`HostSession::coopColorOf`, used in `relayLive`): each device of the session a free one
  (`coop::freeColor`: the asked color when no other device has one like it, `coop::alike` below 60 in a weighted RGB distance; else its
  standard color; else the first free of the twelve); a device that left gives its color back.
- `LiveSyncControl::aboutToStop` (direct connection) comes before the in-program service stops: a window holding a project of the
  service closes it (its follower hands what was typed to the service) and opens it again once the service has stopped, as any
  project (hosted) or read-only (a copy). `MainWindow::liveSyncRunning` counts a stopped service as none when a project opens.
- The server check (`LiveSyncPage::serverChosen`): a chosen server is checked while sync over the internet is on; "checking" turns
  "ok" or "no answer" (unreachable, another protocol, or 20 s; `QB_LS_SERVER_CHECK_MS`); `liveSyncWanState` carries `qbServerCheck`.
- A join is followed until the copy is whole (`ServiceControl::joinStep`): no session after 60 s, or the host offline for 5 minutes,
  ends it with its sentence; otherwise it waits however long the copy takes.
- `DeviceIdentity::knownDeviceId` reads the id from `device.json` without starting anything (the options' color button).

## 0.106.0: a watcher's word count follows the live text (item 253)

- `DocumentStore::applyLive` counts the live text at most once a second (`kLiveCountMs`, the first change at once) into `m_live` and
  emits `countsUpdated`; `wordsShown` / `charsShown` give the live count while there is one (the editor's foot and its target bar,
  Composition Mode). It is never kept: the item's counts still come with the writer's commit; `reload`, `recount` (this device types),
  unloading and `forgetDocument` drop it. Checks: `v0106a` (`liveCount`), system test S-F09 (Laptop's count while Desk writes).

## 0.105.0: Co-Op, live writing with a write token (item 250)

- **The token is the document lock** (`doc:<id>` in `LockTable`); nothing new on the host's side of locking. What is new is that the
  writer's window gives it up by itself: `CoOpWindow` (`src/ui/CoOpWindow.*`, one per window, made by `LiveSyncGlue::begin`) starts
  the release `coop::kIdleReleaseMs` (5 s) after the last change: a last full copy, `Project::save()`, the captured change sent, and
  the unlock only once `ServiceClient::busy()` is false, so the next holder gets the token after the last change arrived.
- **The live channel**: `W_LIVE` from the window to its service, `LIVE` (a session message) from the service to the host, relayed by
  `HostSession::relayLive` to every peer whose HELLO named the cap `"live"` (not back to the sender, never from a device that does
  not hold the document's lock), and from each client's service to its windows as `W_LIVE`. The host's own windows get it from the
  service directly. Nothing of it is saved: the save on its timer stays the authority, and a watcher's reload after a commit wins.
- **The message** (`coop::Writer`/`coop::Reader`, `src/core/collab/CoOp.*`): `doc`, `seq`, `len`, `sum` (FNV-1a of the whole text
  after the change), `cur`, and either `edits` ([pos, del, ins], at most 200) or a full copy (`full`, text in chunks; `big` when it is
  too long). A text with an object character (pictures, notes' anchors) is never sent as edits; a watcher whose `sum` does not match
  after applying, or that missed a `seq`, takes the next full copy (`kFullEveryMs` 2 s while typing) and otherwise waits for the save.
- **The watcher** applies with `DocumentStore::applyLive` (no undo step, not modified; refused for a document with unsaved changes)
  inside the same guards as a remote reload (`LiveSyncGlue::readLive`). A reload that would come while the watcher shows a live copy
  is put off (`deferReload`) and done when the writer's release arrives (`reloadNow`). Taking the token (`lockGranted`) reloads first
  when the shown copy is out of step, so a stale live copy is never the base of the next writer's change.
- **Marks**: `TextEditor::setCoOpMark` (the blinking bar, the name plate, the tints that fade over the last second), properties
  `qbCoOpCursor`/`qbCoOpColor`/`qbCoOpName`/`qbCoOpTints` for the system test. Settings per device: `livesync/coopColor` (excluded
  from profiles), `livesync/coopFollow`.
- Checks: `ls4` (the host's relay), `v0105a` (the arithmetic, the document, the window with a fake service), system test S-F09 (two
  programs) and S-F10 (three programs, the handover); S-F06 checks 222's host-writes design.

## 0.103.0: started when it is used; Ask to Join; the invitation while pairing (items 212 to 214)

- **`ServiceControl::startIfEnabled()` starts nothing**: it sets `m_waiting`; `wake()` starts the service (and may ask for the key
  store's password or the PIN). `livesync::readyForUse(window)` is what a command calls before it does anything;
  `MainWindow::liveSyncWakeFor(file)` wakes it when a shared project is opened. `enabled()` is true while it waits. A start that fails
  leaves it waiting, with the reason in `unavailableReason()`.
- **Ask to Join**: `JOIN_ASK` is the first message on a link (like `PROJECT_LIST`), answered with `JOIN_WAIT` (every 10 s while the
  host's writer thinks) and one `JOIN_ANSWER`. Only a paired device is listened to; the host's writer picks the project, so that no title
  leaves the host before the yes; a refused device is not heard for 30 s, a question ends after 5 minutes (`Service::kAskMs`). A host of
  before 0.103.0 answers with `ERROR`: `OLD_VERSION`. A join code whose host is paired already goes the same way (`want` = the code's
  project), because the host refuses a second pairing. `remoteHosts()` are the paired devices that answered the last `PROJECT_LIST`.
- **The invitation while pairing**: `setPairingAccess(uuid, role)` holds for the next device that is paired by hand; the pairing window
  clears it when it goes.
- The checks: `ls5` (part `asking`), `ls7` (the windows).

## 0.102.0: finding each other, the start with a locked key store (items 176, 179, 180)

- **The announcement of an open pairing window was never sent** (0.100.0 to 0.101.0): its id had 32 digits, `mdns::validInstanceId`
  takes 16, and `Discovery::publishSet` refused the whole set without a word. `newPairId()` in `Service.cpp` makes it now, and a
  refused set is a warning. Every suite had `cfg.discovery = false` and gave the address itself: **`ls5`'s `testFinding` lets two
  services look for each other over real packets (loopback)**; keep it that way. Beside multicast every packet goes out as a
  broadcast (UDP 50573).
- **The start**: `programLiveSyncControl()` starts the service from a single shot of the first window; the key store may ask for its
  password there, and the event loop runs meanwhile. `ui::liveSyncStarting()` says so; `main.cpp` opens a shared last project only
  after it (`MainWindow::waitsForLiveSync`). Waiting for it inside would never end (it lies below on the stack). A start that fails
  leaves `livesync/tryAgain`: the next start tries again.
- **The key store's wait** (`KeyStore.cpp`): a call of the window thread that shows "Stop waiting" may take 10 minutes
  (`patientMs`), any other 20 seconds; Stop frees the key store's thread at once.
- **A nested event loop under `TlsLink::onReadyRead`**: Qt does not signal bytes that come meanwhile; the link reads on in a queued call.
- A hint of the Options window longer than 100 characters becomes a tool tip (`condenseHints`), in every language by its own
  length: what must be seen is shorter in English and has the property `qbGuide`.
- **The audit's findings** (item 176): a host whose state is older than the copy (`ClientSession::onJoined`, `keepOwnAfter`); files that
  cannot be read for a moment are no empty files (`Registry::reload`, `PeerStore::unreadable`); the glue of a window lives until its
  project is gone (`MainWindow::liveSyncDetach`).

## 1.0 (card N4, item 164): the join code, the link, the QR code, the status icons

- **The code** (`collab/JoinCode.*`): `qbjoin1~<server host>~<fingerprint or ->~<server secret>~<host's endpoint id>~<one-time
  secret, base64url>~<project id>` (a test relay adds `~<https port>~<quic port>`); the link is
  `quillbinder://join?code=<the line>` and the QR code shows the link. `Service::invite(uuid)` makes one for a project this
  device hosts (WAN on, a server for the project set): 32 random bytes from the system's generator, good for
  `kJoinCodeMs` (10 minutes) and for one device, at most `kMaxInvites` (5) open; `endInvite` when its window closes.
- **The knock**: the other device dials the host's endpoint through the code's server (`WanNode::dial`) with
  `TrustPolicy::joining(secret)`: its KNOCK is `{"pair":true,"j":HMAC(secret, "QB-LS-JOIN1 " | channel binding)}`. The host's
  listener (`memberTrust().joinSecrets`: the open invitations) admits it as Pairing whether its pairing window is open or
  not, and marks the link (`TlsLink::joinSecret`); a secret that is no open invitation is refused as a stranger
  (NOT_PAIRED), and the host is not asked. On a link admitted with a secret the trust is Pairing even for a key that is
  paired already (only the pairing exchange runs on it).
- **The pairing** (`PairingSession` with the secret): the commit-and-reveal as before, but the host proves the secret in
  PAIR_OPEN (`jp`, `joinProof`: HMAC over both pins and both nonces), the guest checks it (JOIN_PROOF) and says yes by
  itself (its writer chose to join); the host's writer is asked (`Service::joinAsked`, `answerJoin(allow, role)`): a no is
  JOIN_REFUSED. The invitation is used once the session starts (also when the answer is no). With a yes the host gives the
  device its access to the invited project (`setAccess`); the guest keeps the host's endpoint (`m_wanIds`), asks for the
  project list over the internet (`codeJoinFetch`, three tries a second apart, for the host's access to be set) and joins
  with `joinProject(..., wanAddress(endpoint), ..., server)`: the code's server becomes the project's own
  (`RegistryEntry::wanHost`) unless it is the program's. The guest gives up waiting for the host's answer after 5 minutes.
  The code's server is kept online (`m_codeJoinServer` in `syncWanServers`) while the join runs.
- **The windows**: `InviteDialog` (code, link, QR code at whole pixels per module, about 260 pixels; the countdown; the
  question with Allow as Editor / Allow as Reader / Refuse; closing ends the invitation; a question that comes after it
  was closed opens it again through `LiveSyncUi`); the Join window's group "Join with a Code" (parsed as typed; Scan QR
  Code... where a scanner is set: `livesync::setQrScanner`, `android/MobileScan.cpp`, Qt Multimedia's camera into a
  `QVideoSink`, four frames a second through `qr::readFrame`, the camera permission through Qt's permission API).
  `ServiceControl::joinWithCode` keeps the code's server secret in the key store when it is not the program's and switches
  WAN on; the steps and the end come as `joinProgress`/`joinFinished`; the copy is followed as for any join (`followJoin`).
- **QR codes** (`ui/QrCode.*`): ZXing-C++ 3.1.1, `src/third_party/zxing-cpp` (the release's `core` without zint),
  built by its own CMake file under our `CMakeLists.txt` there (C++20 for its files only, AUTOMOC off, QR code only,
  `ZXING_WRITERS=OLD`, no C API, no precompiled headers) and linked statically into `qbui`; `ui/QrCode.cpp` is compiled as
  C++20 with its headers. `CreateBarcodeFromText` and `WriteBarcodeToImage` (the old writer behind the new interface).
- **The link handler** (`ui/JoinLinks.*`): asked once when WAN is first switched on (`livesync/joinLinks`: yes or no; not
  asked in suites without a hook); `joinlink::follow(wanOn)` at every WAN change and start (`ServiceControl::applyWan`).
  Linux: `$XDG_DATA_HOME/applications/quillbinder-join.desktop` (Exec with `%u`, the AppImage's path from `$APPIMAGE`,
  NoDisplay) and the line in `$XDG_CONFIG_HOME/mimeapps.list`, written directly (what xdg-mime writes; other lines stay).
  Windows: `HKCU\Software\Classes\quillbinder` with "URL Protocol" (`winshell::classesKey`, so `QB_TEST_SHELL_CLASSES`
  works). Android: the manifest's `activity-alias` JoinLink (off at installation) switched with
  `PackageManager.setComponentEnabledSetting`; `QDesktopServices::setUrlHandler("quillbinder", ...)` in `main`. A second
  start with a link hands it to a running window (the instance link's command `joinLink`) and ends; otherwise the link
  waits (`livesync::setPendingJoinCode`) for the first window's `LiveSyncUi`, which opens the Join window filled in.
- **The status icons** (`ui/NetStatusIcons.*`): in the first editor's footer at its right end (`EditorPane::placeStatus`
  moves them with the footer shown; `setNetIconsShown`), in composition mode's bar; shown while Live Sync is on. The state
  is `Service::netJson(uuid)` (on, wan, online at the project's server, the server, host or client, connected, over the
  internet: the client's link address, the host's `clientAddr` of each joined device; peers; transfer: ShareState
  Sending). A window of another program process gets it as the local message W_NET (`ServiceClient::netState`, sent with
  every W_STATE, on every `projectChanged` (once per event round) and on `wanChanged`).
- **Licenses**: ZXing in `tools/licenses-extra.json` (Linux), the Windows and Android lists (and their scripts), with the
  text `packaging/linux/licenses/zxing-cpp.txt` (Apache-2.0 and libzueci's BSD-3-Clause); libqbwan's crates in the
  Windows and Android lists with a short note and the key `external` (`licenses/THIRD-PARTY-qbwan.txt`), which
  `LicensesDialog` shows below the note when it finds the file beside the program (Windows) or in the APK's assets.

## 1.0 (card N3, item 164): Live Sync over the internet

- **The link**: `TlsLink` runs over a `net::ByteStream` (`ByteStream.h`): `TcpStream` (a `QTcpSocket`, the local network) or
  `IrohStream` (`net/IrohLink.*`: the one stream of an iroh connection through `wan::Endpoint`). TLS 1.3, the knock, the
  proofs, the HELLO and the frames are the same inside; nothing above `Link` changed. A server-side stream that came in over
  the internet goes to `TlsServer::adopt(stream, "iroh:<id>")` and meets the same limits as a TCP connection (4 not yet
  ready, 10 attempts a minute counted by the peer's endpoint; ls8).
- **Direct only**: an `IrohStream` is Open only while its connection's path is direct. A new one waits for the direct path
  `IrohStream::kDirectWaitMs` (6 s) and then fails with `NO_DIRECT_PATH`; it bounds its whole Connecting itself
  (`kConnectMs` more, then `CONNECT_FAILED`), so TlsLink's 10 s handshake time starts only when it is Open
  (`ByteStream::limitsItsOwnConnect`; before, a slow tablet's link ended with HANDSHAKE_TIMEOUT first and the help window
  never came: wan2 on the emulator with the time factor 4); an Open one
  whose path turns relayed ends with `PATH_RELAYED` (the link closes like any lost link: Not connected, the changes kept as
  drafts, dialed again). Only iroh's own set-up and the dialer's `QBW1` pass the relay; the incoming side hands a stream to
  the listener only once it is direct (`WanNode::incoming`), so a relayed attempt never reaches the TLS handshake.
- **Addresses**: a device's endpoint stands among the addresses of its signed presence record as `iroh:<64 hex digits>`
  (`presenceBytes` signs the list as before; a device of 0.100.x passes it over, as `plainAddress` takes only IP
  addresses). `onPresence` keeps it in `m_wanIds` and, for a client's host, in the registry entry (`hostWan`), so the host
  is found after a restart. The dial lists (`connectClient`, `meshDial`, `fetchRemoteProjects`) end with
  `iroh:<id>` while WAN is on (`addWanTarget`), so a local address is tried first; `dialTo` makes a TCP link or one over
  the internet. A link over the internet is never recorded as `lastAddress` (a join by `iroh:<id>` keeps it as `hostWan`,
  which follows a new host from its presence). `Service::hostLinkAddress(uuid)` says what a client's link runs over (N4's
  Local/WAN icon reads it).
- **The node** (`collab/WanNode.*`): made by `Service::setWan` only while WAN is on (`m_wan`; with WAN off nothing of
  libqbwan is loaded: wan1, wan2); one endpoint per sync server in use (the program's, and each shared project's own:
  `RegistryEntry::wanHost`/`wanPin`, set in the inspector's Live Sync tab), all with the device's one internet key, so a
  device has one endpoint id. `syncWanServers` keeps exactly those (on `projectsChanged` too).
- **Settings** (`ui/LiveSyncControl.cpp`): `livesync/wanOn` (off at installation; `resetWanAtStart` in
  `ServiceControl::startIfEnabled` sets it off unless `livesync/wanKeep`), `livesync/wanServer` (the field),
  `livesync/wanUsers` (0.115.0: host to user name; `livesync/wanOfficial` is only read since then), `livesync/wanPins` (host to pin); the
  secret in the key store as "Live Sync server secret <host>" (`applyServerCode` takes `qbserver1~...`). The service
  process (`--live-sync-service`) switches WAN on when `wanOn` is set (the hand-over keeps it). `QB_WAN_TEST_FLAGS` (test
  builds) passes the library's test switches.
- **The help window** (`WanHelpDialog`, `wanHelpText`): opened by `Service::wanNoDirectPath` (once a minute per device)
  and by **Connection Help...**; it names only what iroh 1.6.0 reports (the server's state, the device's addresses, whether
  one is a public IPv4 or IPv6 address, that a port mapping is asked for) and gives the steps for the rest.
- **Checks**: wan2 (in one process: the code and the settings, WAN off, two services through the test relay joined over the
  internet only with `Config::wanOnly`, edits both ways, the relay stopped, the session joined again after the host's
  endpoint was made anew, a device with `QBWAN_TEST_NO_DIRECT`, a wrong pin, a mesh link between two clients that never
  paired and a failover over the internet, the options page and the help window); lsx's
  case over the internet (both directions, Stop Sharing; on GitHub the Linux conductor and the emulated tablet through the
  relay on the runner, which the tablet reaches as 10.0.2.2); ls8 (the listener's limits for adopted streams).

## 1.0 (card N2, item 164): the WAN library libqbwan

`engines/qbwan` (Rust workspace: `lib/` the library, `testrelay/` the checks' relay; `Cargo.lock` and
`rust-toolchain.toml` pin everything; Rust 1.97.0), C table `src/tools/QbWan.h`, program side `src/core/WanEngine.*`,
built by `tools/build-qbwan.sh` (Linux, Windows with MSVC, Android through cargo-ndk), suite `wan1`. Facts read in iroh
1.6.0's source (2026-12-06) and checked by `wan1`:

- **The server's secret**: `RelayConfig::with_auth_token(secret)` (iroh-relay's `relay_map.rs`); on native targets the
  client sends it as `Authorization: Bearer <secret>` on the relay's upgrade request (`client.rs`), `?token=` only under
  Wasm. No secret and a wrong secret look the same to the server ("not authorized"); the library tells them apart by
  whether it sent one (`QBWAN_RELAY_NO_SECRET`, `QBWAN_RELAY_DENIED`), from `RelayStatus::auth_denied_reason()`.
- **The pin**: `Builder::ca_tls_config(CaTlsConfig::custom_server_cert_verifier(..))` with qbwan's verifier (SHA-256 of the
  certificate's SubjectPublicKeyInfo, DER; name, dates and issuer do not count; the handshake signatures through the crypto
  provider). The endpoint builds one rustls client config from it and hands it to the relay connection, the net report's
  HTTPS probe and the QUIC address discovery (`socket.rs`: `QuicConfig { client_config: tls_config }`), so the pin covers
  the address discovery too. A refusal sets a flag that the relay state reports (`QBWAN_RELAY_PIN`; without a pin, the
  compiled-in roots, `QBWAN_RELAY_CERT`).
- **No n0 services**: `Endpoint::builder(presets::Minimal)` (only the crypto provider: no address lookup, relay off) and
  `RelayMode::Custom` with the one relay (its QUIC port from the server code; 7842 by default). A peer is dialed as
  `EndpointAddr::new(id).with_relay_url(url)`; iroh then finds the direct path itself (hole punching through the relay).
- **The path**: `Connection::paths()` and `paths_stream()`; the selected path `is_ip()` is direct, `is_relay()` relayed.
  The relay connection stays up after the direct path is found (keep-alives, a new path after an address change); data on
  a direct path goes on when the relay stops (wan1).
- **Port mapping**: the feature `portmapper` asks the router (UPnP, PCP, NAT-PMP). iroh 1.6.0's stable interface does not
  say whether the router gave a mapping (`DirectAddrType::Portmapped` is internal), and its net report (UDP works, varying
  mapping, captive portal) is behind `unstable-net-report`, outside iroh's 1.0 promise: not used. The library reports the
  endpoint's direct addresses and whether one of them is a public IPv4 or IPv6 address (100.64.0.0/10, CGNAT, is not).
- **Streams**: one bidirectional QUIC stream per connection; the side that connects writes `QBW1` first (a QUIC stream is
  seen by the other side only with its first data). Edge-triggered events (`READABLE` when data reaches an empty buffer,
  `WRITABLE` when a full send buffer of 4 MiB has room); the program takes them on its thread (`notify` posts a queued
  call). `close` finishes the stream, waits until the peer has everything, then closes the connection.
- **Size and links**: `libqbwan.so` about 16 MB (release, thin LTO, stripped); Linux: RUNPATH `$ORIGIN`, needs only glibc
  and libgcc_s (`tools/check-engine-package.py`); Android: 16 KB pages (`-z max-page-size=16384`, checked in the APK by
  `android-ci.sh`); one exported symbol, `qbwan_get_api`. Panics are caught at every entry of the table.
- **Licenses**: cargo-about 0.9.3 (`engines/qbwan/about.toml`: the allowed licenses; `about.hbs`) writes
  `THIRD-PARTY-qbwan.txt` for the library's crates only (not the test relay's) for the four targets; about 300 crates
  under MIT, Apache-2.0, ISC, Unicode-3.0, BSD-3-Clause, Zlib, BSD-2-Clause, CDLA-Permissive-2.0. It goes into the part's
  `engine/licenses` (Linux), `licenses\` beside `qbwan.dll` (Windows) and `assets/licenses` (Android).
- **`lsx`'s end check (item 172, found in N2)**: "the far device ends cleanly" failed now and then with "still running after
  20 s, exit 0" while the whole suite took 1 s: `QProcess::waitForFinished()` answers false at once for a process that has
  already ended, and the far device ends within milliseconds of "quit", often while the conductor's event loop waits for
  the answer to "quit" (which takes the end in). The check now counts a process that is no longer running as ended.
- **The test relay** (`qbwan-testrelay --secret <s> [--advertise <host>]`): iroh-relay's server with a self-signed
  certificate (names localhost, 127.0.0.1, 10.0.2.2, ::1), the secret as a shared token, the install script's limits and the
  QUIC address discovery; one JSON line (url, pin, secret, quic_port, control_port); its control port takes `stop`,
  `start` (the same ports), `info`, `quit`. On Android the runner starts it (`android-tests.sh`) and the suite gets the line as
  `QB_WAN_TEST_RELAY`.

## 1.0 (card N1, item 165): the sync server

The server for Live Sync over the internet is n0's `iroh-relay` (1.x), set up by `packaging/server/install-relay.sh`
(its README says what it does for the server's owner). Facts read in iroh-relay 1.6.0's source (`iroh-relay/src/main.rs`,
`server.rs`, `server/http_server.rs`, `protos/handshake.rs`, 2026-12-06) that N2 to N4 build on:

- **The server code** the script prints and the host pastes once (N3 parses it): `qbserver1~<host>~<fingerprint>~<secret>`.
  `<host>`: a domain name or an IP address (IPv6 without brackets); `<fingerprint>`: the SHA-256 of the certificate's
  SubjectPublicKeyInfo (DER) as 64 lowercase hex digits, `-` with a domain (Let's Encrypt; the ordinary roots); `<secret>`:
  32 random bytes as base64url without padding (43 characters). The relay's address is `https://<host>` (IPv6 in brackets),
  ports fixed: 443/tcp, 80/tcp, 7842/udp.
- **The secret**: `access.shared_token = ["<secret>"]`; the client sends `Authorization: Bearer <secret>` (or `?token=`) on
  the upgrade request; the relay checks it after the upgrade, in its handshake, and answers ServerDeniesAuth ("not
  authorized") without it.
- **Port 80** serves only `/generate_204` once TLS is set (iroh's net report uses it to find captive portals); Let's Encrypt
  runs on 443 (TLS-ALPN-01), not on port 80.
- **QUIC address discovery** (`enable_quic_addr_discovery = true`, UDP 7842 by default) uses the same certificate as 443.
- **Limits**: `[limits] accept_conn_limit`, `accept_conn_burst`; `[limits.client.rx] bytes_per_second`, `max_burst_bytes`
  (what the server reads from each client).
- **Protocol versions**: `iroh-relay-v1`, `v2` (default since 0.98) and `v3` (1.6.0: the challenge signature also covers the
  relay URL the client dialed; offered only when the server's `relay_urls` are set, which the script does not set).
- **Release files**: `iroh-relay-<tag>-<target>.tar.gz` with `./iroh-relay`, targets `x86_64-unknown-linux-musl` and
  `aarch64-unknown-linux-musl` (and `-gnu`); GitHub's API lists each file's SHA-256 (`digest`). The script takes the newest
  1.x that has the file (a release whose files are still being uploaded is passed over) and builds from the crate only when
  no 1.x has one.

## 1.0 (card S1, item 170): a writing tool's data

- `tooldata/<tool>/<name>.json` is a class of its own (`PathKind::ToolData`, `PathClass.cpp`): replicated, resource
  `object:<tool>_<name>` (an object lock, one file one unit), refused for any other shape below `tooldata/`. A window that
  receives such a file tells the tools (`ToolHost` signal `projectDataChanged(<tool>)`, `MainWindowLiveSync.cpp`); the host's
  backend needs nothing (no model). The sticky notes use it. Checks: `ls3` (the classes), `lsx` (a note written, changed and
  removed between two devices).

## 1.0 (card L): Live Sync on three systems; a close that loses nothing

- **One protocol**: Linux, Windows and Android build the same `src/core/collab` (protocol, HELLO and discovery version 2;
  LIVESYNC-5, -11 and -12 in shared code since 0.100.0; the only platform parts are the local link and Android's multicast
  lock). The released programs (Linux 0.100.1, Windows 0.100.0, Android 0.100.0) speak the same wire: Windows 0.100.0 had
  the fix of item 149 under `Q_OS_WIN`, the others in shared code.
- **The close** (`TlsLink::failWith`): the side that ends a link sends close_notify and keeps the socket open until the
  peer closes, reading and dropping what still comes in, at most `kLingerMs` (3 s); the peer closes at once when it reads the
  close_notify (`CB::tls_alert`, then `onReadyRead` after the frames before it). Before, the closing side shut its socket at
  once; a socket shut with bytes it has not read sends a reset, and Windows drops what the receiver had not read yet, so the
  last frames before a close were lost now and then (ls10's end of sharing on Windows: the members never got the last signed
  list, tried again, met UNKNOWN_PROJECT and RATE_LIMIT; to-do item 168). Linux delivers what it received before a reset,
  which is why it never showed there. A peer of 0.100.x ignores close_notify: the 3 s run out, then the socket is shut as
  before. The server's limits do not count a lingering link (it is Closed).
- **Between two machines** (suite `lsx`, `tests/lsx_tests.cpp`): a conductor and a far device, each a whole service with
  its own key and folders, talking only over the network; the far device is the same suite with `QB_LSX_ROLE=remote` and
  takes orders over a control connection (one JSON object per line). On Linux's full test the far device is a second
  process; on GitHub `android-system-test.yml`'s job `lsx` runs the conductor built for Linux against the suites' app on an
  emulated tablet (`packaging/android/android-lsx.sh`): the tablet reaches the runner's 127.0.0.1 as 10.0.2.2, the runner
  reaches the tablet's Live Sync port through `adb forward`; no discovery (mDNS does not pass the emulator's network).
  **Windows to another system cannot run on GitHub** (each job has its own machine, and the machines cannot reach each
  other): the writer's check on the own PC and tablet (the 1.0 list).

## 0.100.1: bytes before the channel (to-do 149)

- A server's `TlsLink` makes its Botan channel in a queued call (`onConnected`). `onReadyRead` returns without reading while
  the link is open and has no channel yet, so bytes that arrive first stay in the socket and `onConnected` hands them to the
  channel. Read and dropped before, the client's first handshake message was lost and both ends ended with HANDSHAKE_TIMEOUT.
  Windows showed it now and then (Windows 0.100.0 had the fix under `Q_OS_WIN`); Linux's event loop runs the queued call
  first, so it never showed there. Shared code since 0.100.1; the suites ls1, ls5, ls9 and ls10.

## 0.100.0: the host's cost per commit in a large project (item 132)

Measured with `qb_ls8_tests --measure <dir> --docs 1000 --pad 4000 --text 2000 --host-time` (two projects of 1,000 documents, project file
4.0 MiB, 2 cores, localhost; host time on the thread that commits, which is the window's thread when the program hosts itself).

- **A fault found on the way**: a copy of a project of about 100 documents or more never got ready. Every file of the copy costs three control
  messages (`BLOB_GET`, `BLOB_PUT`, `BLOB_DONE`) and a fast link carried more than the 200 control frames a second that `FrameReader` allows, so the
  receiver closed the link with `RATE_LIMIT` at once and again at each try. The three file messages now have a budget of their own
  (`limits::kMaxBlobControlPerSecond`, 5000 a second); everything else keeps 200 (5000 since 0.111.0). Check: `ls1` (`testFrames`).
- **Before the fix**: a commit of texts alone cost p50 188 ms / p95 239 ms for the project file (read and hashed twice, the file built, written:
  only the counts had changed) plus the ledger, 229 ms / 279 ms together (plain). Leaving the file unwritten (autosave only) is no way: the
  project file is a replicated file, `HostSession` sends the one the backend wrote at each commit, and the replicas, `ls5` and `treeHash`
  compare it. So the file is written inside `afterCommit`, but cheaply: `Project::patchIndexCounts` changes the `words`, `chars` and `modified`
  of the changed documents and today's line of the `<History>` element in the bytes last read or written (kept in `m_patchBytes`), and writes them
  with `safesave::writeFile` (one file: atomic by itself, no journal); the SHA-256 is made later, only when a full save needs it
  (`resolveIndexSha`). It refuses (false, nothing written) when the binder changed in memory, the file was changed elsewhere, it is a follower or
  a Scrivener project; `ProjectHostBackend::afterCommit` then saves in full, as it does for commits with binder operations or an index path (and it
  reads and hashes the file again only then). Check: `ls8` (`testTextCommitPatchesProjectFile`: the file is byte for byte what `indexBytes()` makes).
- **The ledger** (`CommitLedger`) is written whole at each commit (up to 10,000 entries); each commit's compact JSON is now made once and kept
  (`m_json`), so a write joins bytes instead of building 10,000 JSON objects. Same file bytes. Check: `ls8` (`testLedgerBytes`).
- **After the fix, per commit, plain** (1,000 documents, project file 4 MB; the machine was shared, so the p95 is noisy): project file part p50 15 ms
  / p95 52 ms / max 69 ms, ledger p50 7 ms / p95 17 ms, both together p50 23 ms / p95 61 ms / max 86 ms.
- **Encrypted projects**: the project file is sealed whole (RNP, AES-256, about 20 MB a second here), which cost 181 ms (p50) / 388 ms (p95) per
  commit at 1,000 documents (4 MB) after the patch above, and nothing can make that cheap while the file is written at every commit. So a
  commit of texts alone does not write it: `Project::stageIndexCounts` patches the counts into the cached bytes in memory (`primeIndexCache`
  keeps them decrypted for the host's Project, also after every full write) and `ProjectHostBackend` writes them later in one piece: 2 s after
  the last such commit, at the latest 10 s after the first (`setCountsDelays`; the suites shorten them with `QB_LS_COUNTS_IDLE_MS` and
  `QB_LS_COUNTS_MAX_MS`). The seal runs on a thread of its own (`vault::planSeal` on the window's thread takes the recipients' public keys,
  `vault::sealWith` encrypts with a ring of its own that holds only those, so it never waits for the device ring's lock) and also hashes the
  sealed bytes; the window's thread then writes the file (`Project::placeIndex`) and `HostSession::publishProjectFile` makes a commit of the
  project file alone (log record, state, event; the hash is the thread's, no re-read), which is how the replicas get the counts. Never two
  seals at once: commits that come while one runs stay staged and arm the timer again when it is done. The order rule is in `placeIndex`: a
  state is refused when a full write of the project file happened since it was staged (generation), and an older state never clears a newer
  staged one (serial). A full save (binder commit, anything else that saves the project) writes the staged counts with the rest; an autosave
  never does while a state is staged (`saveImpl`). `flushPending` (called by `HostSession::stop`, before a reopen, and by the backend's
  destructor) seals and writes what is held back at once; close and stop lose no counts. Plain projects keep the patch path above.
- **After, encrypted** (1,000 documents, Release build as always: CMakeLists sets Release when none is named), per commit: project file part
  p50 2.9 ms / p95 5.4 ms (project file 4 MB, `--pad 4000`) and p50 1.2 ms / p95 1.6 ms (1.2 MB, `--pad 1000`); the ledger, sealed whole at each
  commit, p50 53 ms / p95 78 ms (4 MB) and p50 53 ms / p95 82 ms (1.2 MB); both together p50 57 ms / p95 81 ms and p50 54 ms / p95 84 ms. The
  held-back write on the window's thread (place the file, tell the replicas) p50 16 ms / max 20 ms (4 MB), p50 8.6 ms / max 12 ms (1.2 MB); the
  seal itself (about 0.2 s at 4 MB) is off that thread. Before: p50 235 ms / p95 444 ms.
- Measured again after the guards (encrypted, `--pad 4000`, 2 cores shared with the two child programs and, in earlier runs, other builds): per commit project file part p50 3.0 ms / p95 3.8 ms, ledger p50 57 ms / p95 79 ms, both p50 60 ms / p95 83 ms / max 96 ms; the held-back write on the window's thread p50 24 ms, one run's max 75 ms (a run while another build loaded the machine gave ledger p50 98 ms: the ledger's sealing and the held-back write are the parts that move with the load).
- **The guards of `placeIndex`** (the review of the encrypted path): the held-back write comes from a timer, so `startSeal` and `flushPending` take a
  `ServiceScope` (otherwise the window of this device, a follower on the gate, made `Gate::decide` capture the path, `vault::seal` refuse, and the
  bytes were written and sent as plain text); `vault::planSeal` now answers a gate refusal with `seals` and `failed` both true (never "not
  sealed"), and `placeIndex` refuses bytes that are not OpenPGP data for a sealed project. It also refuses, and leaves the counts staged, while
  `settings/journal.json` exists (a save is waiting) and always when the project is leaving; when the file was changed from outside since it was
  read or written here (a sync program, a recovery that rolled a save forward, a new encryption of the folder with other recipients, which
  rewrites it) it writes nothing, drops the staged state and keeps the counts marked, so the next save goes through `saveIndex` and keeps a copy
  of the other version. In `afterCommit`'s reopen branch the new file HostSession wrote is acknowledged (`acknowledgeIndexOnDisk`, which bumps
  the generation and drops the staged state) before `flushPending`, so no older state is placed over a binder commit. `publishProjectFile` first
  recovers a broken storage (`tryRecoverStorage`: a failed commit's journal is not overwritten) and refuses while the host takes no commits (a
  backup freeze). A failing write is logged and tried again after the longest wait, not every 2 s. The plaintext copies of a job are wiped
  (`crypto::wipe`, also in `vault::sealWith`). Checks: `ls8` (the guards: not sealed, journal, outside change, the reopen branch) and `ls5`
  (`testEncryptedHost` with the window open and a 100 ms delay: the project file stays sealed after the held-back write; also with QB_LS_STRICT=1).
  Not checked by a test: the `publishProjectFile` recovery guard after a commit that failed behind its journal (the fault shim needs a child
  process); the Project-level journal check above covers what that guard protects.
- **What is left, in plain words**: a backup taken by the host during the seconds before a held-back write carries the counts as of the last write
  (they are recomputed when a document is edited and written with the next full save); the project file as sent to a replica that joins in that
  time has the same counts. `HostSession` reads and hashes the project file once per commit (`upsert`), about 15 ms at 4 MB, which the numbers
  above do not include.
- Joining: the copy of both 1,000-document projects took 2.8 s (plain) and 3.5 s (encrypted) for the typing device.

## 0.100.0: the faults of the system test's Live Sync cases (part a)

- **A follower that may not write makes its editors read-only** (S-F06): `Follower::isReadOnly()` (Live Sync off: `MainWindow::liveSyncOpenWithoutService`;
  the Reader role: `ServiceClient::applyState`) is read by `TextEditor::refreshLiveReadOnly()` (when a document is put in, and for every editor of
  the project when the state changes: `LiveSyncGlue::onState`), by `EditorPane::refreshHeader` (the title) and by `MainWindow::updateActions` (the
  commands that change the binder). Before, the gate only kept the writes away: the editor took keys and the save counted as done.
- **Fixed and passing read-only states** (follow-up, F1, S-F01): `Follower::setReadOnly(on, reason, fixed)`; `isFixedReadOnly()` is what the
  editors, the title, the inspector, the cards and the columns read (`Project::liveReadOnly()`). Fixed: the Reader role (`readOnlyFixed` in the
  service's state message) and Live Sync turned off on this device. Passing (not fixed): not connected, being brought up to date, the service's
  connection lost: the fields take input and the gate keeps the writes as drafts, as at 0.99.0. A read-only editor in a moment of reconnecting dropped keys.
- **The other places that edit** (follow-up, F1): `Project::liveReadOnly()` (the follower is read-only) is read by `BinderModel::flags` (no
  `ItemIsEditable`/`ItemIsUserCheckable`: the outliner's columns and the binder's rename), `Corkboard::startEdit`, and
  `Inspector::refreshLiveReadOnly()` (title, synopsis, comment cards; also called from `refreshNotesTab` and at card creation).
  `LiveSyncGlue::onState` calls them (and `Corkboard`/`Outliner::refreshLiveReadOnly`, which end an open edit without a write) next to the
  text editors. Checks: suite `v0100a`.
- **`vault::readFile` and a plain file in an encrypted project: by design** (0.99.0, encryption review L1; looked at again in F1): in a folder whose
  marker says the files are encrypted and with no conversion under way, a file that does not start like an encrypted one is reported as damaged
  (`Error::Damaged`), because the next save would write over what may be a damaged file. The one migration path that has plain files there
  (`sealLiveSyncFiles` in `Service.cpp`, S-F07) therefore reads the raw bytes itself and writes them again through `safesave::writeFile`; that is
  the intended way, not a workaround to remove.
- **The vault in the service** (S-F07): `Service::openProject` puts the folder in the vault (`vault::Scope`) before the authority, membership and ledger
  are read (the service process of the program has no window that did it). A copy's folder is new when it opens and gets its marker with the
  first files: `replicaReplaced` makes the scope then and writes the Live Sync files that were written plain before (`sealLiveSyncFiles`). The files
  a host sends are its disk's bytes (manifest and event hashes are of the stored, so for an encrypted project encrypted, bytes): a copy places them
  **as stored** (`Batch::stageFile(..., asStored)`), never sealed again. (`vault::readFile` of a plain file in a vault folder failed for the reseal;
  the reseal reads the bytes itself.)
- **Sharing ended** (S-F05): `W_ENDED` (`ServiceProtocol.h`) is sent to the windows of the project by `Service::stopSharing` (also the way of Leave and of
  being taken out) before the project is stopped; `LiveSyncGlue` opens the project again (`closeProject`, `openProject`), which no longer finds it
  in the registry, so it opens without a follower.
- **Take Over of a draft** (S-F08): a text that was edited in a window is not read anew while its undo steps are there (`DocumentStore::reload`), and
  a follower compares a text it saves with what it read or handed over last (`writeEntry`). After a lost lock the window's text was its own typed
  text, equal to the draft, so the take-over saved "no change". `liveSyncDraftAction` clears the modified mark and the undo steps and reloads first.
- **Drafts counted** (S-F04): the state's `drafts` and `ProjectStatus::draftCount` add the authority's recovery drafts (`RecoveryDrafts::list`, the
  reunion's) to the outbox's.
- **Big files in pieces** (AU-25): `savebatch::Batch::stageFile` copies a file already on disk into the staged file in 1 MiB pieces and hashes it
  from the file; `HostSession` and `ClientSession` place received blobs with it. Where the bytes have to pass through memory anyway (a follower's
  capture in the same process, a sealed blob store, an encrypted target that has to be sealed) it reads them whole as before.
- **Wiping** (AU-26): `Wallet.cpp` (`wipeBytes`, `wipeEntries`) and `DeviceIdentity::loadOrCreate` overwrite the plain copies of secrets after use.
  Qt's implicit sharing: a wipe of a copy detaches first, so only the copy is wiped; the wallet's own entries are wiped by `lock()`.

## The parts

- **Trust** (`collab/net/`): every device has a key pair and a self-signed certificate; the device id and the pin are made from the
  public key. Links are TLS 1.3 (Botan) over `QTcpSocket` with a certificate on both sides, and a peer is trusted only by its pin:
  a paired device (the list in `PeerStore`), a member of the project (the signed membership), or, during the 120-second pairing
  window, any key (the session is then unauthenticated until the two people have compared the six digits). The device key is kept in
  the key store (the system's, else the Quillbinder wallet). Frames are `[length][kind][payload]` with hard limits (1 MiB of JSON, 256 KiB
  of data, 200 control frames a second); a link that breaks a limit is closed with its error code. Discovery is a small multicast DNS
  of our own; it announces an opaque instance id, never a device name.
- **Protocol** (`collab/proto/`, `HostSession`, `ClientSession`): one host per project, any number of clients. A client keeps a replica
  folder, equal to the host's folder except for device-local files, by events (`COMMIT_EVENT`), by replay of the host's log, or by
  comparing manifests. A change is a request of units (operations on the project file by stable item id, and files named by the hash of
  bytes sent beforehand as blobs). The host checks paths, roles, locks and revisions, applies all of it or nothing, writes the files, its
  state and a log record in one `SaveBatch`, and only then answers and tells the others. A request has an operation id; the host remembers
  the answers, so a request sent twice is done once.
- **Locks** (`Locks`): a document, the structure, the settings, an object or the whole project; leases renewed by heartbeats; every
  grant has a generation (a counter that survives restarts by reserving blocks), and a commit with an older token is refused. An edit
  request asks the holder; a decline restarts the 20 seconds; only after them can the asker take over, and a protective snapshot comes
  first.
- **The write gate** (`Gate`, `Capture`): a window of a shared project never writes the shared files. Everything that reaches
  `safesave`, `savebatch`, the vault and the remove helpers asks the gate, which keeps the write (plain bytes, before sealing) as a change
  set of the follower. The source audit in `ls3` lists every place that writes a file and how it gets to the gate.
- **Who hosts** (`Authority`, `Membership`, `Election`, `Handover`, `Drafts`): signed membership and proofs, planned handover, failover
  by priority with a majority, recovery drafts at reunion.
- **The interface** (`src/ui/LiveSync*`) and the **service** (`Service`, one per device, windows are its followers).

## Backups and snapshots as host jobs (`collab/HostBackup.*`, work package 8)

- **Who backs up.** The host backs up the shared project: by itself (next point) and when asked. Beside that every device's window backs up its
  own folder as any project does (`MainWindow::closeProject`, on opening, with a manual save, Back Up Now; no check for a
  follower), into that device's backup folder. Of a follower this is the replica as it is on its disk: what waits in the outbox (`livesync-local/`)
  is not in it, because `Zip.cpp` leaves Live Sync's folders out and `Project::save` of a follower only hands the change over. If a replica's
  files ever hold text the host has not taken, this backup holds it by itself. `HostBackup` sits beside the `HostSession` of a project and the host's own `Project`. The service gives
  `HostSession::setExtensionHandler` a function that calls `HostBackup::handle` for the types `BACKUP_REQUEST` and `SNAPSHOT_OP`
  (and chains the other packages' types), and `HostSession::setSnapshotHook(jobs->protectiveSnapshotHook())`.
- **By itself (0.111.0).** `Config::intervalMsOf` (0 or no function = off; `Service::Config::backupIntervalMs`, no function = one hour). A timer looks
  every tenth of the interval, once a minute at most (`lookIfDue`; the wall's clock, so a device that slept looks at once): due when the last good
  backup AND the last try are older than the interval and the commit number is not the one the last good backup holds.
  `backup-state.json` holds `lastOk`, `okSeq` and `tried` (a state of 0.110.0 has no `okSeq`: its `seq` counts when it says "done"), so
  a restart changes nothing, a failure waits for the next time, and a program that crashed in a backup does not begin it at once. A backup
  that waits in the work folder counts for its commit (else the same commit would be packed every hour and push out the older ones
  that wait), an incomplete one does not. Without any backup the first one is made a minute after the start. When the hosting moves here,
  `Service::beginHost` passes on what `HostJobsClient` knew (`status().lastSuccess`, `okSeq()`): nothing new goes over the wire.
  Such a backup is quiet (`FrozenView::quiet`): the progress window is modal and would take the keyboard. So is one another device asked for.
- **The copy at one commit.** `HostBackup::freeze` runs in the host's own thread, so no commit can come in the middle of it (the host
  commits in that thread; a host that does not pauses its queue through `Config::pauseCommits`). It reads the commit number, links or
  copies every file except Live Sync's own folders, the journal, staged and lock files into `livesync/freeze-<seq>/`, and counts the
  copy as good only when no save was under way and the number in memory and in `livesync/state.json` is still the one it began with
  (else it tries again, then says "busy"). Hard links are safe because the program only ever replaces a file by renaming a new
  one over it: a linked file keeps its old content. Where links fail (another drive, a file system without them, Android) files are copied, after
  a check that the project and 64 MiB fit. 0.111.0: these copies are made before that moment, in a thread of its own, while the host's event
  loop goes on (`copyEarly` into `livesync/freeze-early/`); at the moment of the commit a copy whose file is unchanged (size, time, and the hash in the
  host's manifest) is only moved into the view, the others are copied anew. Symbolic links are followed (as the ZIP code does), links to nothing are left out.
- **Packing.** `backup::backupProject` got an optional `FrozenView`: it packs that folder under the project's name and identity and does
  not save the project first. While it packs, `keepAlive` runs every 5 ms (50 before 0.111.0): the host's event loop goes on, so commits are not held up
  by a large backup. The copy is removed afterwards (also after a crash: `removeOldFreezes`). The result becomes the state: done;
  incomplete (files could not be read: named so, no older backup is removed); waiting (made, but the backup folder cannot take it: it
  stays in the work folder, as always); failed. Reason codes of a nearly full drive (0.111.0): `folder-full` with waiting, `disk-full` with failed;
  a client of 0.110.0 does not know them and shows the host's words. The last success only moves for a complete backup. The state is kept in
  `livesync/backup-state.json`; a state "running" found at the start is "failed: interrupted".
- **What a client sees.** `BACKUP_REQUEST {query?}` is answered with `BACKUP_STATUS {state, lastOk, seq, code, detail}`; the host
  tells every connection that asked when the state changes. The client turns the reason code into its own language
  (`backupReasonText`); the host's own words are only a fallback. A device may ask once in ten seconds (HOST_BUSY), a device without a
  role is refused. Readers may ask: a backup changes nothing.
- **Snapshots.** In a window of a shared project `snapshots::take/setTitle/remove/rollBack` call a hook (`snapshots::RemoteJobs`, set
  per project folder by the service from `HostJobsClient::remoteJobs()`) which sends `SNAPSHOT_OP` and waits for the answer and for the
  copy to reach the commit. Without a hook a follower cannot change snapshots. On the host `HostBackup::runSnapshotJob` checks the
  role (editors), names (a document id and a snapshot file name by their pattern; the file is looked up in the host's own list, never
  built into a path), and locks (take, rename and delete: no other device's conflicting lock; roll back: the asker's own lock), runs the
  usual `snapshots::` function on the host's `Project` (a roll back first keeps the text as a snapshot of its own), saves, and then
  `publishChanges`: it scans the folder against the host's manifest, raises the revision of every resource that changed, writes state and
  log in one batch and sends one `COMMIT_EVENT`. `HostBackup` is a friend of `HostSession` for this one purpose (its private state:
  seq, revisions, manifest, log, peers); if `HostSession`'s commit tail changes, `publishChanges` must follow.
- **A job cut off.** Before a job writes, `livesync/job-pending.json` is written; it goes after the commit. At the next start
  `recoverJobs` publishes what is on disk. The answers of the last 1,000 jobs are kept in memory (a job sent twice is done once; after a
  restart a repeated "take" would make a second snapshot, which is harmless).
- **Restore** is only a new project: `backup::restore` gives it a new backup id and now also removes any `livesync*` a hand-made ZIP
  held. The ZIP code (`Zip.cpp`) leaves `livesync/`, `livesync-local/` and `livesync-replica.json` out of every archive.
- **Pitfall.** The host's `Project` is headless and must follow the folder: the service's `ProjectHostBackend` takes each commit into
  it. A job reloads the document it touches (`DocumentStore::reload`) and saves the project; a Project that has not seen a change of the
  project file would write its older version over it.

## The security sweep (suite `ls8`)

The checks name what a hostile peer can try and what must happen: an unpaired device gets no session; a host with another certificate
than the pinned one is refused (`IDENTITY_MISMATCH`); an oversize frame is refused as soon as its length is read; an unknown frame kind,
and more than 200 control frames a second, close the link; a snapshot job that names another place than a document id and a snapshot's
file name does nothing; the same message twice is `DUPLICATE`; the same job in a new message gets the stored answer; a host's event with
a path that leaves the project is not carried out; a manifest with such a path, two paths that differ only by case, Live Sync's own files,
too many entries or no list is refused; a blob whose bytes do not match its hash is not kept. Paths in change requests, case collisions,
reserved names and links on the way are in `ls4`.

## Measurement

`qb_ls8_tests --measure <folder>`: the test program is the host of two projects (100 documents each, 1 KB to 1 MB, about 60 MB each)
over two TLS listeners on localhost, and starts itself twice: a typer (edits spaced 350 ms apart in 14 documents per project, then 50
changes at 10 a second into one document per project, then 20 fresh locks) and a watcher (each change carries the time of the monotonic
clock, which is the same in all programs of a machine; the watcher reads it from its replica when the event is applied and notes the
difference). It writes `results.txt` with p50, p95, p99 and the maximum. The numbers depend on the machine; they are recorded, not promised.

## Finishing the integration (work package 9)

- **Per hosted project** the service keeps a `HostBackup` (extension handler chained after the authority's, the snapshot hook, `recoverJobs` at
  start) and per replica a `HostJobsClient` (`Service::Proj::jobs` / `jobsClient`). `HostBackup` gets the host's Project through
  `Config::projectOf`: `ProjectHostBackend` makes the Project again when its model could not follow a commit, so a pointer kept from the
  start would be stale and a snapshot job's `Project::save()` would write an older project file over a newer one (check in `ls9`).
  Every entry point of `HostBackup` runs inside a `ServiceScope` (the gate would capture the host's writes when a window of the same
  folder lives in the process); the event pump while a backup is packed steps out with a `WindowScope`.
- **Windows reach the snapshot jobs** through the service: `W_JOB` / `W_JOB_RESULT` (`ServiceClient::snapshotJob`); `LiveSyncGlue` installs
  a `snapshots::RemoteJobs` per project folder. On the host's own device the service calls `HostBackup::runJobFor`.
- **A restart and a cut-off job**: `HostSession::start` reads the folder, so the job's files are already in the host's list; `recoverJobs`
  therefore publishes every snapshot file and the project file again (`publishChanges(..., afterRestart)`).
- **The first message of a window**: the service's answer to `W_ATTACH` and a `W_STATE` can arrive in one read; `ServiceClient::onFrame`
  takes the answer in at once (before: the state was dropped as "not my project" and the window never saw the host ready; it made
  `ls5`'s process check fail in about one run of five).
- **One window, one service**: `MainWindow::liveSyncService()` keeps the in-process service the window was made with. Suites run several
  services in one process and switch `ui::setInProcessLiveSyncService`; a reopen (after a replaced copy) that read the global opened the
  window without its follower, so its writes went straight into the host's folder.
- **Edit requests**: `EDIT_ENDED` (host to holder) when the asker cancels; the service ends the holder's bar on a hand-over, an unlock of
  the resource and a revoked lock, not on a Decline. After a takeover the window saves the document at once: without the lock the host
  refuses the text and it is kept as an outbox draft.
- **Drafts**: `Service::draftContent` reads the text of an authority draft or of an outbox draft (the first text file of its units, bytes
  from the blob store); `LiveSyncControl::draftActionRequested(DraftAction *)` goes to the window that has the project open
  (`MainWindow::liveSyncDraftAction`); none: the dialog says to open the project. Take Over keeps the draft in the list.
  Compare writes the draft's text to a temporary `.txt` and uses `compare::compareTexts` for that one document; text that shares no
  four-word run with the document is shown as a section of its own (nothing is changed until the writer ticks it).
- **Keep hosting**: `ServiceControl::handOffHosting` (on `aboutToQuit` of a program that owns its service) stops the in-process service and
  starts `--live-sync-service`; the process reads the choice from the settings (`QB_LS_KEEP_HOSTING=1` in the suites). A program that
  starts finds the socket taken and sends `W_STOP`; only a service process (`quitWhenIdle`) answers "stopping" and ends, then the program
  hosts itself. A failed `Service::start` closes its listener and discovery again.
- Pitfall: `QB_LS5_SCREENS_FULL` is gone, the second half of the screens test always runs.

## The second audit's fixes (0.99.0)

- **Revoking a device** (AU-11): `Service::removeDevice` removes the pin and calls `setAccess(None)` for every registry entry that names the
  device; `setAccess` publishes the list (`publishAccess` keeps an old member this device never paired with only while it is in the access
  list, which `activateHost` fills from the signed list), then `HostSession::refreshRoles` (locks of a device that may not edit are
  released with `LOCK_REVOKED` "access"; a connection whose role changed is closed so that it joins again and learns its role; None gets
  `NO_ACCESS` first) and closes the direct links. `memberTrust` gives `Member` for a hosted project only to keys in its access list, so a
  removed device gets `Pairing` while the window is open. Pitfall: while the pairing window is open, any key, also a removed device's
  own reconnects, is taken for a pairing attempt and uses the window's turns (the suite closes the window first).
- **Project ids are names, not paths** (AU-14): `Registry::isUuid` (the form of `newUuid`) is checked where an id comes in: the list of a
  paired device (`fetchRemoteProjects`), `joinProject`, the registry's load and `upsert`; an id is used in `replicas/<uuid>/` and in
  `host-<uuid>.lock`. `joinProject` takes `replicas/<uuid>/<title>.quillbinder` only when it is inside the copies' folder and new or empty,
  else `<title> 2.quillbinder` and so on: the first full sync removes every file the host does not list.
- **Stop Sharing** (AU-17): `Authority::endSharing` (host only) writes and sends a last list of devices with the host alone (version + 1,
  signed; `MEMBERSHIP`, no new message type) to every member `authSend` can reach, before `stopProject` sends BYE on the same links. A
  member that takes a verified list without itself (`onMembership`, or a list with a chain in `onAuthority`) emits `sharingEnded`; it can
  no longer start an election (`mayHost` of a non-member is false, and the list is on disk, so a restart decides the same), and the
  service runs the Leave path one turn later (the message came inside the session it ends). Limit: a member that is not connected then
  is not told (the host keeps nothing); with two devices it would take over hosting of its own copy.
- **Incoming links are freed** (AU-19): `TlsServer` connects each link's `closed` to `TlsLink::deleteWhenDone` (deleted once its socket
  has flushed and closed, at the latest after 5 s: a link deleted at once took its socket with it, and the client saw HANDSHAKE_FAILED
  instead of NOT_PAIRED) and closes a Ready link without a first frame after `kFirstFrameMs` (10 s, `setFirstFrameTimeout` in a test) with
  TIMEOUT. Whoever keeps a link that came in holds a `QPointer` or is its child (the session's `ScopedLink`, the pairing session, the
  blob hub); `endPairingWith` checks a `QPointer` too, since the listener may delete the link first.

## The networking behind the failover rules (work package 10)

- **Direct links between members** (`Service::mesh*`): every device of a shared project keeps a TLS link to each other member that the
  main link (client to host) does not cover; a host, also one that was cut off, dials out too. They carry the authority's messages
  (votes, proofs, announcements: `authSend` falls back to them) and signed `PRESENCE` messages. A key that is in the signed list of a
  project gets `Trust::Member` (`memberTrust`): it may open a direct link for that project and join a project this device hosts whose
  list names it, nothing else (no project list; `route` and `meshAccept` check the project). Two links between the same pair: the one
  the lower device id opened stays, decided the same way at both ends; a test that opens a second link must send towards the device
  with the higher id, or its message is dropped with the duplicate.
- **Addresses and names** (`presenceRecord` / `onPresence`): every 3 s each device sends its addresses, port and name, signed with its
  key; the host passes the records on (with the address it saw), so clients learn each other's and a new host's address without
  discovery (`m_addrs`, used by `connectClient` and `meshDial`). Only the device itself speaks for its record (the signature), an older
  record is ignored, names lose control characters. A new name reaches the host's peers and lock table (`HostSession::renameDevice`),
  the signed list (the host publishes it again) and the registry's host name.
- **Locks**: a planned hand-over carries the table (PREPARED and COMMIT, the digest in the proof); `LockTable::adopt` keeps owner and
  lease with this epoch's generation, so editors keep their locks. A host without the table (an election, a restart: the hook
  `lockTableLost`) starts empty with a 5 s grace: re-requests that name their base revision are granted at once, other lock and edit
  requests wait in `HostSession::m_graceQueue` and are answered when it ends (before, they were refused with `HOST_BUSY`, which a window
  shows as a refusal). After an election only requests that clash with what the copy last knew to be locked wait (`setLockGrace(ms,
  held)`; nothing locked: no grace); a restarted host knows nothing, so every request waits. Pitfall: a grace for everything froze
  `ls5`'s failover, which runs on a manual clock (its first lock was never given).
- **Reunion**: an old host that meets a newer epoch makes its copy again by manifest (`livesync-replica.json` written not ready) unless
  the stored chain holds its own planned hand-over from that state (`handedOnFromHere`); decided from stored data, so a crash between
  the steps decides the same way. Pitfall found by the crash test: a copy that became host and ended right after storing ACTIVE started
  from the folder's old `livesync/state.json` (an older hosting of the same folder) with a lower seq, so its next commits were taken as
  already seen by the others; `beginHost` now starts it from its copy's state. Hosting is no longer started twice at a restart (the
  second start made a new session without the grace).
- **Test switches** (test builds only): `QB_LS_BLOCK` (a file `ls-block.txt` in the data folder lists the devices this one cannot
  reach), `QB_LS_ADDRESS`, `QB_LS_TRACE`, `QB_LS_KILL_AT=<step>` (the service process ends at a named step of the authority).
  `QB_LS_PORT`, `QB_LS_NO_DISCOVERY` and `QB_LS_PEERS` are read by the service process and, since the system test's family S-F, by
  the program's own service as well (`ServiceControl`), so that several programs on one machine are devices of their own.

## 0.99.0: the second audit's fixes (storage, start, switch, pairing)

- **Every Live Sync file in a project folder is read through `vault::readFile`** (authority, membership, ledger, recovery drafts, the
  replica's state): the folder of an encrypted project is in the vault while it is hosted or joined, so `safesave` seals them.
  A plain `QFile` read of one of them is a bug that shows only after a restart (ls5 `an encrypted project, hosted`).
- **A failed commit batch** sets `HostSession::m_broken`; a request that arrives after 30 s (clock `now()`) runs `start()` again
  (finishes or undoes the journal, reads state.json, rebuilds the log, scans the manifest) and clears it. `storageFailed(why)` /
  `storageRecovered()` become notices of the service; the clients' `problem` answers (NO_SPACE, STORAGE_FAILED, HOST_BUSY from the
  third in a row) set `Proj::storageProblem`, which shows as the state Problem until a commit goes through (ls4 and the screens).
- **A service process ends at once when the switch is off** (`LiveSyncStatusWindow.cpp`); the suites that start one set
  `QB_LS_SWITCH_ON=1` (test builds only; `livesync::switchOn()`), because they have no settings of their own.
- **Shared project, switch off, no service**: `MainWindow::liveSyncOpenWithoutService()` opens the project with a read-only
  `collab::Follower` of its own (the gate keeps every write away); it is released when the next project opens.
- **The wallet's and the keys' questions come before the service starts**: `programLiveSyncControl()` and the service process call
  `installWalletDialogs()` and `unlockSharedProjects()` first. `handOffHosting` counts the process as started only when it answers
  on the device's socket (up to 20 s).

## 0.100.0: Live Sync faults, part b (package P1b)

- **The chain's checkpoint (AU-21).** `Proof::Checkpoint` stands for the first steps of a chain: `epoch`, `host`, `baseSeq`, `baseHash` are those
  of the last step it replaces, `locksDigest` holds the running digest (`chainDigests`: step i's digest is SHA-256 of step i-1's digest and the
  step's JSON; a checkpoint's digest is the one it states), `signer` is the device that made it. `Authority::persist()` calls `compactedChain`
  when the chain is longer than `kChainCompactAbove` (800) and keeps `kChainKeep` (400) steps; the result must verify against the old chain
  first. `verifyChain` finds the oldest epoch both chains have and requires the same digest there (then the steps after it may differ: a fork
  that is being healed); steps of the new chain with a digest the trusted chain has are "known" (their signatures are not checked again). A
  chain without a trusted one (join) takes a checkpoint on its signer's word, as it takes the chain of the host it is paired with; a chain
  with no common step is refused ("another founding"), so a device that is behind the checkpoint pairs again.
- **Pairing names.** `PairingSession::setDisplayName` (the service gives the name chosen in the options); the identity's own name is the
  fallback.
- **Announced id (AU-23).** Superseded by the per-pairing keys of 0.100.0 (section "Discovery keys per pairing and the hidden device key" below).
- **Socket (AU-24).** `LocalLink::serverName` returns a path in `QStandardPaths::RuntimeLocation` (when it exists and the path is shorter than
  100 bytes), else the plain name as before; `LocalServer::listen` sets the file's rights to the owner's.
- **Snapshot titles (AU-22).** `snapshots::displayTitle` translates the two titles the host makes (context `qb::snapshots`); the project keeps
  the English title.
- **Comment marks (U-29).** `applyNoteDisplay` gives a comment with a light color a dark text (`DirectFormat::charSpec` skips notes' foreground).

## The third audit's fixes (LIVESYNC-1 to LIVESYNC-15)

- **Partial files in a sealed folder** (LIVESYNC-1): `BlobStore::partialPath` returns a path in `vault::privateFolder()/livesync-partial/<hash of the store>/` where
  `vault::seals(path(hash))`; `dropStalePartials` (host clean-up, client load) removes plain leftovers. A restart of the program starts such a transfer at 0.
- **End of sharing** (LIVESYNC-2): `Service::stopSharing` turns the outbox's pending entries into drafts (`ClientSession::pendingToDrafts`) before `stopProject`;
  `Service::drafts/draftContent/deleteDraft` also read the outbox of a registry entry that is `stopped` (a follower's). The window (`sharingEnded`) writes its
  captured change sets into the folder and leaves the gate (`Project::setFollower(nullptr)`) before its final save.
- **Socket** (LIVESYNC-3): `LocalLink::serverName` never returns a bare name on Unix: runtime folder, else `<GenericCache>/qb-ls`, else `~/.qb-ls` (0700, owner and
  not-a-link checked); `peerIsSelf` (SO_PEERCRED) is checked on accept, on connect and in `isServed`. `legacyServerName` is where 0.99.0 listened (LIVESYNC-15).
- **Checkpoint** (LIVESYNC-4): `verifyChain` compares a checkpoint's host and base state with the trusted step of its epoch and always checks its signature.
- **Not changed then**: LIVESYNC-5 and -11, done in 0.100.0 by the section "Discovery keys per pairing and the hidden device key" below. LIVESYNC-6 and -12 were
  done by the protocol version below.

## 0.100.0: no compatibility with 0.99.x (protocol version 2; LIVESYNC-6, -12)

- **One version everywhere**: `proto::kProtocol` (session messages, `"v"`), `net::kHelloVersion` (the HELLO that both sides of a TLS link send first) and
  `mdns::kDiscoveryVersion` (the TXT record's `v=`) are all 2; 0.99.x sent 1. A link whose peer's HELLO has another `"v"` ends with the code
  `PROTOCOL_VERSION` before it is Ready (`TlsLink::onFrames`); `Service::noteWireRefusal` turns it into one notice (at most every 5 minutes, not one per retry)
  and the pairing windows show it through `ServiceControl::pairingReasonText`. A discovery record of version 1 is not listed. There is no negotiation and no fallback.
- **Pairings of 0.99.x** (`PeerRecord::legacy`): a `peers.json` of file version 1 holds records without a discovery key; they are read as legacy, stay in
  the list (the Live Sync page shows "(pair again)"), are not found by `contains` / `find` (no trust) and never match an announced id. The file is
  written as version 2 and keeps the mark (`"legacy": true`); pairing the device again replaces the record. The fixed instance id is never announced
  (`Service::announcedNow`); the pairing's confirmation without a discovery key ends with `PROTOCOL_VERSION`. Kept for the same computer:
  `legacyServerName` and the W_STOP to a 0.99.0 service process (LIVESYNC-15).
- **Checkpoint** (LIVESYNC-12): the chain is shortened in `Authority::persist` as before; now every member can read a checkpoint. A device whose chain
  ends before a checkpoint cannot anchor the new chain: `Authority::onAuthority` checks the chain alone (the checkpoint's signature by a member) and emits
  `rejoinNeeded` instead of refusing an unknown device; `Service` shows a notice that the project has to be left and joined again. LIVESYNC-4's checks are unchanged.
- **Test switch**: `QB_LS_HELLO_V` sets the version of the HELLO a test build sends (a fake peer of another version; suite `v0100u`).

## 0.100.0: discovery keys per pairing and the hidden device key (LIVESYNC-11, LIVESYNC-5; wire version unchanged, 2)

0.100.0 refuses 0.99.x anyway, so the wire changed inside protocol version 2 (an earlier 0.100.0 test build and this one do not talk).

- **Keys per pairing** (LIVESYNC-11). The device has no key of its own for discovery any more (`device.json` no longer keeps `dsk`; an old one is dropped). Each
  `PairingSession` makes `myKey` (`DeviceIdentity::newDiscoveryKey`, 16 random bytes) and sends it in `PAIR_CONFIRM` with a "match" only; `PeerRecord`
  keeps `myKey` (made here, for that peer) and `discoveryKey` (the one the peer made for this device) in `peers.json` (`mykey`, `dsk`; file version 3).
  A record without both keys (0.99.x, or a 0.100.0 test build with one key for all) reads as `legacy` (pair again). The id announced for a peer is
  `announcedId(myKey, hour)` (`PeerRecord::announcedFor`); a peer finds a device with `announces(id, hour)` (its `discoveryKey`, hours -12 to +12).
  `Service::announcedNow` returns one id per non-legacy peer (a handful at most) and, while the pairing window is open, one random id of the window
  with the pairing flag; `refreshAnnouncedId` (presence timer, and whenever `peers.json` or the window changes) publishes the set with
  `Discovery::publishSet` (one mDNS instance per id; an id that is no longer announced says goodbye). Unpairing (`PeerStore::remove`) drops the record, so
  its key is no longer used for any future hour; the other peers' records are not touched, so devices that are offline need nothing. With no peers and no
  window nothing is published.
- **Throwaway certificate** (LIVESYNC-5). `TlsLink` makes a new ECDSA P-256 key and certificate for each connection (`Impl::ephemeral`); the TLS handshake
  accepts any well formed self-signed certificate and trusts nothing by it. The device key signs inside the channel (`TlsLink.h` has the sequence):
  KNOCK (client; HMAC of the exporter `key_material_export("QB-LS-CHANNEL-1")` under each secret it shares with the server, or `pair:true`), the server's ID
  (public key + signature over `QB-LS-ID-S1 || binding`), the client's ID (signature over `QB-LS-ID-C1 || binding || server pin`), then the HELLO
  as before. The exporter differs in every TLS session, so a proof cannot be replayed or relayed. A signature that does not verify ends the link with
  `IDENTITY_MISMATCH`. A server answers a knock that no secret fits (or `pair` with the window closed) with `NOT_PAIRED` and shows nothing.
- **Secrets** (`TrustPolicy::knockKeys`). A pairing's secret is `pairSecret(myKey, discoveryKey)` (a hash of the two keys in sorted order: both sides
  get the same). Devices of one project that never paired with each other knock with `pinSecret(pin of the server)`; a server accepts it for anyone
  (`Service::memberTrust` adds the secret of its own pin) and then decides by the client's proved key (membership). So a device is shown only to
  a device that knows a secret: a pairing's key, or its pin. **Limit**: a device that knows the pin (a removed member of a shared project, that never paired)
  can still make a server show itself; the pin identifies the device anyway. A secret of a pairing belongs to that peer's pin: a link whose proved key is
  another is refused (`claimedPin`).
- **Pairing**: the client has no secret, it sends `pair:true`; a server whose window is open (`TrustPolicy::pairingOpen`) shows its key, then the guest
  shows its own. The key of a device is thus shown to anyone who asks only while the writer has opened the window (a deliberate, two-minute act), because the
  codes are made from both keys. The code comparison is unchanged.
- **Test hooks**: `TlsLink::setNoKnockForTest`, `setForgedProofForTest`, `tlsPeerCertificate`; `PeerRecord::makeKeys` for a pair of records. Suite `v0100u`
  (per-peer keys, announced ids, a raw client sees only a throwaway certificate, a forged proof, pairing over TLS) and `v0100b` (pairing keys).
