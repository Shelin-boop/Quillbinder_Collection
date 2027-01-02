# Changes

What each version of Quillbinder brought, in short. The user manual (`docs/manual.md`, Help > User
Manual in the program) describes every function.

## 0.116.0 beta (Android)

- **Your NAS server is the main host of every project that you put on it, until you decide otherwise.** While the server is off or being updated, another of your devices stands in, and you go on writing. As soon as the server is there again and has everything that was written
  meanwhile, it gets the project back: in the next short pause in your typing, a few seconds later, even after a week. Before, it took a minute, and sometimes another device had to be on. You need not close anything, and your other devices can stay off.
- **Who Appears Where shows every scene of your book with its characters and places.** {{APP}} finds the names from your character and place sheets in the text by itself. **Project > Who Appears Where** opens a table with the scenes from top to bottom and the names from left to right, and it
  follows while you write.
- **The Plot Grid shows all threads of your story side by side.** **Project > Plot Grid** has a column for each plot line and a row for each scene, and in each cell a short note on what happens there for this line. Click and type, or write in the panel with a pen or a finger.
- **The Story Timeline shows your scenes in the order in which they happen.** **Project > Story Timeline** has one row for each character, each place, or each plot line. Looks back, looks ahead, and gaps are marked, with their length.
- **The books of a series can share their characters, places, and things.** You change a sheet in one book, and the other books take it over when you open them. **Project > Series...** starts a series with the open book or joins one, and a list shows what happens to every sheet before anything does.
- **Read your book as finished pages, and mark what is to be done.** **Project > Revision Pass** shows the book as it would be printed. Mark passages with the pen (a line under, through, or beside the words, or a ring around them), the mouse, or a finger. Each
  mark has a kind (Mark, Rewrite, Cut, Check, Idea) and can have a note, typed or written by hand. The text is never changed by a mark.
- **Every mark becomes an item on a to-do list.** The list stands beside the pages and in the inspector (**Project > Revision To-Do List**). A click on an item shows its passage in the editor, and **Done, Next** takes you through the book. The marked passages have the color
  of their kind in the text while the list is in front.
- **The welcome project shows every function, with a small story to try it on.** Its tour has a page for each, 41 instead of 22, and "The Ferry of Ashvale" comes with characters, plot lines, dates, earlier versions, and marks, so that the new views show something at once. **Help > Welcome Project** and **Make a Fresh Copy** bring it. On a tablet its pages say what to do with a finger and a pen.
- **The server takes a project over alone when the device that stood in is gone without a word.** When your PC is switched off, out of battery, or asleep while it hosts the project, the server goes on with it after two minutes. Before, with three or more devices, a second
  one had to be on. What was still on the PC arrives when it is on again: a text changed on one side is taken over, and one changed on both sides becomes a question with both versions.
- **Transfer Hosting... on a device counts for good, as on the server's page.** The device that you choose keeps the project, also when the server is there, until you choose the server again. The window says so for a project on a server, and fits a tablet that is held upright.
- **When you stop the server, it hands a project to the next device that answers.** Before, it asked only the first one in the order. When that was a PC that was asleep or had just been switched off, the tablet in your hands did not become the host: it went on alone, and your other devices did not see its changes before the server was there again.
- **These rules need {{APP}} 0.116 on your devices and on the server.** Older devices and servers, from 0.113 on, go on working with new ones as before: a PC with 0.115 gives the project back after about a minute.
- **A device that hosted a project for a while gives it back to your NAS server again.** When {{APP}} was open on the PC while the server was switched off, or its locks were closed, and no other device was there, the PC tried again and again to be made the host. If it
  hosted the project later, those old tries kept it from giving the project back, for good and without a word: the server only followed, and closing {{APP}} showed "Close and Stop Hosting" each time. A project in that state is put right by the update. No text was lost by it.
- **The server's page says when the device that hosts a project cannot be reached.** A few seconds after that device was switched off, the page said again that it hosts the project and that "The copy here is up to date".
- **A device that is alone no longer tries every 15 seconds to be made the host.** It waits until another device is there that can agree. A NAS whose PC is switched off no longer writes to its drives for it all night.
- **You see who has been missing for long.** An absence of five scenes or more is marked in yellow, with its length. You set how long is long, and can count in chapters: who was missing for ten chapters?
- **A click on a cell shows the passages, and you correct what was found.** Somebody is only mentioned, is not there at all, or is there although the text never names them. For each name you choose what counts: a nickname, "the captain", or not the word "Rose". No word of your text is changed by it.
- **You see which thread was dropped, and where it comes back.** A plot line that is silent for long is marked in yellow, with the number of scenes.
- **It tells you when somebody is in two places at the same time.** The two scenes get a yellow frame, and you say whether that is right.
- **The timeline counts days as your story does.** Day 1, day 2, ..., real dates with the days of the week, or a calendar of your own with its own months, weekdays, and length of a day.
- **The three tables belong to the project.** They travel with Live Sync and the NAS server, are in every backup, and are encrypted in an encrypted project. They also work with a project in Scrivener format. Notes that two devices wrote in the same place while they were apart are both kept.
- **On the tablet the three tables use the whole width.** When it is held upright, the details are below the table. A second tap on a cell opens it for writing, and what you type is kept when Android puts {{APP}} away.
- **Each book of a series adds what is different in it.** "Lost her left arm" stands in a line of its own at the top of the sheet, every book shows it, and only its own book changes it. A single field can have another value in one book, too: the small mark beside the field changes that.
- **Two books that change the same field both keep their text.** The mark beside the field shows two versions, and you choose one, or keep both texts one after the other. Earlier values of a field can be brought back.
- **A book of a series stays whole without the other books.** Every book holds complete sheets of its own, in its project folder and in its backups. Another book that is missing, locked, damaged, or only on another device changes nothing in it, and no book writes into another one. It works in the folder of a sync program, with Live Sync,
  with a NAS server, and with encrypted projects.
- **A mark stays at its passage when you rewrite the text around it.** It also follows a passage into another document, and an item whose words are gone says so instead of disappearing. Marks belong to the project: they are in its backups, are encrypted with it, and travel
  with Live Sync.
- **On the tablet the note of a mark stands above the on-screen keyboard.** It is kept while you type it, also when Android puts {{APP}} away. Two fingers make the pages larger, one finger turns them, and Android's Back closes one thing after the other.
- **The downloads have the same kind of name on every system.** Version, system, and, where a file is not the program itself, what it is: *Quillbinder-0.116.0-Linux.AppImage*, *Quillbinder-0.116.0-Windows.exe*, *Quillbinder-0.116.0-Android.apk*, *Quillbinder-0.116.0-Linux-Sync-Server.tar.gz*,
  *Quillbinder-0.116.0-Linux-NAS-Server.tar.gz*, and the translation server for Linux and for Windows. The word "beta" stands on the release page and in the program, no longer in the names. **Check for Updates** in earlier versions finds the new files.
- **The setup text for the NAS names the right version of the server.** **Help > NAS Server and Encryption Guide** on a tablet hands out the text for the Docker app. In 0.114 and 0.115 that text still asked for server 0.113. If you set up your server with it, write `0.116` at the end of the line that begins with `image:` and press **Deploy** again.
- **A long status fits on its card.** On the corkboard, a long status stamped across a card was cut off at both ends. Now it gets a little smaller.
- **Two devices that save the same thing in the same moment both keep what they wrote.** When the device that hosts a shared project saved a sheet of a character, for example, just as another device's version of the same sheet came in, its own version could take the place of the other one
  without a word. That was a matter of less than a second and very rare; it was so since 0.111. Now you are asked which one stands, as you are when the two devices were apart, and in the three tables of the story both notes are there. The text of a document was safe: only one device writes in it at a time.
- **A word typed into a list stays as you type it.** Some fields offer a list and also take a word of your own: the time of a scene, a choice in a character sheet, the font. On a tablet, such a field added the end of a word from the list and then put your next letters in front of it: "Evening", typed letter
  by letter, became a mixture of both. Now the added end is marked, and your next letter takes its place, as on a computer.
- **When the pen is put away, your fingers write and turn pages again.** While a pen is near, {{APP}} takes a finger for the hand that holds it: in handwriting it scrolls instead of writing. A pen that was lifted and taken away at once counted as near until you used it
  again. Now it is gone when it leaves the screen, and half a minute later (your choice) one finger writes.
- **On a tablet you can drag the cards of the corkboard, and lines of a list to another place.** Only documents in the binder and in the outliner could be dragged there; with everything else a finger, a pen, or a mouse did nothing: cards, words of a text, a scene for the timeline, a list that you put into your own order. Rest a finger on it for a
  moment, then move it; with a pen or a mouse move it at once. What you drag into another app stays in {{APP}}, too.

## 0.115.0 beta (Android)

- **The NAS server gets a project back also when a file in the project's folder was changed from outside.** After an update to 0.114, one foreign or older file in the folder, for example a copy made by OneDrive, was enough: the PC kept hosting for good, and the
  server only followed. Now the two compare their files, a text that differs becomes a question with both versions, and the server hosts again. It needs {{APP}} 0.115 on the server. No text was lost by it.
- **Closing {{APP}} hands the project over to your server without a question.** When your device hosts a project and your NAS server is connected, the server takes the hosting over at that moment, with the last words you typed, and your other devices go on at once.
  The question "Close and Stop Hosting" comes only when no server is connected, or when it does not answer.
- **Other locks for the encrypted projects on the NAS need a yes on one of your allowed devices.** Before, the password of the server's page was enough while the locks were open: somebody who knew it could let in a device of their own. Now the page waits after **Change the Locks**, and
  {{APP}} asks on the devices that the locks allow so far; the question names every new device. A no, or no answer within ten minutes, changes nothing. The device that says yes needs version 0.115.
- **You are not locked out when none of your allowed devices is left.** **No Allowed Device Is Left...** on the server's page sets the encrypted projects aside, with their locks and still encrypted, and you set up new locks with the devices that you have now. Nothing is deleted.
- **A sync server for Live Sync over the internet can ask for a user name and a password.** Whoever sets the server up chooses: only people with a login, or everyone. The set-up on the server asks for it, and one short command each adds a person, gives a new
  password, shuts a person out, or opens the server to everyone and closes it again (`sudo quillbinder-relay --add-user anna`). In {{APP}} the two fields **User name** and **Password** are under the server's address in **File > Options > Live Sync**; leave them empty for an open server. The
  password itself is kept nowhere, neither on the server nor on your device.
- **Servers and devices with a server code go on working as they are.** A server gets users only when you add them, and until you end its old code, both let devices in. A device with version 0.114 or older uses a server with logins by pasting the server code.
- **The sync server is always typed in by hand.** The choice **QB official connecting server** and its **Legal Notice** are gone from the Live Sync page. The open server *quillbinder.net* stays, without a password: type its address into **Sync server**. A device that used it stays connected,
  and has the address in the field.
- **A project's own sync server takes the same three fields.** **Sync Server...** in the inspector's Live Sync tab has the choice **A server of its own**, for an address, a user name, and a password, or a server code.
- **The Live Sync page says why a server refuses this device.** Before, the line changed to "does not answer" after 20 seconds, also when the server had asked for a login or refused it.
- **Check and Clean Up works for a shared project in the folder of OneDrive or another sync program.** Version 0.114 refused with "Take it out of that folder first", also while that program was switched off. If the sync program brings back a file that was put aside, the **Overview** says so, no text is lost by it, and
  the next cleanup takes the file away once more.
- **A shared project can stay in the folder of a sync program.** No window warns about the place any more, and {{APP}} no longer advises you to move the project. A window still tells you when another program changed something in the project's folder.
- **A joined project that cannot be opened any more can be left and joined again.** The folder of its copy was gone, its files were damaged, or no key on the device opened them: then the project could neither be opened nor joined once more. **Join a Project...** lists such a copy now, with
  what is wrong with it and **Leave...**. Nothing in its folder is deleted, and what was not sent yet is kept as a recovery draft.
- **A device that you allow later goes on in the copy that it has.** It concerns encrypted projects from before 0.113 on the NAS: a device that had joined such a project before you ticked it could not use its copy, and had to join a second time.
- **Two snapshots that two devices take at the same moment both keep their titles.** When the devices were not connected with each other, one of the two titles was lost. The texts were always complete.
- **The two color buttons of the format bar show the color of your text.** The bar under the letter *T* and under the pen shows the color at the cursor or of the selection. Before, it showed the color that the next click would apply, so black text could stand
  beside a green bar. A click on a button opens the colors, with the one used last in front, also for a finger or a pen on a tablet. The buttons color the notes of a mind map, too, and follow a change of the theme at once.
- **Projects that you are done with can be taken off the list of encrypted projects.** **File > Options > Encryption** has the button **Remove From the List...**. Only the entry goes: the project, its backups, and the key on this device stay, and the project
  comes back into the list when you open it.
- **The words of a recovery sheet are accepted as they come out of a PDF.** Some fonts join letters such as *ff* and *fi* into one sign, and a word copied from a sheet that a computer had saved as a PDF was then refused. {{APP}} accepts such words now. (A tablet
  does not print the sheet; computers write every letter of new sheets by itself since 0.115.0.)
- **The table of contents of a Word file names the chapters at once.** Word asks on opening whether it may update the fields. After **No** only a note stood there. Now the names of the chapters stand there, each a link to its place in the text, and the page numbers come with **Yes** as before.
  The entries no longer have the indent of a paragraph, and the name of the book on its title page is no longer taken for a chapter.
- **On a tablet held upright, a window with a long text shows every line.** In a question that names several devices, for example, lines could be cut off.

## 0.114.0 beta (Android)

- **Encrypted projects and their backups are much smaller.** Their files are packed before they are encrypted. A test project of 5.4 MB in a backup takes 2.2 MB now, about as much as without encryption. Files from before are opened as ever and get smaller when they are saved the next
  time. Version 0.113 reads the new files, too.
- **The fonts of a project lie once beside its backups, and not in every one of them.** They are in the folder *Quillbinder fonts #K7T2M* (with the project's ID) in the backup folder, encrypted when the project is. **Restore From Backup** and **Decrypt a Project...** put them back.
  **Back Up To...** still has everything in one file.
- **No backup is made by itself when nothing has changed since the last one.** It is made all the same when that last one is gone, damaged, or incomplete. **Back Up Now** always makes one.
- **An older file from a sync program no longer replaces what you wrote.** When a shared project lay in a folder that OneDrive, Syncthing, or another sync program keeps in step, an older text that came back there was taken for the newest one, and the next sentence replaced the newer text on every
  device. Live Sync now knows which files it wrote itself: the newest text stays or comes back, and a text that it does not know becomes a question with both versions. A window tells you when such a program changed something there, and how to get the project out of its folder.
- **The folder of a shared project can be moved.** {{APP}} asks when you open it at its new place, and **Go On Sharing From Here** takes up the sharing there. Before, it opened as a project of its own without a word, and nothing you wrote there reached your other devices. A copy that you made by
  hand is recognized, too.
- **A project can be shared and put on the server again after you set up a device anew.** {{APP}} took the device's own earlier setup for another device and refused with "Another device shares this project from this same folder". Now it asks: the window names the device and the day, and
  **It Is Not Shared Any More** puts aside what the earlier sharing left in the project's folder. No text is changed or deleted.
- **The switches and the sync server of Live Sync stay as you set them.** When **File > Options** was set to **This project**, **OK** put them back to what they were when the project was opened.
- **Project > Check and Clean Up... finds the sentences that stand only in an old copy.** It compares the open project with its snapshots, its backups, and everything that was put aside, and lists each passage that is nowhere in the project any more, with the document and the day. You
  never have to look through old copies by hand. A passage that you moved, or only wrote in other words, is not in the way.
- **The same window shows what takes up space, in the project and beside it.** It lists pictures that no text shows, copies made by a sync program, old window layouts, and every backup of the project, also those with an earlier title, from another device, or from before the encryption.
  It also says which files cannot be read. **It first only looks and changes nothing.** You can let it look in another folder, too, for example the one on your NAS.
- **A project and its backups can be made small again, and no sentence is lost.** **Clean Up...** in the same window suggests what goes: pictures that nothing uses, old copies, backups that nobody needs, and snapshots, if you want that. Before a file goes, a backup is made and
  compared with the project, and every sentence that stands only in an old copy goes into the project's own collection, **Old Passages**, where you can search it. At the end everything is read once more; one missing sentence, and all files go back by themselves.
- **A cleanup can be undone for 30 days.** The files lie in a folder beside the backups. **Undo the Cleanup...** brings them back, **Delete for Good...** makes the space free, and after 30 days the program asks. Without your answer nothing is deleted.
- **You can check and clean up a project without opening it first.** **File > Check and Clean Up a Project...**, or the button beside **Open** in the start window: choose the project, and the window comes at once. When an encrypted project does not open on this device by itself, the six words are asked for right there.
- **It says everywhere that the six words are the password.** Kleopatra and GnuPG ask for a "password" and cannot know that they mean the six words of the recovery sheet. The sheet, the README in every backup, **Help > Encryption of Projects**, and the manual say it now: all six in one line, in small letters, with
  one space between them. A project that gets its key or a new recovery sheet with this version tells it in that window as well.
- **A project that you save under a new name is shared by nobody.** **Save As** and the copies under **File > Export** took the marks of Live Sync along, so the new project was refused by **Share** and **Put on the Server**.
- **A full drive no longer keeps a new document from your other devices.** It took three things at once: a device was switched off or ended in the middle of taking in changes, it started again with a full drive, and you made a document on it then.
  The document left the binder, and its words were kept only as a draft. Now the device compares everything once more as soon as there is room.
- **A document no longer stays "being edited on" a device that has closed the project.** It could happen when the project was closed there within a few seconds after the connection to the other devices had come back. They could not write in that document until the program on the first device ended.
- **An encrypted file of one rare size is no longer called damaged.** Of 32,768 sizes there was one, for files of more than 32 kB, that {{APP}} encrypted without a fault and then refused with "The file is damaged or was changed after it was encrypted", in every version since 0.99.0.
  Nothing in such a file was lost: this version opens it, and GnuPG always did. It writes no file of that size any more, so that earlier versions can read all of its files.
- **The encryption library has its security fix on Android now, too.** It is the fix of CVE-2026-144690 (a hole in the check of damaged encrypted data by the library RNP). The list of version 0.102.0 said so already, but the build of the app had left it out.
- **The icons beside the state of Live Sync keep their place.** They moved whenever the word in front of them changed, at every pause while you write. Where the binder is too narrow for a long word, it ends in "...", and the tool tip shows it whole.
- **There is one place for the AI models and voices.** **File > Options > General > AI Models** has the whole list, with **Download**, **From Folder...** and **Remove**. The page of each function has one line with one button **Download**, and the progress is shown there. The extra windows
  "AI Models", "All AI Models" and "Install Handwriting" are gone, and with them the window that could open behind the options, where nothing could be pressed.
- **The engines of the AI functions are parts of the program.** There is no **Install the Engine**, **Install Again** or **Install from File...** any more. When an engine is missing or damaged, the app puts it back by itself, from its own files and without a
  connection. **Repair Parts** in the Add-on Manager includes the engines, too.
- **The Add-on Manager shows what counts.** It has one list, **Parts of the Program**, with a tick for each, and a second one only when you have add-ons by others. **Open Folder** and the menu command **Install Update or Add-on...** are gone; **Install From File...** in the Add-on
  Manager installs an add-on that somebody else made.
- **A model file of your own for speech transcription can be used on a tablet.** The part that this needs, **Transcription Model**, was missing in the app until now. It is with the AI models: **Transcription Model...**.
- **The app starts with less work.** At every start it copied the engines of the AI functions out of the app and threw the copies away again. Now it does that only once, after the app was installed or updated.
- **The message about a sound or video file that a tablet cannot play tells what helps.** It named an add-on that no tablet can use. Now it says that the file has to be converted.
- **The message about new parts after an update is gone.** The window still comes when a part could not be installed, or when an update did not start.
- **Read Aloud fetches missing voices by itself.** The voices of Qwen3-TTS are a small download of their own for each language, and they came only for one language. When they were missing, nothing was read and no speed was measured, and the page still said "Ready". Now they come when you open
  **File > Options > Read Aloud**, choose another model or language, or press **Play**. The page says what is missing, on its way, or could not be fetched.
- **Read Aloud starts with the language of the program.** Before, the number format of the device decided it, so an English program on a German tablet fetched the German voices. If you have read before, your language stays as it was.
- **The new button Measure starts the speed test of Read Aloud at any time.** The line **Model speed** says why there is no figure yet, and a normal reading measures the speed by the way. With **Automatic** the program chooses the voice model by this figure.
- **Some commands moved, and some went.** **Transcription Model...** is with the AI models now. **Show Format Bar** is only under **View > Toolbars**. **Move Old Backups Into the Backup Folder...** is in the menu only when there are such backups. The page **Extras > Add-ons and Plugins** is gone,
  and what it told is in **System Information**. The menu **Playback > Decoding**, which offered one choice, is gone.
- **Speech Transcription stays in the menu when it is switched off.** **Edit > Writing Tools > Speech Transcription...** then says so and leads to the Add-on Manager, as the Translation Helper does. On a tablet the command was simply gone.
- **Texts say what is true today.** The program, the manual, the quick start guide and the welcome project no longer speak of eleven languages, of add-ons that you have to install, or of buttons that are gone. The manual names the sound and video formats that a tablet plays.
- **Two tablets notice each other in a synced folder.** When a project lies in a folder that a sync program such as OneDrive or Syncthing carries, {{APP}} warns you when it is open on another device. Between two tablets there was no such warning, because
  they could not tell each other's lock from their own. Projects shared by Live Sync or on the NAS server were not affected.
- **The six words of a recovery sheet are in no picture of the screen.** While the sheet is open, or a window in which you type its words, Android makes no screenshot and no recording of {{APP}}, and the list of recent apps shows an empty page in its
  place. When the window is closed, everything is as before.
- **A tablet is called "Android Device" and no longer "localhost".** Android gives every device the name "localhost", and your other devices and the NAS server showed that name. A tablet that is still called "localhost" gets the new name by itself; a name
  that you typed stays. You can change it under **File > Options > Live Sync > This device's name**, for example when you have two tablets.

## 0.113.0 beta (Android)

- **Every encrypted project has a key of its own.** Somebody who gets the key to one project cannot read your others. Your devices keep the keys by themselves; there is no passphrase to type and no key folder to carry on a USB stick
  any more. Tick **Encrypted project** under **File > Options > Encryption**, and that is all, except for the sheet:
- **Every encrypted project has a recovery sheet of its own.** It is one page that you write by hand, with the project's name and number and six words that the program chooses. (On a PC it can be printed. A tablet can print only into a PDF file, and there the words would lie readable in a folder.) The words open the project and every backup of it, also when all your devices are gone, and
  they are kept nowhere else. Before anything is encrypted, you type two of them back. There is no general recovery key any more. The list under **File > Options > Encryption** shows for every project when its sheet was made and when you last tested its words.
  **Test the Words...** says whether a sheet is right without changing anything. **New Recovery Words...** makes a new sheet when the old one is lost or somebody has seen it.
- **Every device that uses such a project needs 0.113.** A project that you have not changed over works with 0.112 as before.
- **Letting in one more device needs no copying of keys.** Choose **Join a Project...** on the tablet, and the PC asks whether the tablet may open this project. Press **Allow**, and the key goes over by itself, at home or over the internet. Two devices that have never
  met show the same six digits first. A device without Live Sync asks for the six words once.
- **Projects from before 0.113 open as before.** When you want to give one a key and a sheet of its own, press **Change Over...**. {{APP}} puts a complete copy of the old version aside, makes a backup and opens it again, encrypts every
  file anew, and compares every file with the old version. At the end it names the folder with the backup. The old version stays until you delete it yourself. Keep your USB stick and your paper for the old backups.
- **A backup from anywhere can be opened, with nothing but its sheet.** **File > Back Up > Restore From Backup...** has the button **Another Backup File...** for a backup that is not in its list, and it also works when no project is open. The program
  asks for the six words when the device has no access to the project.
- **Help > Encryption of Projects explains it all on one page, and it can decrypt a project for you.** **Decrypt a Project...** makes a copy of an encrypted project or backup that everybody can read. You choose the project's folder, or a backup,
  and where the copy goes; the program finds the files by itself. On a device without access, the six words open it, and for a project from before 0.113 its key file and passphrase. The project itself stays as it is. When Android ends {{APP}} in the
  middle of it, the next start takes the unfinished copy away. The page and the README in every
  encrypted backup also have the commands that decrypt a whole project on a computer, without {{APP}}.
- **The line that you write in is no longer behind the on-screen keyboard.** {{APP}} took the keyboard to begin lower on the screen than it does, by the height of the tablet's status bar. So the last line above the keyboard, often the one
  that you were writing, and the last words of a list of suggestions could be hidden.
- **Only your own devices let others in.** For somebody else's device you can tick **May let in others**. **Devices...** shows who has access to a project, and **Remove** takes it away: the project gets a new key, your other devices get it by themselves, and
  your sheets stay valid. What a device has already read or copied, nobody can take back.
- **The NAS server is one device among others.** It gets the keys only of the projects that you put on it, and only while its locks are open. **Put on the Server...** does not encrypt the files anew any more. When a project leaves the server, it gets
  a new key. A tick on the page **Change the Locks...** now only means that this device may open the locks.
- **A window that you write in stands above the on-screen keyboard.** The keyboard covers about half of a tablet's screen, and in small windows (the six words, a passphrase, a name) the buttons were behind it. Such a window now goes up
  as a whole, with its buttons, when there is room for it. A taller window with a page that scrolls gets lower while the keyboard is open.
- **The program goes on while it decrypts a backup.** With a large backup it stood still until that was done, behind an empty window, and the window stayed in front until the whole work was over. In **Change Over...** the **Cancel** was behind it.
  Now the window says what happens, and goes as soon as the backup is decrypted.
- **The menus and the toolbars stay on the screen while the on-screen keyboard is open.** With a text of about ten lines, a tap into the text moved the whole window up, and its upper part was gone until you closed the keyboard. When you came
  back into the text from a field in the lower half of the screen, the line that you write in could be hidden.
- **The document's notes are no longer behind the on-screen keyboard.** With the tablet held wide, the notes in the inspector and the lower one of two editors lay behind the keyboard, and you did not see what you wrote. Now the window goes up for
  them, and it comes down again when you go back to the text or close the keyboard.
- **A tap is no longer lost while the window comes down.** When you wrote in a field for which the window had gone up, and then tapped somewhere else, the window came down under your finger, and the tap did nothing or chose the wrong thing.
- **A submenu no longer closes just before your tap.** With the pen or the mouse, a submenu could close by itself about a second after it had opened, when the pointer was just passing beside the menus or over the next entry. The tap then did
  nothing, or the next entry's submenu had come in its place and the tap chose from that one. An old fault; it touched no text.
- **A question about a project's access comes only while {{APP}} is in front.** One that comes while you use another app is asked when you come back. After **Later** it waits in the menu of the Live Sync button.
- **A project goes back to the server by itself, also when you wrote just before it stopped.** When the server stopped within two seconds after a change in an encrypted project, your device went on as the host, and the project did not go
  back to the server until you wrote something. No text was lost by it.
- **A device whose access was taken away reads why it cannot write any more.** It showed only the word NO_ACCESS above the text. The other reasons for which a shared project stops are sentences now, too. A device that still has 0.112 reads that a project with a key of its own needs 0.113.
- **A device can join a shared project also when the system does not tell the free space of its drive.** Such a drive was taken for a full one. When there really is too little room, the line above the text says so now.
- **In a shared document the cursor stays where you put it.** When another device had just written in a document and you went on writing there, your letters landed at the end of the text and not at the cursor. The cursor, the selection, and the view stay at the same words now, also
  when the other device put something in or took something out before them. No text was lost by it.
- **A letter typed in the moment in which a device meets a new host stays.** The host refused the document then, because it did not know the device yet.
- **A connection that ends at the wrong moment no longer ends the program.** That could happen while {{APP}} waited for the tablet's key store at the first need of its key. No text was lost by it.
- **A hand-over of hosting that did not come about no longer stops the next ones.** When a device was switched off just as it was to host a project, every later hand-over was refused: **Transfer Hosting...** did
  nothing, and a project did not go back to the server by itself. No text was lost by it. (Linux 0.112.1.)
- **A device that reads a project of the server with a key of its own keeps it when the project leaves the server.** (Linux 0.112.1.)

## 0.112.0 beta (Android)

- **Encrypted projects can go on your NAS.** The server hosts them and backs them up like the others, and they stay encrypted there. It can read them
  only while its **locks** are open, and what opens them is not on the NAS: **your own devices** (one of them, once after each start of the
  server; at home it happens by itself), a **key file** on another device of your home network (a router with a USB stick, for example), a **token**,
  or any of them together. A stolen NAS then shows nobody your texts. You set it up on the server's page, under **Encrypted Projects**; after that, **Put on the
  Server...** works for encrypted projects as well. When a lock is lost, an **Emergency Opening** asks one of your devices.
- **The token** is a small ESP32-C3 board on a USB charger in your home network. While it answers, its lock is open; pull it out, and ten minutes later the
  encrypted projects on the server are locked. Its program is one text for the Arduino IDE. At its first start the token opens a Wi-Fi of its own with a page on
  which you choose yours; after that the page is switched off. The manual tells how to make one (section 21).
- **While the locks are closed,** nothing stops: your devices go on with the project among themselves, and the server catches up when it opens. When the
  key file or the token is gone for ten minutes, the server closes the encrypted projects by itself.
- **On a tablet** the server's questions come when Quillbinder is in front: Android stops an app that is put away. A question that came meanwhile is asked at the return.
- **Every device that uses an encrypted project on a server needs 0.112.0.** A device with 0.111 is told so and keeps what it has. For all other
  projects 0.111 and 0.112 work together. For the container on the NAS, take the new compose text (two new lines keep the server's keys out of the swap file).
- **Shared encrypted projects: two devices that were apart come together again.** In 0.111.0 a device that had been away from the host could not read
  the host's project file when an encrypted project had been changed meanwhile. The two did not come together, and each went on for itself, with a message. No text was
  lost by it. Projects that are not encrypted never had this fault. Update all devices, and they come together by themselves.
- **What Live Sync and the encrypted backups need for a moment on the disk is never plain text there.** A transfer that is not whole yet, and the ZIP file an
  encrypted backup is made of, are encrypted with a key that only the running program knows.
- **Live Sync: back sooner after a break.** A device that has several addresses (its own network, a VPN, a container's network) could be called at one
  that leads nowhere, although another one had worked a moment before. Then the others stood without a connection for ten seconds or more. Now the address
  that worked last is called first. No text was lost by it.
- **A large backup no longer holds up your writing.** In an encrypted project the window could stand still for some seconds while a large encrypted backup
  was checked.
- **Backups are faster** (the writer's question of 2026-12-28: why does a backup of 3 MB take five seconds on Windows?). A project is made of hundreds of small files.
  They were read one after the other, each was opened twice, and a virus scanner makes a program wait at every file it has not looked into yet. Now
  several files are read and packed at the same time, and each is opened once: about half the time on a Windows test computer. Everything that keeps a backup safe is as before: your text is saved first, the finished
  backup is read back and checked in full, it gets into the backup folder in one step, and older backups go last.
- **A file that cannot be read no longer keeps the whole backup from being made.** When a file could be opened but not read to its end (a synced folder's file that is not
  on this computer, for example), there was no backup at all, only a message. Now the rest is saved, the backup is named "(incomplete)", the message names the
  file, and older backups stay, as it already was for a file that cannot be opened. A file that another program writes on while the backup is made no longer
  stops it either. When a drive gets full in the middle, the message says so; it said "Unknown error".
- **Encrypted projects keep their names.** Each of them was called "project" on your other devices, in the lists of Live Sync, and on every device among the
  recent projects and under **File > Open Recent**, so two of them could not be told apart. There, a project that was encrypted later also stood twice.
- **PDF: no empty space below a picture.** When a compile format has a line spacing of more than one line, the space was taken of the picture's height, too: at
  1.25 lines a quarter of it stayed empty below the picture. Now the picture's line gets the same space as a line of text, as in the Word file.
- **A device that knows a server with locks starts Live Sync by itself,** a moment after Quillbinder. Otherwise it still waits until you use it.
- **Letting a device in on the server** is described the way it looks: the list on the device shows the server by its address, not by its name, until
  the device is let in. The server's page now says so and names the address.
- **The papers of a project, together in one window** (the writer's report of 2026-12-28). The pages on the screen, compiled files, and the printer each
  have a paper of their own, because they can differ: a book in A5, for example, and a printer that can only do A4. Nothing said so, and one of
  the three was hard to find. **File > Paper Size and Margins...** now shows all three in rows that say what each paper is for. **Same paper for
  all three** sets them in one step. Each paper is still set in its own place, and it is the same setting there: the pages on the screen under
  **File > Options > Appearance > Main Editor** (before: **View > Text Editing > Page Size and Margins**), compiled files in the **Compile** window
  under **Paper** (new), the printer under **Print Settings**. The window for a new project asks for the **Paper** and sets all three. The margins of
  compiled files come from the compile format as before, and a format with a size of its own, such as the paperback, keeps it until you choose another one.
  **Projects you already have** look, print, and compile exactly as before until you change something.
- **Compiled Word files open in Word without a message.** Word said that it had found "unreadable content" and offered to repair the file
  (reported by the writer on 2026-12-28). The definition of the numbered lists, which stands in every Word file, also in one without a list, had
  values in it that Word cannot read; LibreOffice passed over them. For the same reason numbered lists showed 720 and 1440 in place of 1 and a.
  Every level now has its own number and its own indent.
- **Word files: two more faults of the same kind.** A web link or a picture in a footnote led nowhere in the file, which Word does not read
  either. A comment whose words have a footnote in the middle was put into the file twice under one number; it is one comment now, and a
  comment that really stands at two places is there at both.
- **Compile: page 1 is the first page of the text.** The title page, the front matter, and the table of contents are no longer counted and have no
  header and footer. If you like, they are numbered i, ii, iii, or counted as before (**Pages before the text** on the Page page of a compile format). This
  holds for the PDF and the Word file, and for the formats you have. A format with another first page number than 1 keeps counting as it did.
- **Compile: headers and footers can be mirrored, like the margins.** The new list **Header and footer** has **Mirrored: inside and outside**: with
  `<$p>` in **Footer outside**, the page number stands on the right of right-hand pages and on the left of left-hand pages.
- **Compile: headers and footers of the Word file stay in the margins.** With small margins (less than about 17 mm) they pushed the text down or up.
  Now they stand in the middle of the margin, as in the PDF, and have the size that the format says.
- **Compile: the table of contents of a Word file has a page of its own.** It stood on the first page of the first chapter.
- **Compile: placeholders in the left and right footer are filled in.** `<$author>` or `<$projecttitle>` stood there as typed.
- **PDFs and prints made on a tablet have the right measures.** Pictures were a third too large in them, and so were fixed line heights, tab stops, and the
  lines and spaces of tables: Android counts 72 pixels to an inch, a PC 96, and Quillbinder took the PC's number. Text, margins, and indents were right,
  and so were Word files and E-books.
- **Page View on a tablet shows the same pages as on a PC.** The letters were a quarter too small for the sheet there, for the same reason, so a page held
  more text and the page numbers were others. Now a text of 12 points on a sheet of A4 looks as it does on paper and on your PC, and is larger on the tablet's
  screen than before; the zoom makes sheet and letters smaller or larger together. Without Page View nothing changes, and no text is changed by it.
- **The window of a compile format** has no empty strip beside its list any more, so its pages fit a tablet that is held upright, in German as well.
- **The Translation Helper has a new symbol** (version 2.3 of the add-on): two speech bubbles with an A and a Chinese character, in the inspector,
  in **Edit > Writing Tools**, on the toolbar button, and in the options. The old one, a check mark in a speech bubble, stood for
  proofreading. When the add-on is switched off, its place in the menu shows the same symbol; it had a blackboard there.
- **A guide for the NAS server and for encryption, in the program: Help > NAS Server and Encryption Guide** (the writer's wish of 2026-12-28). It goes step
  by step, for people who have never used Docker or a small board: the image and the folders on the NAS, the compose text, the server's page, letting your
  devices in, updating a server of 0.111, making the keys and keeping the recovery key, encrypting a project, the three locks, the token with the
  Arduino IDE and what its light says, and what to do when something is lost or does not work. Buttons in the text copy or save the compose text and the
  token's program. The last chapter says what was tried on real devices and what was not.
- **The welcome project is up to date.** Two new pages, *A Server on Your NAS* and *Paper and Compile*, and corrections on six others. It
  points to the new guide.
- **A shared project can no longer be encrypted or decrypted by mistake.** The manual always said to stop sharing first, but the program did it all the same. Tried
  with two devices: text written afterwards on the device that hosts the project was lost, and the copy on the other device could not be opened any
  more. Now the switch is refused, and the message says what to do.
- **The Docker image on the download page.** The image of the server for a NAS has a button of its own under **Servers**, right above the sync
  server (since 2026-12-29; it was a link at the end of the folded steps), and the page tells how to import it.

## 0.111.0 beta (Android)

- **Live Sync without a constant connection.** Every device that may write can always write now, also when it reaches no other device: a tablet
  on the way, or a PC while the host is off. Until 0.110 such a device was read-only. When the devices meet again, they are brought together by
  themselves within seconds: what was changed on one device only goes to the others.
- **The same thing changed on two devices: you are asked.** Nothing is mixed and nothing is chosen for you. Both versions are kept, on all
  devices, and a bar over the text offers **Compare**, **My Version**, **Other Version**, and **Keep Both**. You can go on writing and decide
  later, on any device: **Changed on Two Devices...** in the menu of the Live Sync button lists what is waiting. The version of a text
  that you do not choose becomes a snapshot. **Take Over Single Changes...** opens both versions in the compare window.
- **A connection that dies without a word is noticed.** When the other device sleeps, its network is gone, or Android has put its program away, nothing
  closes the connection; this device took itself for connected for many minutes, and a document there could not be opened for writing.
  After 15 seconds without a sign of life it goes on by itself now, and connects again when the other device is back.
- **A tablet that is put away loses nothing of a shared project.** Android stops the app when you go to the home screen or the screen goes off,
  and may end it there. What you wrote is in the project and in the list of what is still to be sent before that. Back in front, the app
  notices within seconds whether the connection is still there, lets you write at once, and takes in what the others wrote.
- **"Everything sent"** on the Live Sync button is the sign that what you wrote is on another device, too, and that you can put the tablet away.
  When no other device is there, the program names the one that was active last, with the date and time.
- **Live Sync: with three or more devices, two are enough to go on.** When the host is lost, more than half of the devices had to be there to choose a
  new one, and all the others were read-only. Now those that reach each other choose it, and a single device goes on by itself.
- **All devices of a shared project need 0.111.0.** A device with 0.110 is refused with a message, keeps what it has, and takes part again after
  its update. After the update, a device has to reach the host once before it can write alone.
- **The Status toolbar shows the right status at once, also when it stands upright.** At the side of a pane it kept the status of
  the document chosen before until the mouse moved over it (reported by the writer on 2026-12-25, issue #102). A status set
  elsewhere or renamed in the Project Settings shows at once too, and a longer name is no longer cut off.
- **Projects in Scrivener format: five faults are repaired that could keep words out of the *.scriv*, or lose them.** All of them are in the
  versions before as well; projects in Quillbinder's own format never had them. (1) A text that was changed while the automatic save
  wrote, and then went back to exactly what had been saved (deleted, then Undo), kept the state in between in the *.scriv*. (2) A save
  into the *.scriv* that failed half way, on a full drive for example, could leave a text behind there until it was changed again.
  (3) When a file of the working copy could not be read for a moment while everything was saved, the *.scriv* got an empty text in its
  place. (4) When the *.scriv* was changed elsewhere while changes made here had not got into it yet, those texts stayed out of it, and a
  synopsis or a snapshot made here was lost. (5) A text changed in both places lost the version written here; it is a snapshot now, and
  the program says so.
- **All AI Models really lists all of them** (issue #104). The window behind **File > Options > General > AI Models > All Models...**
  and the line above it left out the models of the **Translation Helper** (Hy-MT3 7B, Hy-MT3 7B small, Qwen3 4B, Qwen3 1.7B). They
  are listed now with what they do, their size on disk, the memory they need, whether they fit this tablet and whether they are
  downloaded, and they can be downloaded and removed there. The page of the Translation Helper stays as it is: which model
  translates and which one proofreads is chosen there. A helper that is switched off is not listed.
- **Translation Helper 2.2** comes with the program. If an older one is installed, the window says so and where to update it.
- The project's daily security watch shows nine old findings of llama.cpp as done, each with its reason: all of them were fixed before
  the version that Quillbinder brings.
- **A shared project is backed up by itself every hour.** The device that hosts a project shared with Live Sync makes a backup every
  hour when something was changed since the last one, into its own backup folder. No window comes up for it, and you can go on
  writing. A tablet does so while the app is in front: Android stops an app that is put away, and the backup is made up for afterwards. When the hosting moves to another device, that one goes on from there. Every other device
  backs up its own copy when the project is closed there, as before; the manual said that only the host makes backups.
- **One backup of each day stays for 30 days.** Beside the newest backups (the number under **File > Options > Backup**), the last
  one of each day stays for 30 days, so a day with many backups does not push out those of the days before. 0 still means no limit;
  the field's tooltip says so now.
- **Several devices can save into one backup folder.** Each device deletes only its own old backups: a backup's name ends with a
  short code of the device that made it (*... @R4PX.zip*). **Restore From Backup** lists the backups of all your devices. Version
  0.110.0 lists them too and does not touch them.
- **A backup never fills a drive.** 2 GB stay free, or a tenth of a small drive. When there is less, no more backups are put there, nothing
  older is deleted, and you get one warning that names the folder and what to do. The new backup waits in the program's own folder
  if there is room. Closing a project and quitting go on. **Back Up To...** says when the backup does not fit.
- **Backups that wait go along to a new backup folder.** Those that could not be put into the old one stayed in the program's own folder for good
  when you chose another backup folder; the next backup takes them there now, and **Restore From Backup** lists them until then.
- **Live Sync: a host whose project is on a drive without hard links (a tablet's shared storage, a USB stick in exFAT) no longer stands
  still while a backup is copied.**
- **A server on your NAS.** The new small program **Quillbinder Server** (it comes with the Linux version) runs in a Docker container on a NAS (x86-64, for example the
  UGREEN DXP models) and takes part in Live Sync all day: it hosts the projects you put on it and makes their backups on the NAS, so
  that none of your other devices has to be on while you write. You paste one text into the Docker app, and the NAS fetches the server by itself
  (a file to import is there for a NAS without internet access). It is set up in the browser, on a page in English or German: a
  device is let in with six digits that both sides show, and the page lists the devices, the projects with their state and the last
  backup, and the free space. It never shows any text of a project. The manual has the steps (section 21, "A server on your NAS"),
  and says what the server is not: no second place for your backups, no shared folder, and nothing for the internet.
- **Put on the Server...** in the menu of the Live Sync button gives the open project to the server: it copies the project and hosts
  it from then on. The command is on when a server is paired with this device. An encrypted project cannot be put on a server,
  because the server has no key; the command says so and leaves the project as it is.
- **Live Sync: a full disk on the host no longer makes recovery drafts of what others write.** When the host had no space left, a
  change of another device was given up after about 20 seconds and became a recovery draft, although the program says that it is
  kept and sent again. It is now sent again until there is space, however long that takes. After about 15 seconds the other device goes on
  by itself, as when the host is off, and a new document there takes what you type.
- **The bar that asks about two versions fits into a narrow window.** Its buttons go below the text when there is little room.
- **A start in a smaller window than last time is safe**, for example after the tablet was turned or beside another app. On computers the
  program could crash there, because it read the saved places of the toolbars at the wrong moment; Android shares that part.
- **The upright layout gives the editor its room.** The inspector's Live Sync tab was the tallest one and kept the inspector higher than
  needed, whichever tab was open. It scrolls now when there is little room.
- **Live Sync: more than ten shared projects between two devices.** A device takes ten new connections a minute from one address,
  every shared project has a connection of its own, and refused attempts counted as well: with more than ten shared projects two
  devices could lock each other out, for example after a restart. Paired devices are no longer counted.
- **Live Sync takes the fonts of a project along.** A device that did not have a font of the project showed its text in another one,
  with other lines and pages. Now the fonts that a shared project really uses can go into the project, and its other devices show
  the text as it was written. They are known to Quillbinder only: nothing is installed on the other devices.
- **It asks you once for each project** before the first font is sent, in a bar above the editor: which fonts, how large they are, that
  they go to all devices and people of the project, and that you are responsible for being allowed to use them there. **Send** or
  **Do Not Send**; the answer can be changed later.
- **Fonts of This Project...** in the menu of the **Live Sync** button (and **Fonts...** in the inspector's Live Sync tab) lists every
  font: whether this device has it, whether it is in the project, and why one is not sent. A font whose license does not allow passing it
  on is never sent; the list says that it has to be installed on the other devices by hand. **Remove from the Project** takes a font
  out again on all devices.
- **A missing font says so.** The font lists (the format bar, **Show Fonts...**, the project's settings, styles, scripts, printing, mind
  maps, the options) showed another font for a text whose font is not on the device, and choosing anything there could give the text
  that other font for good. They show the name of the text's own font now, with "(missing)", and what is saved keeps it.
- **Fonts and styles with letters like ä or é in their names keep them in RTF projects.** Their names were read as "?" from the file: the
  text lost its font, and a style like "Überschrift" its connection to the text, with the next save.
- **Live Sync: what one device writes no longer goes when another one saves.** A new test (below) found cases in which 0.110.0
  lost something of a shared project without a word, some of them with all devices connected. They are repaired:
  - Two devices changed the project within the same few seconds: a new document of one went from the binder again, a title went back
    to the old one, or a text replaced the other device's text. Now a save says which state of the project it was made from. The host
    takes a change only if nothing newer is in its place; otherwise both are kept, and you are asked.
  - Objects, labels, and a mind map that were not saved yet went when another device's change arrived, or when the project was closed.
  - A document was deleted on one device while another one was writing in it, drew in its mind map, renamed it, or put something new
    into its folder. Now it stays where it was, and a note says so. What is deleted for good now goes from the drives of the other
    devices, too.
  - A window could stop sending what was written in it, without a word, until it was closed: an answer inside the program could carry a
    wrong mark, and the window waited for the right one. (Such a mark is no longer read from memory that was given back already.)
  - The drive was full: a text counted as saved, and was gone when the program ended. Now it stays in the window, a note says that it is
    not saved, and saving is tried again every few seconds. Live Sync goes on by itself when there is room again; before, it stayed
    stopped, or two devices went on hosting the same project.
  - The project's folder was set back to an older copy, by a backup or a sync program: the newer text went on all devices. Now it
    comes back from the other devices, and a note says what happened. When the whole computer was set back, for example from a system
    image, you are asked once for each document that differs.
  - The host was switched off or crashed in the middle of a save, or the hosting changed more than once while a device was away: a text
    could be missing without a recovery draft.
- **Recovery drafts hold everything.** Drafts are rare now, because what could not be sent goes into the project or becomes a question. Where one is
  still made, it can hold mind maps, snapshots, notes, objects, labels, and the project's settings; before, only texts, and **Take Over**
  worked for texts alone.
- **Live Sync: devices find each other again.** A device stayed on "being brought up to date" for ever when two devices had saved at the
  same moment. A device whose clock was set back took no connection any more. When the host changed, devices that were paired only with
  the old host did not find the new one; and without announcements in the network, two hosts did not find each other after a new start.
  When the connection broke just as one device handed the hosting to another, it could happen that no device hosted the project any more. All of
  this works now.
- **Live Sync: a device can join on a later day, too.** The first time a shared project was opened on a new day, the host changed its
  project file without telling anyone. A device that joined then waited for a file that never came, until somebody wrote something.
- **Live Sync: a device that missed much catches up at once.** When a device came back after hundreds of changes (a long day of writing on another one),
  the connection was closed again and again while it was told of them; with some thousand changes it did not come to the end. An open window could be
  cut off as well ("The connection to the Live Sync service was lost") and only be read from then on.
- **Live Sync: large changes arrive.** A save with hundreds of documents (an import, a Trash that is emptied) could be refused as a whole or was
  never sent. It goes in parts now. A folder whose documents are deleted for good was always refused; it is deleted now. When a change is refused, only
  the part of it that the host has something newer for waits for your answer; the rest goes on. And the other devices no longer copy the whole
  project again after every second part.
- **Live Sync: when the sharing ends, or the device is switched off,** with changes that are not sent yet, they stay in the project of this
  device. With a full drive they stay in the window, and saving is tried again every few seconds.
- **Live Sync: the project's window stays open when a connection goes or comes back.** Until now the program closed the project and opened it again, and
  the cursor and the scroll position were lost.
- **The compare window knows two versions of one text.** Two versions with few words in common were taken for two different chapters, and it offered to
  put the document into the Trash. This happened with recovery drafts, too.
- **Live Sync: a crash is gone.** The program could crash when another device took over the hosting while this one was waiting for a
  snapshot.
- **Live Sync: two devices can be paired again when only one of them removed the other.** The pairing failed after ten seconds with a
  message about the network, depending on the device it was started from, and with a shared project from both.
- **Live Sync is tested harder.** A new test (on Linux, for the parts that are the same on every system) lets two to five devices write, move, delete, lose their connection, sleep, crash and
  run out of disk space in random order, and then checks that no word is lost and that all devices hold the same project.
- **Live Sync: a new project can be shared at once.** **Share This Project...** and **Put on the Server...** stayed off in a project that was
  just made, in the welcome project, in one imported from Scrivener, and after **Save As**, until it was closed and opened again
  (reported by the writer on 2026-12-27). They are on for each of them now. For a project in Scrivener's format they stay off, also when the
  program starts with it: such a project cannot be shared.

## 0.110.0 beta (Android)

- **A better translator: Hy-MT3 7B is the standard model of the Translation Helper.** The Qwen3 models sometimes turn the meaning
  of a sentence around ("Wie kann es dir so egal sein?" became "How could it matter to you so much?"). **Hy-MT3 7B** by Tencent is
  made for translating alone: on the 90 test sentences of the project it got the meaning of 6 wrong, Qwen3 4B 32 and Qwen3 1.7B
  41. It needs a download of 5.1 GB (from its maker's page on Hugging Face, license Apache 2.0), about 5.5 GB of memory while it
  works, and the AI Engine 1.4, which comes inside the app.
- **Hy-MT3 7B small, for computers and tablets with 8 GB of memory.** The same model in a smaller file: a download of 3.0 GB from
  the project's own releases, about 3.5 GB of memory, 7 of the 90 test sentences wrong instead of 6. It takes about half as long
  again for a sentence. It is the standard model where the memory is less than about 9 GB; Qwen3 1.7B is it only below about 7 GB.
- **Nothing is downloaded by itself.** A Qwen3 model you already have goes on working until you download Hy-MT3, and you can
  choose a Qwen3 model at any time. A chosen Qwen3 4B stays chosen.
- **Context.** With the new box **Context** (on at the start) Hy-MT3 sees the sentences around the one it translates, those in the
  helper and those in the editor when your text stands there. So "sie" becomes "it" for a lamp and "she" for a woman, and "Er trat
  dagegen, bis sie nachgab" (a door) becomes "He kicked it until it gave way" and not "He argued against it until she gave in".
- **Your own translation server.** A strong computer in your home can translate for a weaker one: the new small program
  **Quillbinder Translation Server** (for Linux, an AppImage) runs the model on that computer's graphics card, and the Translation
  Helper on your other devices uses it. The setup has three steps: the model, the firewall, and your devices. A new device presses
  **Connect**, and the strong computer asks once whether you allow it. From then on the device is let in by itself, also from another
  network through a VPN of yours: it keeps all addresses of the server and tries them. A symbol in the taskbar shows whether the
  server is off, on, or translating. The connection is always encrypted, only devices that you allowed are let in, only from your
  own network or VPN, and your text is kept in no file. Switch it on under **File > Options > Translation Helper > Translation
  server**.
- **Proofreading stays with Qwen3.** Hy-MT3 only translates: a text to proofread goes to the Qwen3 model you have downloaded, and
  without one the helper says which one to download. The options page says which model does what.
- **Servers on the download page.** The sync server and the translation server for Windows and for Linux stand together under
  **Servers**, below the three systems (since 2026-12-25; the translation server was among each system's other downloads).
- **Large downloads are checked in the background**, so the program no longer stands still while a file of several gigabytes is
  checked.
- The Translation Helper's list of models describes them in German when the program is in German, and says how large a download is
  before you start it. Two German texts of the helper were wrong and are right now ("die Modelle dürfen keinen schreiben" for the
  rule against em-dashes; the style **Korrekt**), and its messages about the work ("Working...", "The text is in the output
  language already") are in German in a German program; they were English before.
- **The version is called beta.** There are no release candidates any more: from now on a version of Quillbinder is a beta or a stable
  one, on every system, and 1.0.0 will be the first stable version. The app, the download page and the release's files say so.
- **Very long texts are quick.** A document with thousands of short paragraphs, a long dialogue for example, held the window up for
  seconds when it was opened, when its zoom changed, and with every word added to the dictionary, because the whole text was laid
  out again for each of its paragraphs. It is laid out once now. On the test computer (Linux) a text of 80,000 words in 4,000 paragraphs
  opens in 0.15 s instead of 1.6 s, a zoom step takes 0.3 s instead of 1.9 s, and **Add to Dictionary** 0.1 s instead of 1.7 s.
- **A large Combined Text appears faster.** 900 short documents take 0.4 s instead of 1.7 s, 100 scenes with 150,000 words 0.5 s
  instead of 0.8 s (the same computer). The text itself, what is marked in it, Undo, and what Live Sync sends are as before.
- **Live Sync: after Take Over the document stays with the one who took it over.** What the other writer went on typing in that
  moment waited, and when you did not write at once, the other device could get the document back by itself a few seconds later:
  the waiting letters came into the text, and your first letters were refused. Now such letters are refused at once, with the note
  that the document is edited on your device. What was typed before the takeover is kept as a recovery draft, as before.
- **Live Sync: a shared project is found although the other computer has several network addresses.** Only the first address known
  was tried for the list in **Join a Project...** and for asking to join. When it belonged to a virtual network adapter (of a virtual
  machine or a VPN, for example), the list stayed empty and the question failed. Now the other addresses are tried too.
- **A click at the very moment a submenu opens no longer ends the app.** On a busy tablet a click, a touch, or Escape could come
  while a submenu was still being opened. The menus closed, Qt went on with the submenu that was gone, and the app ended. It was
  seen once, in the system test. What comes in that moment now waits until the menu is there.
- **Live Sync: a device without a network goes on looking for the others.** When there was no way at all to the other device (the
  wireless network was just off), the program did not notice that its attempt had failed, and waited for the end of an attempt
  that was none. It notices at once now and tries again.
- **The zoom of the inspector takes everything along.** Zoomed with Ctrl + mouse wheel (or two fingers), some parts of the inspector
  kept their size: the strip of the translation server in the Translation Helper, the colored buttons of **Objects**, and the
  height of every drop-down list, so that a small inspector stayed full of large boxes. Now every text, button and list follows,
  and the helper's buttons get narrower with their text. On Android the fields of the Translation Helper were also smaller than
  the text around them; they have its size now.

## 0.109.2 rc4 (Android)

Fixes for a tablet used with fingers and a pen, for Enter, for the personal dictionary, and for Live Sync. Projects are the same as with
0.109.1.

- **A finger works in every menu.** A tap on an entry of a submenu (**View > Layout**, **Themes**, **Toolbar Size** and all
  the others) closed the menus and did nothing; only a pen or a mouse reached them. Each entry now runs with a finger, a
  second tap on an open submenu no longer closes it, a list stays open after a longer tap, and a tap at the edge of a small
  button counts for the button.
- **Focus mode fills the screen**, with no menu bar at the top, as on a computer. A tap at the bottom edge, with a finger or
  a pen, shows its control bar; the bar stays while you use it and takes every tap (before, it showed only while a pen
  pointed at it and went when the pen touched it). With a mouse, it also stays while its zoom list is open or one of
  its sliders is held.
- **The layout stays as it is.** The window could change to the upright layout by itself while the tablet was held
  wide, and **View > Layout** did not bring the other one back.
- **The menu bar and the toolbars stay in view when the tablet is turned.** The window could grow beyond the screen, and its
  top, with the menu bar, was cut off until the next start.
- **A pen is where it points** in windows and menus that do not start at the corner of the screen. A menu opened with the
  pen's side button stays open, and the colors of a menu take a pen's tap.
- **The pen's side button opens the right-click menu**, and in Handwriting it selects text, as the manual says; on today's
  tablets it did nothing.
- **Windows take a tap where they show their buttons.** In windows such as **Text Statistics**, **Name Generator**,
  **Objects**, the mind map, the **Styles** panel and **Quick Reference** a tap could land about 5 mm beside the finger,
  and the buttons did not answer.
- **Every window has a button that closes it.** **Quick Reference**, the **Styles** panel, a mind map in a
  window of its own, **Scratch Pad**, **Text Statistics**, **Name Generator** and **Story Arc Analyzer** had none on a
  tablet, which has no title bars; the **Styles** panel did not close with Android's Back either.
- **A finger opens the text's menu on an empty page.** Hold the finger still for half a second where there is no word; the
  menu, with **Appearance** and the color of the paper, could only be reached through selected text before.
- **A slow tap on selected text** opens the text's menu; a tap of about a third of a second did nothing before.
- **A window or menu that opens is on the screen.** Now and then a new one was open and did not appear, and nothing could be
  tapped until it was closed: the order to show it got lost on its way to Android. The program now looks a moment after each
  window or menu opens and gives the order again. Android's Back closes such a window, too.
- **The Styles panel and Find by Formatting stay in front.** After the first button in them they went behind the main window
  and could not be seen or used any more.
- **A pen gets the submenu it taps.** When the pen slipped a little as it was lifted, the submenu of the next line opened
  instead, and a tap at the very moment a submenu opened closed all menus.
- **A pen's tap is no longer lost now and then.** The small help text that comes while the pen or the mouse rests over a button
  lay in the way: the tap went to the help text and did nothing, and often the next one, too. A tap now goes through it, as on
  a computer.
- **Quillbinder no longer ends when a help text comes at the wrong moment.** A press with a pen or a mouse at the very instant
  a help text appeared could end the program. Qt, the toolkit it is built with, went on working with the help text after the
  press had closed it; such a window is now closed a moment later.
- **A pen that comes back from the side** leaves a third menu open. When it passed over the first menu on its way to an entry of the third
  (**Documents > Change Icon > More Icons**, for example), the third one closed, and the tap reached the menu below it.
- **A style chosen in the Styles window stays chosen.** When its help text came and went, the list jumped back to the style at the
  cursor, and **Apply**, **Edit** and **Delete** meant that one. **Find by Formatting** keeps the keys in the same way.
- **A slow tap on the first line in sight of a long list takes that line.** With a pen or a mouse that lay there for a quarter of a second,
  the list scrolled below it, and a line above was chosen (the fonts in **Print Settings**, for example). A pen that only passes over the
  arrow of such a list on its way down no longer scrolls it; one that rests there does.
- **A long list opens at the line that is chosen.** When the pen still moved after its tap, as it nearly always does, the list of the fonts,
  for example, could open at its top; and after a look at a list without choosing, it opened at the line that was lit last.
- **A click in a submenu reaches it.** Now and then, on a busy tablet, a mouse click on an entry of a submenu closed the menus and did nothing.
- **A resting finger opens the menu of the picture on the index card** in the inspector (choose another image, remove it); only a pen or a mouse
  opened it before.
- **A quick tap on a busy tablet** no longer leaves a button pressed and without effect.
- **Long ways through submenus** stay open under a pen (**Navigate > Open Quick Reference** and its parts could close after a second).
- **A slow mouse click opens a list and leaves it open**; it could choose a line and close the list at once.
- **A mouse click beside the line between two panes** reaches the button it is on. With the editor split, a click on the upper
  third of the lower header, on its icon, its title or a button, took hold of the line and did nothing else.
- **No words are lost in a project shared with Live Sync when the connection breaks for a moment.** When it broke after another
  device's program had taken your last change, but before its answer came, the words you typed in the meantime could disappear
  from the open document as soon as the connection was back. This concerned the devices that had joined a project, not the one
  that shares it. A change that waited to be sent when the program was closed is also shown at once after the next start.
- **Enter on an empty line adds a line and keeps the format.** The second of two Enters after a paragraph was ignored and gave
  the empty line a blank format, so that the text typed from there on had another line spacing, no space after its paragraphs
  and no indent, although it still said "No Style"; a font and a size set by hand were gone as well.
- **Enter over a selection that ends on an empty line replaces it.** The selected text stayed and lost its bold and italics, its
  styles, and its comments and footnotes with their words (Undo brought them back).
- **Enter in lists, headings, and after a page break.** Over a selection in a list, the item left behind keeps its spacing; in the
  middle of a heading, both halves are headings; the paragraph after one that starts a new page does not start another one.
- **A word stays in the text while the on-screen keyboard holds it.** A moment after a tap into a word, such a keyboard marks it as the one
  being written, and Qt, the toolkit Quillbinder is built with, took it out of the text for that time. When it came back, it had lost its
  bold or italics, and a comment or a footnote on it was gone (when the cursor came into such a word with its handle, the arrow keys, or
  a Backspace; a tap on it goes to the comment); a save at that moment was without the word, and also without the one you
  were just writing. Now every letter is in the text at once, and a word that is only marked is not touched. In fields of one line,
  such as the quick search, each letter counts at once, too, and not only the finished word; the list that opens meanwhile leaves the
  keyboard open and stands above it.
- **The line you write in stays above the on-screen keyboard.** Since Android 15, the keyboard lies over the window instead of making it
  smaller: a line in the lower half of the text was behind it while you wrote it. The text now ends where the keyboard begins, as long as
  it is open, in the editor, in focus mode, and in every other tall text field.
- **The on-screen keyboard writes like a real one.** The corrections while typing (curly quotation marks, dashes, and the others in
  **File > Options > Corrections**) and the colors of a revision work with it, too. In a project shared with Live Sync, it reserves the
  document before the first letter, as a real keyboard does; its text went in without that before, and the sharing device could refuse it.
- **Enter on the on-screen keyboard does what the Enter key does.** Keyboard apps that send it as text only got a further line of the
  same kind: a list went on after an empty item, and the paragraph after a heading was a heading again.
- **A read-only text stays as it is.** Enter after a heading or in a list could add a line to a text that cannot be edited.
- **The long text fields of objects and the notes of mind maps** no longer ignore the second of two Enters; a centered note stays
  centered.
- **Names that look alike are one word.** A name added with a curly apostrophe (Kayel’s) was still marked with a straight one
  (Kayel's), and an umlaut can be stored in two ways that look the same (texts from a Mac often have the other one): both
  count now, also for the words of the dictionary itself. **Ignore** covers both apostrophes too.
- **A name in capitals** (KAYEL) is known as soon as you add the name, not only after the next start.
- **A word that cannot be saved** (a full disk, for example) is saved as soon as that works again, at the latest when the program
  is closed. Before, it was tried again only with the next word you added.
- File > Options > Corrections > Spelling > **View Personal Word List...** names the command as the menu does ("Add to
  Dictionary").

## 0.109.1 rc3 (Android)

Fixes of the Android app; a tablet with 0.109.1 and a computer with 0.109 share a project, as before. The first three
came with Linux 0.109.2 rc10.

- **The quick search searches one phrase and has arrows.** What you type is searched as one phrase: "old house" finds
  "old house" (in any case, also in "old housekeeper"), no longer "the house was old"; the list now finds exactly what the
  text marks. Each document is listed once, from two letters on. **Down** and **Up** leave what you typed in the field
  (before, the field showed the chosen title). While the findings have more than one place, two arrows inside the field go
  from match to match in the open document and then on to the next document of the list at its first match, around from
  the last to the first; the arrow back goes into the document before at its last match. A document found by its title or
  synopsis alone is opened by one press and left by the next. The **X** also takes the marks and the arrows away. The list
  is as tall as its findings, up to 22 rows (it showed about five and scrolled).
- **The writing history keeps the whole day.** The first change of a day was not counted, and opening the project on a
  second device on the same day started that day's numbers again at zero. Both are fixed: the first change counts, and
  the second device goes on from the day's saved numbers.
- **Import and Split makes no empty last document** when the file ends with a separator followed only by empty lines.
- **Android 17's memory limit.** Android 17 gives each app a share of the tablet's memory and slows an app above it, more so
  while the app is not shown. The app now reads that limit where Android 17 sets it (the app's own group of processes,
  before only its single process) and keeps the AI models below it; when you put the app away above the limit for apps
  that are not shown, the models not used in the last 30 seconds are unloaded, so that Android does not end the app.
  Before Android 17 nothing changes.
- **Ask to Edit no longer offers Take Over at once.** Right after you asked another device to let you edit a document, the
  bar said for a moment that the other device had not answered and offered **Take Over**, which then did nothing. Until
  the other device answers, the bar now says that you asked and offers only **Cancel**; **Take Over** comes after the
  20 seconds of waiting, as described in the manual.
- **Live Sync sends each change at once.** While someone writes in a shared document, each small change now leaves the
  device as soon as it is ready instead of waiting until the other device has confirmed the one before, so the words
  show sooner on the other devices of the network.
- **The German manual names the two languages.** Its **Options > General** part still listed eleven languages for the
  program, and the Read Aloud part spoke of more languages than English and German.
- **The add-ons page names the right systems.** It said "for Android" for each official add-on; it now names the systems
  that have it: Transcription Model for Linux and Windows (no Android package is published yet), Translation Helper for
  Linux, and for Android where it is part of the app.
- **Behind the scenes.** The test runs no longer put their output on the Releases page as pre-releases (it goes to
  branches of their own, and the APK of a build stays a file of its run for 30 days); a release needs a full run of the
  suites and of the system test on Android 16, where failed cases may pass again in a run of their own on the same
  source, and can no longer be made untested; the build takes the ready AI Engine 1.3 libraries instead of building them
  again each time; the security watch also follows the GitHub actions the workflows use; and a suite that fails on a
  tablet keeps Android's log and its pictures.

## 0.109.0 rc2 (Android)

The Android app takes over the functions and fixes of Linux 0.107.0 to 0.109.1 rc10, so that a tablet with 0.109 and a
computer with 0.109 share a project.

- **English and German only**, as on Linux since 0.108.0: the interface, the manual, the quick start guide, the welcome
  project, spelling, dictation, Read Aloud, handwriting and Translation Helper. An app set to one of the nine other
  languages starts in English (choose Deutsch in File > Options > General); the dictionary add-ons of those languages are
  no longer offered.
- **Story Arc Analyzer** (**Project > Story Arc Analyzer...**): the tension of the Draft as a graph, one point for each
  document, with the role of each document and the words that decided it. It works on the tablet with word lists of its
  own, needs no AI model, and reads English and German. The graph opens with the whole Draft across the window; the zoom
  goes in from there, and the graph can be dragged left and right.
- **The quick search keeps its text.** A click on a finding opens the document at the found word, marked and in view; the
  field keeps what you typed, a tap into it shows the findings again, and the **X** at its right end empties it.
- **The project search goes from hit to hit.** **Previous Hit** and **Next Hit** (and **F3** / **Shift+F3** with a
  keyboard) open each result at its hit, and the search run again keeps the result you are at.
- **Mind maps:** an auto-map of the binder, notes linked to documents that follow their title, label color and icon, and
  story logic (AND, OR, XOR, NOT) for events. When a document leaves the board's folder, a note you changed stays. A board
  keeps the parts of its file this version does not know, and a project that uses these parts says that it needs 0.108.0.
- **Read Aloud:** every sentence is brought to the same loudness while it is read, and a volume button on the Read Aloud
  toolbar drops down a slider from 0 to 200 %, with a limiter above 100 %; the volume is kept for the next start.
- **Undo in the binder** for New Text, New Folder, Duplicate, Split and moves; **a search over the settings** in **File >
  Options** and in **Help > Find Command**; **Import > Files** reads in the background and can be cancelled.
- **Backups of a copied project folder** get an ID of their own; **after a crash the project opens at the document you
  were writing in**; **a note while a very large Combined Text is put together**.
- **Handwriting:** putting **Handwriting** on a toolbar switches **View > Toolbars > Handwriting Button** on, taking it off
  every toolbar switches it off.
- **Smaller fixes.** The First Start window has no empty band above its first line and says that the update server sees
  the device's internet address; with no text open the format bar stays empty; a damaged Word 97 file is read at once.
- **Security.** The just-in-time compiler of regular expressions is off (two known flaws in the version inside Qt 6.12.1);
  add-on key certificates run out and can be revoked; an encrypted project's backups no longer carry its title in their
  names; a setting meant only for the automated tests can no longer hide a warning in the released app.
- **The Android line holds Android alone.** The source of this version has no parts of the Linux or Windows programs any
  more: no code for those systems, no AppImage or setup scripts, no Linux workflows, no build for a PC. The app is built
  and checked on emulated tablets only; Live Sync between a tablet and a Linux computer is checked by the Linux line and
  over the internet (S-F12). Nothing changes in what the app does.
- **The manual describes the tablet.** The manual, the quick start guide and the welcome project (English and German)
  no longer describe the AppImage, the application menu, program updates, the Windows folder or the desktop's own
  programs: getting the app is downloading its APK, a new version is a new APK, and the parts that differ on a tablet
  (fonts, the scratch pad's camera, LibreOffice and Pandoc formats, the key store, removing the app) say what the tablet
  does. The developer guide and the building notes describe the Android line.
- **Official add-ons for Android alone.** Their entries in this source describe the Android build only, and the release
  text of an official add-on names no other system; the add-ons page lists them as for Android. The packing script of
  Transcription Model now names the app's runtime, which it did not, and finds its library in either place it looks.
- **No desktop programs of Linux on the tablet.** **Format > Font** no longer offers "Open Font Manager of the Desktop",
  which on a tablet only said that none was found, naming Linux's programs; the scratch pad's camera, when the tablet
  does not let it read the screen, says so instead of telling to install KDE's Spectacle. The app no longer carries the
  code of a desktop's application menu entry or of Help > Uninstall, which a tablet never showed: Android lists the app
  and removes it with its folders.
- **One license list.** The source keeps only the license list of what the APK ships; the AppImage's list and the
  Ubuntu packages it carried left the security watch, and so did the zlib inside Qt's Linux build (the app uses
  Android's own).
- **The security watch follows the app's own parts.** Each part it watches is named by what it does in the app, and the
  parts the app does not carry (an older whisper.cpp with its ggml copy, espeak-ng, Qt's Wayland part) are no longer
  watched. The script that keeps the app's license list works again; it read a list that left with the other systems.
- **README and third-party list for the tablet.** The README offers the APK alone and says that a tablet and a computer
  share a project when the first two numbers of their versions match; the list of third-party parts names what the app
  and its engine packages carry, where they are and their licenses.
- **The Android release follows Linux by hand.** It no longer waits for a Linux release of the same level, and its text
  says when a tablet and a computer share a project instead of linking a Linux release.
- **The APK is the full version.** The engines of the AI functions (AI Engine, Handwriting Engine, Small Voices Engine)
  come inside the app and are installed at its first start; **Install the Engine** installs the app's own engine again,
  with nothing to download. The release publishes the APK that was built and started on an emulated tablet, signed,
  with no engine packages beside it; the models and voices stay downloads.
- **Videos show their picture on the tablet.** H.264 and VP9 videos stayed black (the sound played); the tablet's own
  decoders now hand each picture to the player. A decoding choice the tablet does not have (GStreamer, from a computer's
  settings or profile) gives way to FFmpeg instead of an error.
- **Live Sync over the internet reads the tablet's DNS servers**, so a sync server named by its host name is reached;
  before, the connection library stopped one of its parts at the first connection.
- **Speech Transcription deletes on the tablet.** A tablet has no trash: **Delete** in the list removes a transcription and
  its recording after one question, and the option that deletes a recording once its text is written works there (before,
  both tried the trash, and every recording was kept).
- **Mind maps zoom around the pointer near the board's edge too.**
- **Selecting with a mouse on the tablet.** A mouse drag in a text selects it, as on a computer; before, it selected
  nothing.
- **Not underlined stays not underlined.** Text made not underlined by hand inside a style that underlines (such as a
  script's Act Heading) stays so after the project is saved and opened again, as text made not bold or not italic does.
- **A part switched off stays off.** A part switched off in **Help > Add-on Manager** (such as Scratch Pad) is no longer
  loaded after the restart; before, the app loaded it all the same and its commands stayed in the menus.
- **Letters in their order at a pen handover.** In a shared document, a key typed in the moment the lock arrives now goes in
  after the keys that waited for it; before, two letters could come out swapped ("aLptop").
- **Ended by a command, the app saves first**, as on a computer: a SIGTERM, SIGINT or SIGHUP (from a shell, not from Android,
  which saves the app when it puts it away) saves the project and ends the app normally; before, the last keys since the
  last automatic save were lost. If the save cannot run within 30 s, the app ends all the same.

## 0.106.2 rc8

- **The quick search's list works with the keys.** Down and Up go from hit to hit and pass over the headings (Titles,
  Synopses, Text); Enter opens the hit, and Up past the first hit gives the field back to what you typed.
- **Toolbars never fold behind "»".** A toolbar row too long for the window goes on in a row of its own below it, and joins
  the row before again when the window is wide enough.
- **Place This Toolbar shows where the toolbar goes:** while a side of the binder, the editor or the inspector is pointed at
  in the menu, the line runs around that pane, as during a drag.
- **Co-Op:** every device in a shared project gets a color of its own, the same on every screen (the host gives each a free
  one; a color chosen in the options is kept when no other device has one like it); the writer's name plate is see-through
  and goes 2 s after the writer's last move; the color button in the options shows the device's own color once Live Sync has
  started on it.
- **Numbers and dates follow your system's format**, whatever the program's language.
- **Read Aloud's Play reads at once** when a voice is installed; the settings open only while none is. OK in File > Options
  changes only the Read Aloud settings you changed there, and ends a running reading only when one of them changed.
- **A sync server you choose is checked at once** while sync over the internet is on; when it does not answer, the line says
  to try again later or to set up a server of your own, with a link to the guide.
- **Ask to Join waits for the whole copy**, however long it takes over the internet, instead of ending after a minute.
- The connecting server's Legal Notice says that the server is a purely voluntary service that may be shut off.
- Building from source works on Ubuntu 26.04 (and Kubuntu 26.04) too.
- The snapshot camera icon no longer makes the program write a warning each time it is drawn.
- **A toolbar put beside the binder or the inspector** makes that pane wider by the toolbar's width, so its list keeps its width
  (before, the list became narrower, and a narrow binder showed a horizontal scroll bar until a restart).
- **Composition Mode is now called Focus Mode** (View > Focus Mode, F11 as before); its settings and colors stay as they were.
- **"Stop waiting" for the system's key store** now also says where to choose a Quillbinder PIN instead (File > Options >
  Encryption), for a computer whose key store does not answer.
- **Co-Op over the internet keeps every letter**: who starts typing just as the other writer's turn ends no longer loses the
  first letters; the keys wait for the turn (before, they were dropped after 1.5 s). Keys typed while the other one writes are
  still not taken.
- **Read Aloud never skips a sentence in silence**: when a voice gives no sound for a sentence (it happened with very short
  ones, such as "Sí."), the sentence is made again. When a Qwen3-TTS voice gives no sound at all after its reference clip
  (Qwen3-TTS 1.7B did so for "Yes." with some voices, and for most sentences of Portuguese Female 1), the sentence is read with
  the voice's sound alone.
- **All voices equally loud**, measured with six sentences per voice in every language: the Portuguese small voices, two
  French ones, one English one and many Qwen3-TTS voices were changed by 1 to 3 dB. Qwen3-TTS 0.6B and 1.7B have their own
  loudness for a voice where the two models speak it differently loud (Spanish Male 2 differed by 5 dB).
- **Page Up at the top of Combined Text** goes to the start of the first document, and Page Down at its end to the end of the
  last one, as in one document (before, the cursor stayed in its line).
- **A window made narrow enough for the upright layout** keeps the panes' sizes you left there, also when the toolbars need one
  row more at the narrower width (before, the editor became lower by that row).
- **Switching Live Sync off while a shared project is open** saves, closes and opens the project again at once. Before, the
  window stayed with the stopped Live Sync, and what was typed then was not saved in the project.

## 0.106.1 rc7

- **No colored line around the binder, the editor or the inspector while you work.** The program still knows which part has
  the keyboard, but it no longer draws a line around it.
- **The line shows where a toolbar goes.** While a toolbar is dragged to a side of the binder, the editor or the inspector, a
  line in the theme's highlight color runs around that pane; it goes when the mouse button is released or Esc is pressed.
- The user manual describes the change in all eleven languages.

## 0.106.0 rc6

- **Toolbars at the sides of the panes.** The binder, the editor and the inspector each have a place at their left and right
  side for upright toolbars (by the grip, or **Place This Toolbar**). Such a toolbar goes with its pane wherever the pane
  stands, and hides and comes back with it. A side without a toolbar takes no room.
- **Upright toolbars stand where you put them.** At the window's edges and at the panes' sides each toolbar keeps the place
  where it was dropped, gaps included, instead of being packed at the top; in a window too short for it, it moves up as far as
  needed.
- **Wide boxes turn.** On an upright toolbar Status, Style, Font, the line spacing and the Profiles button show their value
  written from top to bottom on a narrow button, which opens the same list; the quick search and the font size become a button
  that opens the field in a small popup.
- **Full screen without the menu bar.** View > Full Screen (Ctrl+Shift+F11) also hides the menu bar; a **Menus** button at
  the bottom left opens all menus and **Leave Full Screen**, and Esc leaves full screen when nothing else takes it. A window
  closed in full screen starts in full screen again (File > Options > General > Startup).
- **Save as Standard Set** in the Icon Bar window keeps the chosen icons as the profile's own standard set, which **Standard
  Set** gives back. The built-in profile Shelin's has its own set of ten icons.
- **Co-Op: the word count of a watching device follows the live text** (at most once a second), instead of waiting for the
  writer's save.
- The welcome project has a page on the toolbars, with a picture of an arrangement.
- Fixed: the Status toolbar showed the status of the document before when a link or the history opened another one; a box
  on a toolbar that was turned upright and back could stay usable without a project; and moving a toolbar while a project
  with its own settings was open read every setting anew and marked the project unsaved for a moment.

## 0.105.0 rc5

- **Co-Op: writing together, live.** In a shared project everyone who has a document open sees it being written within about
  half a second: a blinking mark in the writer's color with the writer's name, and the new text tinted in that color for
  5 seconds. One device writes at a time: its write token is free 5 seconds after the last change, and the next one to type
  takes it; nothing typed is lost at the handover. **Follow the Writer** (the Live Sync button's menu) keeps the writer's place
  in sight; each device chooses its color on the Live Sync page. The devices need 0.105.0; older ones get the changes as before.
- **Toolbars at the window's left and right edges.** A toolbar can stand upright at either edge, by its grip or with
  **Place This Toolbar** in its right-click menu. The places are kept for each computer, so one profile on a desktop and a
  laptop keeps two layouts.
- **Handwriting learns your hand.** From the first correction your own words and the letters it misread rank its readings;
  from about 150 corrected lines it retrains the recognizer's last layer on this device (in the background, never on battery),
  and uses it only if it reads lines it did not train on with fewer errors. **Delete the kept lines** forgets all of it.
- **Help > Uninstall on Linux** also removes the registration of the invitation links (the handler and its line in the
  system's list), as on Windows.
- **Inline annotations stay readable on a page of another color**: a light project opened in a dark theme showed its red
  annotations at a low contrast, because the color was measured against the theme's background instead of the page.
- The program's own system test now reports a run with failures as failed, and a release is made only from a commit whose
  full system test passed (the tests and the release, not the program).

## 0.104.0 rc4

- **A crash when Options was closed is fixed**: switching on Live Sync in File > Options closes the open project and opens it
  again; pressing OK or Apply afterwards wrote the pronunciation list into the closed project and ended the program. Each Linux
  release now keeps its debug information (with the release run, not in the download), so that a crash report can name the
  place.
- **On battery**: when an AI function starts while a laptop runs on battery, or the laptop is unplugged while a model is loaded,
  a window offers the new **energy-saving mode** (the smallest models, Read Aloud with its small voice, and no graphics card)
  until the computer is plugged in again; it is also in File > Options > General > AI Models.
- **Help > Uninstall** removes the program and everything it put on the computer: settings, profiles, add-ons, AI
  models and engines, dictionaries, Live Sync's data and secrets, caches, the menu entry, and the program file last. Projects,
  backups and emergency copies stay; your encryption keys can be saved first.
- **The bottom line is one color along its whole length**: a theme whose inspector strips have another color (Shelin's Dark
  Theme, for one) no longer shows that color under the inspector. The inspector's Zoom list is gone from it: the inspector zooms
  with Ctrl+mouse wheel, as every other part.
- **The AI uses three quarters of the processor cores** at first, with at least one left free (4 cores: 3, 6: 4, 8: 6), and
  Read Aloud's Qwen3-TTS follows that setting too (AI Engine 1.3; before, it always took half of the cores).
- **The spelling language at the first start** is the program's language when a dictionary for it is installed, on every
  system: a German welcome project no longer shows every word marked on Linux.
- **The official connecting server quillbinder.net is open to everyone.** Its **Legal Notice** (English and German) is on the
  Live Sync page beside it and on the download page; the server's install script turns the firewall's log off and keeps device
  IDs out of the system's log, so that it stores none of the connection data.
- **The built-in profile "Shelin's"** is made anew; a profile saved before this version gets the toolbar changes of 0.103.1
  when it is chosen (before, choosing it brought the old buttons back).
- **Live Sync's service** is started from the program file itself on Linux, so that it never depends on the window that
  started it. A start of the service no longer counts as a start of an installed program update (on Windows too), so
  turning Live Sync off and on again cannot switch an update off.
- The front page shows a new picture of the program.

## 0.103.1 rc3

- **The Welcome project is new**: 20 short pages show what Quillbinder can do, with eight functions that it did not mention
  before (sticky notes, tables and pictures, Read Aloud, Speech Transcription, Handwriting, Translation Helper, Live Sync,
  encryption), in five folders. If you have an older copy, **Help > Welcome Project** and **Make a Fresh Copy** bring the
  new one; your old copy goes to the trash.
- **One bottom line along the window**: one color from the binder to the inspector. The program's short messages, also those
  of the binder and the add-ons, stand at its right, under the inspector. The inspector's Label and Status boxes are gone:
  the **Labels** toolbar and the new **Status** toolbar (a list of the project's statuses for the selected documents) set
  them; both show at first. New Text and New Folder are no longer in the binder's foot (the toolbar and the menus have them).
- **Two toolbars de-cluttered**: Show Invisibles is on Paragraph and Insert, Picture on Tools; Comment, Footnote and
  Annotation are on the Comments and Footnotes button only; the buttons of Speech Transcription and Translation Helper and
  the icon bar's Default Icon are no longer on a toolbar (the menus have them, and Customize Toolbars adds them back). A
  toolbar you arranged yourself was changed once in the same way; the rest of it stayed.
- **Read Aloud says what it does**: **Preparing Voice** until the first sound and whenever the voice waits for the next
  sentence, **Playing Voice** while it plays, in the bottom line, from Play to the end.
- **Read Aloud's speed test is right**: it measured the first sentence after loading, which is several times slower than the
  ones after it (on a small graphics card with 4 GB, Qwen3-TTS 0.6B: 7.9 times the sentence's length for the first, 1.8 for the others). It
  now measures how a reading goes on.
- **Live Sync off**: a project that this device hosts opens as any project, with no note; what you change reaches the other
  devices as one change when Live Sync hosts it again. Turning Live Sync on while it is open saves and closes it first and
  opens it again through Live Sync; if another device took over the hosting meanwhile, the changed texts are kept as recovery
  drafts. A copy of another device's project stays read-only, and its note names the device that hosts it.
- **Keep hosting when the last window is closed** has a tool tip that says what happens with it on and off, and the question
  when you close the last window says that a connected device takes over after about 30 seconds.
- **Texts**: the manual and SECURITY.md name Hugging Face also for Read Aloud's small voices; the manual says that 25 backups
  are kept; the Quick Start no longer calls the parts of the program add-ons, and names the functions it left out. The
  GitHub page is short, with the systems, offline use and the optional AI; the download page shows the buttons first.

## 0.103.0 rc2

- **Read Aloud with Qwen3-TTS is much faster on the processor, and nothing hangs any more.** The engine decoded every
  sentence several times over, could not be stopped meanwhile, and **Play** did nothing until it was done: a speed test of
  the model could block Read Aloud for minutes. In our measurements the same sentence now takes less than a quarter of the
  time; on most processors Qwen3-TTS still speaks slower than real time. **Play** works while the speed is measured (it ends
  the test), **Cancel** ends the test, a test that takes too long ends by itself, and a model that failed no longer blocks
  the others. The add-on **AI Engine** 1.2 comes with this version; with the older one Read Aloud is faster as well.
- **Read Aloud: another device chosen while a model is loaded** is used from the next reading on; until now the model stayed
  where it was. The speed line says on which device the model was measured. The 0.6B model is now offered for a graphics card
  with less free memory (calculated, not tried on a card). A small voice whose engine is missing is no longer reported as
  a model that is not installed.
- **Read Aloud: the voices have an order and the same loudness.** Female 1 and Male 1 are the deepest, Female 3 and Male 3
  the highest, with every model and in every language. A voice you chose before may sound like another one of the six now.
- **New: a Quillbinder PIN for saved passwords and keys.** The first time the program keeps one, you choose: the system's
  key store, or a PIN of your own. **File > Options > Encryption** has the choice as well and moves what is kept already.
- **Nothing asks for a password at the start any more.** Live Sync stays on, but starts only when you open a shared project
  or use it (or press **Start Now** on its page).
- **The wizard that makes your keys no longer hangs when the key store is locked**: it says that it waits, with **Stop
  waiting**, inside its own window; the note no longer covers the window in which your system asks for the password.
- **New: Ask to Join.** A paired device that has no access yet can ask for it from **Join a Project...**; the other device's
  writer picks the project and lets it in as an editor or a reader, or not. A join code now also works between two devices
  that are paired already.
- **New: Invite... in Hosted Projects**: in this network (the device you pair gets its access in the same step) or over the
  internet.
- **The options' window**: all points of its row fit without a scroll bar, and a page has only one scroll bar.
- **Texts**: "1 other device is", "1 change is": sentences with a number are right for one, too. Several messages of
  the encryption, until now in English only, are translated.

## 0.102.0 rc2

- **New: Read Aloud picks the voice that fits your computer.** Four voice models instead of two: **Qwen3-TTS 1.7B** for a
  graphics card of 8 GB, the smaller **Qwen3-TTS 0.6B** for a card of 4 GB, **Pocket TTS**, which reads on the processor
  alone and several times faster than it speaks (English, German, French, Spanish, Italian, Portuguese and, new for Read
  Aloud, Dutch), and **Phonon** for English on very slow computers. Automatic takes the biggest one your computer runs; the
  settings page lets you choose another. Kokoro, the small voice until now, is gone.
- **Live Sync: the button and the four status icons moved** to the bottom of the binder, next to each other, and to the
  bottom left of the editor while the binder is hidden. The icons now follow what Live Sync really does: they showed
  "offline" and "not connected" all the time. In composition mode they are at the bottom left.
- **Live Sync finds your devices.** Two devices with their pairing windows open did not find each other: since 0.100.0 the
  program refused its own announcement in the network (the id in it was too long), so that pairing worked only with an
  address typed in. It is sent now. The devices also look for each other in a second way (some routers and firewalls drop
  the first), start again after the computer slept or changed its network, and forget addresses that no longer work. The
  pairing window lets this device be found by itself, renews that while it stays open, and after a few seconds without a
  find says what to check and which address to type in on the other device.
- **Live Sync says where to begin**: the settings page says what to do in one network and what over the internet, the
  pairing window what to do for a device that is far away, and the Join window what is missing when it finds no project.
  After **Share This Project...** the window where you give your paired devices access opens by itself.
- **Live Sync and a locked key store**: while the key store asks for its password the program waits as long as you need (it
  gave up after 20 seconds). A shared project opens after that at the start of the program (it told that the Live Sync
  service did not start), Live Sync stays switched on when the password was not given, and after a failed try it can be
  switched on again without a new start of the program.
- **The sync server comes in two kinds**: a private one, as before, that only devices with its secret may use, and a public
  one that anyone may use (`--public` in its install script). **QB official connecting server** in Live Sync's settings is
  quillbinder.net, the public server of the project; until it runs as one, the program says so.
- **A shared project could not be shared again** after Stop Sharing in some folders (a cloud folder, for example): files of
  the old sharing stayed behind and were in the way. Stop Sharing now removes them, and sharing clears what is left.
- **The key store no longer asks for its password when you open the settings**: the sync server's secret is read only when
  Live Sync connects.
- **The code window of a pairing and an invitation's window open in front** of the window you are in, File > Options
  included, and stay when you close it: before, they could open behind it, and closing the options ended the pairing.
- **New: Save and Save As on the toolbar**, in blue, left of the trash can, also among the tablet's round buttons. Your own
  arrangement of the toolbar is kept; the two buttons are added to it once, and you can take them out.
- **Sticky notes**: the list of all notes (Window > Sticky Notes...) has **Go To** and **Delete** at every note. The question
  before a note is deleted can be switched off ("Do not ask again"), and on again in that list.
- **Translation Helper** keeps the results of sentences that did not change while its panel is open, so a long text is no
  longer worked through again at every pause in your typing.
- **Replace in the whole project, and Convert Quotes**: a document whose snapshot could not be taken is not changed any
  more (it was changed without one), and the result names it and says why. A change that you stopped says so, with how many
  documents were looked through, instead of looking finished.
- **Saving**: when the system reports that a folder could not be written to the disk for certain, the program now treats it
  as a fault and keeps its safety copy of the save; before, some of these reports counted as success.
- **Backups of an encrypted project** work in a folder only you can read, check that the plain files they need for a moment
  are gone again, tell you if one is not, and clean up what a crash left behind at the next start.
- **The start window** keeps a recent project whose drive is not connected: it is shown as not available, with **Locate...**
  and **Remove from List**. Before, it vanished from the list. **Create** is off until the new project has a name and a
  place, and a line says what is missing.
- **The search** finds all words of a long query: from the 65th word on they were not looked for.
- **Handwriting**: the lines kept for learning your hand are written and deleted safely, and a file that cannot be deleted
  is named.
- **Security**: the encryption library RNP has the fix of CVE-2026-144690 (a hole in its check of damaged encrypted data).
- **An audit of the whole program** for this version found and fixed: closing a shared project, or a window, could use memory
  that was given back already (a possible crash); when the folder of a project's host was set back to an older state (by a
  sync program or a restored backup), the other devices silently passed over its next changes: they now take the host's
  state, and what was changed on them since is kept as recovery drafts; a file that cannot be read for a moment (the
  personal dictionary, the lists of shared projects and paired devices, a note of the Scratch Pad) is no longer taken for
  an empty one and written over; the file with the pairings' secrets is readable by you alone; a web page nested without
  end no longer ends the program when it is imported.
- **Linux: the license list is complete again.** Help > Third-Party Licenses and the AppImage's list of licenses now also
  name the parts that are built into the program, with their license texts: ZXing-C++ (the QR code of Live Sync's
  invitations), and Botan, RNP, json-c, bzip2, QtKeychain and the EFF word list of the built-in encryption. Windows and
  Android already listed them.

## 0.101.0 rc1

- **New: Live Sync over the internet.** Your devices now keep a project in sync when they are not in the same network:
  at home and on the road, at your desk and in a cafe. Turn on **Sync over the internet (WAN)** on the Live Sync page and
  paste the server code of your own sync server; it only introduces your devices to each other, and your text goes
  straight from device to device, encrypted, never through the server. When no direct connection can be made, a help
  window says what this device knows about its network and what you can try. Off until you turn it on, and off again after
  a restart unless you keep it on. (On Linux the part "Live Sync over the Internet" in the Add-on Manager.)
- **New: invite a device over the internet.** A device that is not in your network can now join a shared project without
  being paired first: on the host choose **Invite over the Internet...** in the Live Sync menu and send the join code or the
  link it shows, or show its QR code to the tablet's camera. On the other device paste it under **Join with a Code** in **Join
  a Project...** (or open the link, or **Scan QR Code...** on a tablet). The code is good for 10 minutes and for one device,
  and the host is asked first, with the device's name, whether to let it in as an editor or a reader. The first time you turn
  on sync over the internet, Quillbinder asks whether invitation links should open it; a link never joins by itself.
- **New: Live Sync's status icons.** Four small marks at the bottom right of the editor say at a glance whether this device
  is online at the sync server, whether the project's connection runs in the local network or over the internet, whether this
  device hosts the project or works on a copy, and whether it is connected or sending changes (the arrows move). Each has its
  own shape and color and says it in words when you point at it.
- **New: Sync server.** For Live Sync over the internet, a small connecting server of your own on a Linux server
  (Debian 13, Ubuntu 24.04 or 26.04) helps your devices find each other, and its install script sets it up in one step.
  Your text never goes through it, only your devices (with its secret) may use it, and its log keeps no addresses; it
  keeps itself and its system up to date. Every release carries it as `quillbinder-sync-server-<version>.tar.gz`, with a
  button of its own on the download page, and the script prints the server code you paste into Quillbinder once.
- **Toolbars**: the icon bar and the Labels bar no longer show the words "Icon:" and "Label:" in front of their buttons,
  which only took space. Pointing at a bar's free space shows its name, and every button still shows what it does.
- **New: Sticky Notes.** You can never have too many sticky notes, so here you go: notes at the left or right edge of the
  editor, beside your text. **Insert > Sticky Note...** (Ctrl+Alt+J) or the note button in the editor's header, then a click
  where the note goes. A note belongs to one document, to the whole project, to the program (every project) or to a place in
  the text, which it follows as you write. Five colors, the program's look in light and dark themes, on a tablet a tap opens a
  note. The notes of a project are kept in the project itself: they move, are backed up, go to the other devices with Live
  Sync and are encrypted with an encrypted project. **View > Show Sticky Notes** hides them for a while; **Window > Sticky
  Notes...** lists them all. A part of the program, made from the add-on Sticky Notes 1.2.1, whose author gave its function to
  the project: its notes are taken over, and that add-on is no longer loaded.
- **Live Sync**: when a device ends a connection (for example the host stops sharing), it now waits a moment for the other
  device to close its side first. Before, the last messages could be lost on the way, and on Windows now and then they were:
  a device whose host had stopped sharing then did not learn of it and kept trying to connect.
- **The automatic save no longer holds up typing**: it takes what you changed at that moment and writes it to the disk
  beside your work, so a slow or busy drive does not make the keys wait (on test machines a save waited up to 2 s on a busy
  disk, and up to 10 s now and then on GitHub's Windows machines). "Saved" shows once the files are on the disk; what you
  type meanwhile goes into the next save, which follows at once. File > Save, closing, quitting, a backup and Save As wait for
  a save still being written. A project shared with Live Sync saves as before, in one step.
- **Projects in Scrivener format** are now written as projects in Quillbinder format are: the automatic save writes the
  working copy and then the files of the .scriv in threads of their own, so a slow disk no longer holds up typing; and opening
  a large Scrivener project whose .scriv changed elsewhere writes its working copy while the window keeps answering (on
  GitHub's Windows machines this took more than 10 s and showed as a program that does not respond). File > Save and closing
  still write the .scriv at once.
- **Profiles**: a profile renamed by a change of case only ("work" to "Work") could still be listed under its old name for a
  moment, when the file was written again within one tick of the disk's clock (Qt reads such a settings file again only when
  its size or its time changed). A profile file written again now always gets a later time.
- **Handwriting** (Both): ink written over the editor at the same height as a row of the writing pad was taken into the pad's
  line and read together with it as one picture; the two are now two lines, each read on its own.
- **Android**: the notice that another computer opened the project (and the notices of a failed save) no longer takes the
  typing keys on a tablet: it lies inside the main window, over its lower right corner, instead of coming up as a window of
  its own, which the tablet brought forward with the keys. A Space meant for the text could press its button before.
- **Android: a model file of your own for Speech Transcription.** The add-on Transcription Model now works on a tablet too: its
  test transcription runs in a service of the app in a process of its own (an app cannot start itself again, as the add-on
  does on Linux and Windows), so a damaged model file ends only that process and the app says why. A version of the app
  without that service (0.100.0) says that the check needs a newer one.
- **The mind map's overview**: a click or a tap on the grip in its corner that does not drag moves the view there, as a click
  anywhere else in the overview does; only a drag from the grip changes the size. On a tablet the grip is large, and a small
  overview was mostly grip, so a tap there did nothing. The grip now takes at most a third of a small overview's shorter side
  (at least 20 px), so it no longer covers the frame of the part shown.
- **Android: audio and video in the editor** play now: the player looked for Qt's FFmpeg part where Linux keeps it, and on
  Android Qt keeps its parts under other names in the app's own library folder, so every audio or video document said that
  this part is missing. Found by a new case of the tablet test (A-M01).
- **Android: Record only with the screen off** really goes on now. The recording ran in the window's part of the app, which
  Android's Qt stops while the app is away, even with the recording's notification shown: the sound of that time was lost
  (on the test tablet 8.5 s of 23.6 s were kept), and after 8 s without sound the recording could end as if the microphone
  were gone. The recording now runs in a part of its own that keeps going; found by a new case of the tablet test (A-S01).
- **Compile to PDF**: the compile window also gets its turn to be drawn between the PDF's long steps (the layout of the
  whole text, the pages written with their fonts, the bookmarks), not only between paragraphs and pages. (On Windows a
  session's first PDF of a large project can still stand still for a few seconds at its start; to be looked into.)
- **Android: crash reports from Android's record.** A crash whose record Android keeps only after the next start (a
  crash in the program's code can come in late) is now reported at a later start; before, the app remembered only the
  time of the newest end it had looked at, and such a record, with an earlier time, was never reported. Found by the tablet
  test (A-C01).
- **Android, a tablet held upright**: switching the small interface off gives the side row (binder and inspector) its height
  back exactly; it came back a little taller (17 px on the test tablet), because the toolbars took their rows only after
  the sizes had been set.
- **Android: the mind map's Copy and Paste** keep the notes and the lines between them: Android's clipboard carries only
  text, so the app keeps its own last copy, as it already did for formatted text.
- **File > Options**: the settings of the writing tools that sit on the General page (the Scratch Pad's folder and its kind of
  notes) say in their tool tips where they are kept, as every other option does; a spelling language in use whose dictionary
  is not on this device is shown as such in the list instead of another language; and File > Options > Keyboard lists the
  writing tools' commands under their menu (Edit > Writing Tools), not under "Other".
- Build side, no change for writers: the checks that failed now and then on GitHub's machines were made steady (Live Sync's
  forged presence message waits for the links to settle on every system; the right-click menu's time on an emulated tablet
  takes the emulator's time factor); a failing Windows suite's text is printed into the job's log; a machine of a short
  Windows system test that gets no case ends as a success; the real-model checks give each suite a data folder of its own
  (on Windows a Kokoro model installed by one suite made another's check find a usable model) and take a file's checksum
  from standard input, and the Windows system test's build stage builds their four suites.
- Build side, no change for writers: the audit's rules for the Windows release reach the Linux and Android releases and
  the official add-ons too: every job that holds a signing key runs in the environment "release" (limited to the main
  branch); an add-on's signing job drops the release key once it has vouched for the add-on key, and checks the author's
  packages with the project's own tools before it signs them; `tools/addon-entry.py` refuses a line break in a build step
  and a backslash or a drive letter in a path for every system (it did for Windows only). A check on every system makes
  sure that its engines and dictionaries come from its own release.
- Build side, no change for writers: the full test on the emulated tablets runs 29 more suites; one (v0990l, the small
  interface of Linux and Windows) is listed with its reason in `packaging/android/android-tests.sh`. The test apps link Qt
  Multimedia (Speech Transcription's part did not load in them, item 160); values the program keeps once for all its parts
  are defined in one place (each suite on the tablet is a library of its own and had a copy of each); a check that needs a
  program an app cannot start (openssl, Python, a second process of itself) or a drag with the mouse says so on the tablet
  and leaves that part out. The system test's lock case (C-31) takes the app's own process as the running program on a
  tablet (an app sees no other app's process), its writing-tools case (S-A02) closes a tool's own window after its
  picture, and its cases of the upright small interface (S-S01, S-S03) turn the tablet's screen instead of resizing a window
  that fills it. Every timing gate of v0605 takes the emulator's time factor on the tablet (its right-click menu's did).
  The system test's cases find a writing tool's object as the program does on Android (the speech cases S-R01, S-R05,
  S-R06 and U-23 did not find the loaded tool there); the speed ramp S-D05 no longer counts the step that ends it as a failed
  check; A-A01 checks Translation Helper 2.0 (its models, its panel in the inspector) instead of 1.x. A failing Windows
  suite's text is now really printed into the job's log (it was read from a folder that had been packed away). A suite now checks the system's own memory readers on every system (item 115: on Android, ActivityManager).
- Build side, no change for writers: seven new cases of the system test on the emulated tablet (item 159): the small
  interface's three choices and the choice kept at a new start (A-U01), a passphrase in the Android Keystore read back after
  a new start and never kept as plain text (A-E01), a sound file played, paused and stopped (A-M01), Read Aloud on a tablet
  without the AI engine (A-R01; the reading itself on the tablet's processor comes with item 162), Record only while the
  screen is off (A-S01), handwriting with Android's own stylus events and a finger that scrolls (A-H02), and a crash with
  its report at the next start, of the program's code and of Android's part of the app (A-C01). The tablet script does steps
  from outside for them (Android's input command, the screen off and on, Android's own crash of the app), counts a planned
  crash as planned, gives the app the microphone and the notifications (Android's question about them is a window of its own
  that no case can answer, and it covered the app at the next start: the speech cases' check afterwards did not start), and
  puts Media Playback's part on the tablet beside Speech Transcription's.
- Build side, no change for writers: a new check (suite `lsx`) runs Live Sync between two separate programs, pairing,
  sharing, joining and editing in both directions; on every push it runs between the Linux program and the Android app on an
  emulated tablet. Three checks that failed on Windows or the tablet only because of how they were set up were corrected
  (v0920, v0211, v0100p).

## 0.100.1 beta

A small update for Linux: fixes and build changes, no new functions.

- **Live Sync**: a connection whose first bytes arrive before this device has set up its encrypted channel no longer loses
  them (both devices waited until the handshake timed out). Windows 0.100.0 had this fix; it is now the same on every system.
- The full AppImage installs the program's own parts only on a real start, as the small AppImage does: a call that only
  asks or checks something (`--version`, `--versions`, `--selftest`, an install by hand) runs the program as it is, and
  the parts are installed by the AppImage's own program also when a program update is active.
- The passphrase the encryption suggests (six words) is drawn again when the strength meter would rate it below 70 bits, so the
  suggestion never looks weak (a draw of short words could show about 65 bits).
- Build side, no change for writers: the AI engine's dependency pack no longer builds llama.cpp, which no function has
  used since 0.100.0 (the engine package has not carried it since then), and the security watch no longer follows it.
- Build side: the test counts (`tests/check-counts.txt`) are written anew by this version's full test.

## 0.100.0 beta

**A security update for Linux** (`packaging/update-feed/security.json`): it closes the holes the audit of this version found in Live Sync (the peers' identity and the discovery keys, LIVESYNC-5, -11), in the encrypted project's password checks (REST-1, -2) and in the model downloads (the pinned checksums); the update window says "recommended (security)" to everyone with an older version.
- Fix (item 143, the release's full test): File > Options > Keyboard shows the command for a shortcut in every program with the program's file name only, so a program in a long folder keeps the line short; the whole command is in the tool tip and copied by Copy Command.
- Fix (item 143, found by the release's full test with Translation Helper built): its options page keeps every paragraph to one line (the replacements' explanation is a tool tip), and a "Details..." link to the last part of Help > About > AI models scrolls there also when the text's layout ends late.
- Fix (the release's check of the full AppImage): **the self-test no longer ends with a crash** ("double free or corruption") when the AI engine is installed: a self-test returns without the event loop, so the AI's threads (the engine's load, the model registry's unloads) and the tools are now ended before the program's objects go, as at a normal quit.
- Build side: the AppImage's start script installs the program's parts only on a real start; a call that only asks or checks something (`--version`, `--versions`, `--selftest`, an install by hand) runs the program as it is (the release's AppImage check: a self-test in the same call as the first installation of the parts ended with exit code 127 on GitHub's release machine).
- Build side, no change for writers: espeak-ng (for the Kokoro voices' engine package) is a ready-made dependency pack like FFmpeg and the others, built in the release's clean container; without a pinned pack it is built from source as before.

**Texts that still described removed or changed things:** the messages and the manual no longer speak of the add-on Speech Transcription (a built-in part), a speech model from another address, a smaller speech model, or installing Web Page Import, Scratch Pad and Media Playback as add-ons; they point to the Add-on Manager (switch on, Repair Parts).

**Live Sync does not work with 0.99.x any more (LIVESYNC-6, -12)**

- Live Sync: a project of about 100 documents or more could not be copied to another device (the link was closed for too many messages at once); fixed. A change of one text on the host no longer rewrites the whole project file (large projects: about 0.2 s less per change).
- Live Sync: the host of an encrypted project of 1,000 documents no longer stalls for about 0.2 s at every change of a text. The counts of the changed documents are written a moment later (2 seconds after the last change, at the latest 10 seconds after the first), sealed on a thread of its own, and nothing of them is lost when the project closes.
- Live Sync has a new protocol version (pairing, discovery, the link's first message, the session). A device of another version is refused at once with the message "This device runs another version of Quillbinder's Live Sync. Update both devices to the same version."; both devices need 0.100.0 or newer.
- Devices paired with 0.99.x are not used any more: the Live Sync page marks them "pair again" and they are paired again once. This device no longer announces a fixed id for them.
- A device that was away for so long that the other devices shortened their record of who hosted is told to leave the project and join it again.
**Fixes after the first full test**

- **Translations stay when the text files are updated**: The About window's AI models tab, the dictionary offer, the key store messages and the Read Aloud voice names are written through small helpers that the translation tool could not see; their texts are now marked, so updating the translation files no longer drops their translations. German texts for eight messages that had none were added.
- **Read Aloud stops when its project or its window is closed**: Before, the reading could go on with no window to show it.
  At the end of the program a reading that is inside a slow step of the speech model is no longer waited for without limit.
- **Translation Helper in the inspector:** in the narrow inspector the buttons Translate Back, Into Editor and Copy (and
  Stop and Window) are in two rows and whole, no longer cut in half.
- Under File > Options > Keyboard and in the Scratch Pad's settings the long explanation of the shortcut for every
  program is a tool tip; the line shows only the short sentence.
- A download whose file is not the one the catalog names leaves nothing of it in the model's folder.

**Live Sync: a key for each paired device, and the device's key hidden from strangers (LIVESYNC-11, LIVESYNC-5)**

- Each pairing has keys of its own. This device announces on the network one hourly name for each paired device, and only that device can recognize it. Removing a device ends only its keys: the other paired devices keep finding this device, also those that are offline, and nothing has to be done on them. A device removed earlier can no longer recognize any name this device announces. Pairings made with an earlier 0.100.0 test build (one key for all devices) are marked "pair again".
- A device no longer shows its long-lived certificate to whoever connects. The connection starts with a throwaway certificate that is new every time; the device's own key is proved only inside the encrypted channel, and only to a device that shows it is paired. Someone on the network who is not paired sees nothing that identifies the device across networks. A proof that does not fit ends the connection. Pairing is as before (the six digits); the device's key is shown to a device that asks only while the pairing window is open.

**Less text on the settings pages (item 143)**

- The pages of File > Options keep their controls and at most one short line; the long explanations are now tool tips of the control they explain, or (for the AI functions) are in **Help > About**.
- **Help > About** has two tabs: **About** (as before, with the Third-Party Licenses button) and **AI models**: every model of the catalog with what it does, its maker, size and license, the memory rules and core setting that apply to all AI functions, the explanations of Read Aloud, Speech Transcription and Handwriting, and Translation Helper's licenses.
- Read Aloud, Speech Transcription and Translation Helper show the line "Made by an AI model on this computer." and a small **Details...** link; General > AI Models and Handwriting have the link too. It opens About on the tab AI models at the part of that function.
- Developer side: the new tool interface `ToolLicenses` (1.4) lets a tool hand its license text to About (Translation Helper does); a tool opens About at a part with the main window's slot `showAboutPart`. New suite v0100l.

**License: GNU General Public License 3 or later**

- **Quillbinder is under the GNU General Public License, version 3 or (at your option) any later version** (SPDX `GPL-3.0-or-later`) from 0.100.0. This lets the program use parts that are themselves under the GPL, such as the phonemizer espeak-ng for Read Aloud's voices. `LICENSE` is the GPL 3 text, `NOTICE` says so and names the project and its source. Whoever passes the program on, changed or not, keeps the same license and offers the source code.
- **Earlier versions stay as they were**: 0.80.0 to 0.99.x under the Apache License 2.0, up to 0.70.0 under the Zero-Clause BSD license; copies of them keep that license.
- About, Help > Third-Party Licenses (its first entry is now the GPL text with `NOTICE`), the manual (all eleven languages), the Quick Start Guide, README, THIRD-PARTY.md, the AppStream file, the release text and the Windows and Android license lists say so. `docs/official-addons.md` and the developer guide tell add-on authors, neutrally and without legal advice, to choose a GPL-compatible license for add-ons that load code into the program.

**The official add-ons become parts of the program (item 145)**

- **Twelve add-ons are parts of {{APP}} now**: Paperback A5 compile format, Web Page Import, Word 97-2003 Import, Media Playback, the Scriptwriting pack, Speech Transcription, the Memoir project template, Extra Themes, Name Generator, Scratch Pad, Text Statistics and Translation Helper. They come inside the AppImage and inside the program update (`usr/share/quillbinder/builtin-addons/`, `builtin-addons/` beside the program file of an update) and are installed once per program version, before the plug-ins load, with the window of the full version. They are no files of their own on the release page any more, which declutters it and the menus. The list is `packaging/builtin-addons.txt` and `addons::builtinIds()`.
- **What stays an add-on**: Extra Video and Audio Formats (only the full AppImage has it, the two AppImages stay), the three engine packages (AI Engine, Handwriting Engine, Kokoro Engine: they are not on the official list and stay the optional downloads they were) and the new add-on Transcription Model. The full AppImage carries the extra formats, the three engine packages and the Transcription Model beside the parts.
- **The nine spelling dictionaries (Spanish, French, Indonesian, Italian, Dutch, Polish, Portuguese (Brazil), Russian, Turkish) are downloaded when needed**: choosing such a language under File > Options > Corrections (page Spelling), or the program's language under File > Options > General, asks "Download the French dictionary (0.3 MB)?". On Yes the project's package of this version (`dictionary-fr.qbpkg` on the release) is downloaded, must carry the project's signature, and is installed; No fetches nothing. Nothing is checked before the question.
- **Add-on Manager**: a section of its own lists the built-in parts and the downloaded dictionaries, each with a tick to switch it off (its commands leave the menus after a restart, as for every add-on); only a downloaded dictionary can also be removed. A part stays on disk.
- **The update from 0.99.0** (by the program update or by a new AppImage) keeps each add-on's on/off state and settings: an installed 0.99.0 add-on of the same id is replaced by the part (the state file is not touched), a part installed in the same or a newer version is not installed again, and nothing is installed twice. The parts' own version numbers stay as they are in their manifests (they are signed with the program: the AppImage's or the update's signature covers them; the add-on key stays for add-ons).
- **For the other systems** (their own parts): the same code installs the parts on Windows from `builtin-addons\` beside the program and for Android from the APK; `docs/dev-notes/runtime-and-addons.md` lists what their builds must do.
- Checks: suite `v0100h`.
- **Audit fixes of the parts and the dictionary downloads (BUILTIN-1 to 12, suite `v0100r`)**: each program version installs its own set of parts (a program update's folder when it runs, the AppImage's folder otherwise), also when a newer part is installed (the way back to an older version); the AppImage's start script runs its helper as the AppImage's own program and no longer counts it as a start of a program update; only packages that are parts (id, kind, file name; the update's packages by the SHA-256 of its signed list) are installed from those folders; an unsigned package with a part's id is refused and an installed copy that did not come from the program's folders is no part (it can be removed and never keeps the real part out); a part with a damaged or missing file is installed again, a failure is told in a window and at the next start, the Add-on Manager has **Repair Parts**; two processes never install at the same time (lock) and the start shows a window; a writer who had add-ons before is told which parts came back, switched on; the packed copies of the parts are kept only for the running, the active and the previous version; a dictionary download stops at twice the dictionary's size; a switched-off dictionary is shown as such and the choice offers to switch it on; a part made for a newer program is not loaded.
**Read Aloud: Kokoro for slower computers (item 141, engine and core; the page follows in another package)**

- **Kokoro-82M (8-bit)** reads English and German on computers that are too slow or have too little memory for Qwen3-TTS: about 100 MB, two voices
  in English (Female 1 and Male 1) and one each in German (Victoria and Martin). Release `models-7`, made on GitHub by `models-7.yml`: the English
  files are downloaded and checked by their SHA-256, the German voices are exported to ONNX and quantized, and each voice is checked by a synthesis
  (sound of 1 to 12 seconds, loud enough, no clipping); a German failure never stops the English files. The catalog lists the three models as not
  published yet until the release exists.
- **Automatic choice**: Qwen3-TTS reads unless its speed test says it is slower than real time or it does not fit the memory; then Kokoro reads
  (when installed). The setting `engine` (Automatic, Qwen3-TTS, Kokoro) overrides. Kokoro has no style, emotion, expression, liveliness or seed;
  speed, pitch and pauses work as before. The core API for the page: `Settings::engine`, `chooseEngine`, `controlsFor`, `speedTestModel`.
- **The engine package "Kokoro Engine"** (`libqbkokoro`, ONNX Runtime and espeak-ng's data for English and German, about 20 MB) turns the text to
  phonemes with espeak-ng (GPL-3.0-or-later, built static) and runs the model; it is installed with the first Kokoro model.
- The pronunciation list is applied before the text is phonemized. New suites `v0100i` (C++) and `models7` (Python), a system-test case S-J06.
**Translation Helper 2.0 (item 148; add-on `addons/translation-proofreading`)**
- **The audit's fixes (add-on 2.0)**: closing the program while a model loads no longer freezes the window or leaves the worker running into deleted objects (the wait lets the program answer the worker, nothing is asked of the program after the close began, the writer is told what is awaited); changing from Qwen3 1.7B to 4B frees the old model before the program is asked for room, and the program can unload a model while only a lookup or the warm-up runs; an old result offers no word menu and Copy, Into Editor and Translate Back are off while the result of the changed text is on its way (an open menu closes when the text changes); moving the panel to the window and back takes a run along; a double click and the resting click look words up in a thread of their own (dictionaries are read without holding up other lookups, and a dictionary read only to guess a language is let go again); a damaged dictionary file is refused (declared size, a cut last line); a special token such as the chat model's turn marks written in the text is plain text; Stop discards the sentences that were cut off while being written (they stay as you wrote them); a prompt used once (a single word, other words for a word) no longer keeps a model state in memory, and at most two are kept; the old model folders are removed only after a question, and a link to a folder is only unlinked; the update from 1.6 no longer carries the language lists over (the input language starts at Automatic, so English text is proofread as in 1.6); the description no longer says that a loading model can be stopped: it finishes loading first. The ten translation files have every text (the nine other languages as unfinished entries).

- **The fault of item 144.** After a few words or short sentences the status stayed at "Stopping..." or "Loading...": the engine held its one lock for a whole run and called the progress report inside it, and the registry wrapper's report asked the engine what was loaded, which takes the same lock. The engine now locks only its table of models (each model has its own lock for its runs), and the wrapper keeps its own table. A check with the engine's old locking stands still before the fix and passes after it.
- **Rebuilt around one job queue**: one model in use at a time, one job at a time, every job cancellable; a new input or setting replaces the one that runs; a model that is loading can be stopped (the load itself ends first, its job is dropped). Nothing is carried over (no cache, no Reset).
- **Four panes** (input, settings, output, explanation; sizes adjustable; Ctrl + wheel zooms the pane under the pointer), the tab in the inspector and a window of its own with the settings across the top. New settings: the language of the text or Automatic, the language of the result, style Correct / By meaning, tone Formal / Informal / Novel, task Proofreading / Translation / Automatic. Buttons: Translate Back, Into Editor, Copy, Stop, Window. Gone: the model list in the panel, Swap, From Editor, Live, Check, More Formal, the model's other words, Reset.
- **A single word** while typing: meanings by word class, Similar words by class and Related words (WordNet's related forms, broader and narrower words; other languages: their Wiktionary dictionaries). Double click: the dictionary description in the explanation; a click that rests on a word of the input: similar words; a click on a colored word of the output: Use this word.
- **Qwen3 1.7B (default) and 4B do everything**: translation between any two of eleven languages and proofreading in all eleven; OPUS-MT and CoEdIT are removed from the catalog. The settings of 1.6 are moved; the files of the removed models are listed with a button that removes them.

**Read Aloud: one model, more control (engine and core)**

- **One model**: Qwen3-TTS 1.7B (Q8_0). Pocket TTS and its libraries (llama.cpp's libmtmd) left the AI engine package, the catalog, the license list and the manual; the smaller Qwen3-TTS models are no longer offered. The engine's interface is version 3 (temperature, pitch); versions 1 and 2 are still served. The settings of 0.99.0 move over; the files of the models no longer offered are listed (path, size) so that they can be removed.
- **Settings of the voice**: temperature (unset: the model's own), a fixed seed, speed, pitch, a pause after a sentence and after a paragraph, and the pauses inside sentences scaled from the model's own gaps.
- **Style clips** come from the style packs of the release `models-6` (`styles-<lang>`, 25 clips per voice); the voice packs stay as a fallback.
- **A pronunciation list per project** (word, respelling), kept in the project file: it travels with backups, encrypted projects and Live Sync.
- The core can say whether the model is installed and usable; Read Aloud tells when it waits for the next sentence.

**Speech Transcription 1.11: record first, one model, the add-on "Transcription Model" (item 140)**

- **No live transcription.** The microphone button only records; the writer starts the text with **Transcribe** or **Transcribe All**. "Transcribe live" and
  "Write into the text as I speak" are gone from the options and the menus; **Insert at Cursor** stays. A transcription shows a progress bar and can be
  cancelled.
- **One model**: `ggml-large-v3-turbo-q8_0.bin` (874,188,075 bytes, SHA-256 checked), always from whisper.cpp's files on Hugging Face (Qt Network, all
  systems). It is a catalog entry (`whisper-large-v3-turbo-q8`, with a per-file `url` that the catalog now understands). The other models, the field for
  another address, "Use a File I Downloaded" and the add-on's own model folder are removed. A failed download shows the error with the hint "Another model
  can be installed via add-on."
- **Transcribe is struck through while the model is missing**; a click opens the download window (new `ToolHost::showAiModels`, interface 1.4, API 140).
  Recording works without the model.
- **From 0.99.0 on** the old model settings switch over to the one model at the first start; the old model files are listed for removal in the download
  window.
- **New official add-on "Transcription Model"** (`addons/transcription-model`, `official-addons/transcription-model.json`; Linux and Windows, Qt only): the
  writer picks a whisper.cpp model file; it is checked for its format and by a test transcription of a short clip in a separate process of the program
  (`--check-asr-model`, `core/AsrCheck.*`), so a bad file cannot crash the program. While the add-on is on its model replaces large-v3-turbo; without it
  large-v3-turbo applies again (downloaded if missing). The Speech plugin finds a model of an enabled add-on through `contentDirs`.
- Checks: suite `v0100g`; the speech suites v061, v0990m, w4c and the interface checks follow the changes.
- **Audit fixes of the area (suite `v0100p`)**: the model check starts through the AppImage and `--check-asr-model` is handled before the program loader,
  so a check can never switch a program update off; the check runs at low priority, first in line for the out-of-memory killer, with its error output
  dropped and a 5-minute limit; the dialog and the manual say that the check finds broken files, not hostile ones. A transcription that fails (the model
  does not load, a piece fails, the text file cannot be written) is treated like Cancel: no text that looks complete, the recording is kept, the queue
  stops, the error is shown; a recording is deleted after its text only when the run had no fault and the text is not empty, and never for good when the
  trash cannot take it (Delete and the option ask or keep). Record is refused visibly while a text is being written (button disabled, message). Write
  errors while recording (full disk, drive gone) and a microphone that disappears end the recording with a message and keep what was recorded. WAV files
  are read by one checked reader (`core/WavRead.h`: chunk lengths unsigned and inside the file, formats named, 64-bit float read, blocks, no division by
  zero). Cancel stops the model's call and skips the waiting pieces. A waiting recording that cannot start no longer stops the queue; renamed or deleted
  ones leave it. A model file of your own counts only while its size and modification time are those it was checked with. The panel looks at the model
  only while it is shown. Both add-ons need Quillbinder 0.100.0; Speech Transcription 1.11 refuses to run (and keeps the settings of 1.10) on an older
  program; Transcription Model is not offered for Android (it needs a second process). The model's address names the pinned commit of whisper.cpp's files.
**Read Aloud: the settings page, voices (presets) and the pronunciation dialog (items 136 and 138)**

- **Read Aloud has its own top point in File > Options** (it was a page of General), with the pages **Voice** and **Pronunciation**. The row of icons has twelve points; its icons and
  cells are smaller (26 px; cells as wide as the longest name needs) and the row scrolls when the window is narrower, so that the row fits the small interface and the tablets.
- **The page** uses the short model form (`AiEngineBar` + `AiModelForm`, no engine or size menu; the form's language row is switched off with the new `setLanguageRowAllowed(false)`),
  the language, the device and the model's speed test. Sliders: speed, pitch, pause after a sentence, pause after a paragraph, pauses inside a sentence, liveliness (five steps around the
  model's temperature); the tick **Same reading every time** (fixed seed); **emotion** (whiny to happy) and **expression** (calm to active) in five steps each, choosing among the voice's 25 style clips.
- **Voices (presets)** (`core/ReadAloudPresets.*`): today's six voices in three styles are built-in presets per language; the writer adds, changes, copies and removes own ones, hides
  built-in ones, and a **tick** per preset decides what the toolbar's drop-down lists (the six Neutral ones from the start). Kept per computer in the program's settings. A setting of 0.99.0
  (voice and style) becomes the built-in preset of both. The toolbar's drop-down lists the ticked presets (`readAloudPreset:<id>`) instead of the Voice, Style and Speed groups.
- **The pronunciation list** (`ui/PronunciationPage.*`, `ui/PronunciationDialog.*`): per project, a dialog per word with the respelling, a help text per language (seven, generic examples) and a **Play**
  button (the respelling with the current voice; struck through without a model, a click opens the download window). The reading applies the open project's list.
- The removed models' files (`removedModelFiles()` of Read Aloud) are wired into the download window's list (`ai::setRemovedFilesProvider`, set where the Read Aloud bar is made).
- `Settings` has `speedRate` (the slider's speed; 0 means the old Slow/Medium/Fast id) and `presetId`.

**Read Aloud: the style clips (release `models-6`)**

- **25 style clips for each of the six designed voices** in each of the seven languages (5 emotion steps from whiny to happy x 5 expression
  steps from calm to active), made on GitHub by the new workflow `models-6.yml` (`tools/models/style-clips.py`, `style-clips.cpp`), packed as
  `read-aloud-styles-<language>.zip` with an index file. Each clip is checked for length, loudness and clipping, for the same speaker (against the
  voice's middle clip) and for being understood (whisper.cpp, word error rate); a clip gets up to three seeds and the best try is used when all three
  fail. The three styles of 0.99.0 are points of the grid (calm 3/1, neutral 3/3, action 3/5). The packs are listed in the program's catalog as not
  published yet until the release exists; the program side follows in another package. The release `models-5` is not touched.

**The AI model menus and the download window (item 135, AU-08)**

- **One short form of drop-down lists** (engine, language, size; each only where the function has a choice) replaces the long lists where an AI model is chosen
  (`ui/AiModelForm.*`, a reusable component with a documented API). Every model of the catalog is listed, downloaded or not (marked "not downloaded").
  Applied to the Handwriting install dialog (the engine line `ui/AiEngineBar.*` and the menus) and, as the button **All Models...**, to File > Options > General >
  AI Models; Read Aloud, Speech Transcription and Translation Helper can use the same components in their own packages.
- **The download window** (`ui/AiModelWindow.*`): opens when a model that is not downloaded is chosen, and with **All Models...** for every function. Per model:
  size on disk, memory, **whether it fits this computer** (the memory rule of the AI models, `core/AiModelInfo.*`), state; Download, Remove, Cancel with progress.
  It also lists the **files of removed models** (0.99.0's models that the catalog no longer has) with their sizes and removes them on request; the list comes
  from `ai::removedModelFiles()`, which takes the core's own list through `ai::setRemovedFilesProvider()`. Modal windows (File > Options) are blocked by it, not the other way.
- Fix (audit AU-08, Low): **a stopped model download goes on where it stopped**, as the manual said. The partial file is kept, the next download asks for the rest (HTTP
  Range), the bytes already there go into the SHA-256, and the whole file is checked at the end; finished parts of a file in parts are checked again and not fetched
  again. A server that answers 200 or 416 gets a fresh start of that file.
- Checks: suite `v0100f` (49 checks, with a local HTTP server that does ranges, one that does not and one that answers 416); the tablet fit test has the new windows.
**The system test's harness and its investigations (item 129), the tests' locale (item 131), a measurement tool (item 132)**

- Fix (S-Z01): **the program never hangs at the system's key store**. When no Secret Service or KWallet answers (a desktop where the call to start one hangs), the wait ends after 20 seconds: the passphrase is then not remembered and the window says so ("could not be kept in the system's key store, so it is asked for once in each session"); the key store is not asked again in that session. A writer who needs longer than that to answer the key store's own question (for example a wallet's passphrase) gets the same note, and types the passphrase once per session.
- Fix (S-I11): **Delete Old Snapshots checks the save that follows it** and tells a failed save in the same window as a failed deletion (before, the result was dropped).
- System test (no change for a writer): the style rows of the scrolling Format > Style list are clicked by their name and the callers check that (S-W04, S-K01, S-K02); X-04's folder of another user is skipped without root ("skipped: needs root"); S-W17 compares the combinations of a dead key and a vowel as facts (the compose table of the machine decides them), every other key as before; S-I11 names the unsaved documents when it fails.
- Tests: every test program starts with the C locale as its default (`tests/test_locale.cpp`, linked by `tests/CMakeLists.txt` into every program), so that the number formats the checks compare ("11.0 pt", "44,825", "1.5x") do not follow the computer's `LANG`.
- Tool: `qb_ls8_tests --measure <folder> --docs <n> --pad <bytes> [--encrypted] [--text <bytes>] [--host-time]` also writes the host's time per commit (project file, ledger of 10,000 entries, both together; p50, p95, p99, max) into `results.txt`. A measurement only; the program is not changed by it.

**Live Sync faults, part a (system test S-F04 to S-F08; audit AU-25, AU-26)**

- Fix (S-F06): **a shared project opened with Live Sync off is read-only in every place that edits**: the text and notes editors take no keys (before, they took keys and the save said "Saved" while nothing was written), the title field, and the commands that change the binder (new document and folder, rename, move, trash, duplicate, split, merge, convert, group, import) are off, and the status bar says why. The same holds for a device with the Reader role, and the editors follow the role when it changes.
- Fix (S-F07): **an encrypted shared project can be hosted again after a restart** (the message was "membership.json is damaged": the service of the program opened the folder before it was in the vault, so Live Sync's own files were read as they lie encrypted), **and the joined copy no longer holds its texts encrypted twice**: the files a host sends are already as they lie on its disk, and the copy put its own seal on them once more. The copy's own Live Sync files, written before its folder was known as encrypted, are written again encrypted when the project's marker has arrived.
- Fix (S-F05): **right after Stop Sharing (or Leave, or being taken out) the windows of the project take keys**: they open it again at once as a project of their own, instead of asking a service that no longer knows the project for a lock (they took no key until the project was closed and opened).
- Fix (S-F08): **Take Over of a recovery draft changes the document**. The window compared the draft's text with the text it read last, which after the lost lock was still its own typed text, so it found "no change" and sent nothing while the window said it was done. The window's text is read anew before the draft is put in.
- Fix (S-F04): **drafts made at the reunion are counted**: the device that returns after a split and hands over its edits as drafts now shows them in **Recovery Drafts...** (before, only the unsent changes were counted, the menu entry stayed off and the tab said "No recovery drafts").
- Fix (AU-25): **a big file that Live Sync places into a project (the host's and the copies' media) is copied from the received file in pieces** (1 MiB), no longer read whole into memory first. An encrypted project, or a window of the project in the same program, still passes the content through memory.
- Fix (AU-26): **the wallet's secrets and the device key leave no plain copy behind**: the buffers that held them (the master passphrase as bytes, the text sealed into the file, the entries replaced or removed, the device key as it is loaded) are overwritten when they are no longer needed.
- System test (no change for a writer): S-F04 to S-F08 pass; the new suite `v0100a` (a read-only follower's editors, `SaveBatch::stageFile`, the wallet).
**Live Sync faults, follow-ups (system test S-F01, S-F06, U-29)**

- Fix (S-F06): **the inspector's title and synopsis, the comment cards, the corkboard's cards and the outliner's columns take no input while this device may not change the shared project** (Live Sync off, the Reader role, no connection), and take it again when it may. Before, they took input and the write gate kept it away, so what was typed was lost without a word.
- Fix (S-F01): **keys typed in a moment of reconnecting are no longer lost**: the editors, the inspector's fields, the cards and the columns are read-only only for a fixed reason (the Reader role, Live Sync turned off on this device); in a state that passes (not connected, being brought up to date) they take input as before, and what is typed is kept as a draft ("Your changes are kept on this device"). The first fix of 0.100.0 had closed them for every such state.
- Fix (U-29): **the default color of an inline annotation reaches 4.8 : 1 in the dark theme** on its mark (it was 4.47 : 1 in one welcome document); a color the writer chose is shown as it is.

**Live Sync faults, part b (system test S-F01, S-F03, U-29; audit AU-21 to AU-24)**

- Fix (S-F01): **the pairing window of the second device to press Codes Match says "Paired"**, not "Waiting for the other device to confirm..." (the waiting text was set after the pairing had finished).
- Fix (S-F01): **the pairing window names the other device by the name chosen in File > Options**, not by its host name.
- Fix (S-F01): **"Not connected. Your changes are kept on this device." goes when the connection is back** (the note has no time limit and was never cleared).
- Fix (U-29): **the text of a comment keeps a dark color on its light mark in the dark theme** (it was the theme's light text on the pale yellow mark, a contrast of 1.8 : 1; the text color of a note is never saved).
- Fix (AU-21): **the proof chain of a shared project is shortened.** Once a device holds more than 800 steps it replaces all but the 400 newest by one checkpoint that it signs and that holds the running digest of the steps it replaces. A shorter chain is accepted against a chain a device already trusts only when both share the history up to the first step they have in common (so a checkpoint can never replace other history); a device that has no chain (a joining one) takes the checkpoint on its signer's word, as it takes the host's chain now; a device whose chain ends before the checkpoint has to pair again. The limit of 1,000 steps for a chain that is sent stays.
- Fix (AU-22): **the snapshots a host makes on its own ("Before takeover by ...", "Before rolling back") are shown in the language of the device that shows them** (the title is kept in English in the project and translated where it is listed).
- Fix (AU-23): **the id a device announces on the network changes every hour** and is made from a key of the device that it gives to each device it pairs with, so it cannot be followed from one network to the next; paired devices still find each other. Devices paired before this version have no such key: while one of them is paired, the stable id is still announced (pair them again to end it). The device's certificate is still shown to a device that connects to its port (TLS needs it); that is not changed.
- Fix (AU-24): **the service's socket is in the user's runtime folder** (`XDG_RUNTIME_DIR`), not in the shared temporary folder, and only its owner may open it.
- Suite `v0100b` (no display); `tools/cloud-setup.sh` installs `iproute2`.

**Audit fixes: AI models, downloads and Read Aloud (suite `v0100o`)**

- Fix (MODELS-1): **"Files of removed models" never offers Read Aloud's installed voice and style packs** (`read-aloud-voices`, `read-aloud-styles`, a pack's `.new` folder), also when no list of the core is handed in.
- Fix (MODELS-2): **a link in the models folder is never followed**: it is not listed, and removing a model or a leftover that is a link removes the link only, never what it points to (`ai::removePathNoFollow`).
- Fix (MODELS-3): **"Remove These Files" asks first** (it names the files and their size; the answer is No unless you say Yes), the rows can be ticked, and the text no longer says that nothing uses the files.
- Fix (MODELS-4): **the style packs are downloaded and unpacked**: after the voice pack of the Read Aloud language its style pack follows (`AiDownloads::ensureStylePack`, `ensureReadAloudPacks`), and a downloaded style pack is unpacked into `read-aloud-styles/<lang>` (a failure is told and the pack does not count as installed).
- Fix (MODELS-5): **an error answer of the server (429, 502, 503 ...) is never written into the kept `.part` file**, a failed continuation keeps what was fetched, a failing part of a file in parts removes only its own bytes, and a kept part is continued only for the file it belongs to (its SHA-256 is kept beside it); a continuation must also name the size the catalog names.
- Fix (MODELS-6): **the engine package is fetched into a private folder** (random name, only its owner), the file is opened as a new file: another account on the computer cannot lead the download into a file of yours.
- Fix (MODELS-7): **Whisper large-v3-turbo comes from a fixed version of the file on Hugging Face** (the address names the commit `5359861c`, not `main`), in the catalog and in Speech Transcription; a SHA-256 mismatch says that the file at its source may have been replaced.
- Fix (MODELS-8): **the window keeps answering while a kept part is read again** (a download that goes on after a stop reads the part for its SHA-256).
- Fix (MODELS-9): **a removal in the download window or the install panel reaches every model menu and window** that is open (`AiDownloads::notifyChanged`).
- Fix (MODELS-10): **"Does not fit" names the rule and its figures** ("needs 5.8 GB; Quillbinder uses at most 80 % of the 6.8 GB of this computer (5.4 GB)"), and a graphics card with room counts.
- Fix (MODELS-11): **the engine line shows progress and a Cancel button** while the engine downloads (also when the dialog is opened again), says why its buttons are off while another download runs, and enables them again when any download ends.
- Fix (READALOUD-1): **the engine package carries the notices its README names** (`miniaudio.txt`, `llamafile-sgemm-MIT.txt`); `tools/check-engine-package.py` checks that every `*.txt` the README names is in the package.
- Fix (READALOUD-3): **Read Aloud says "waiting for the next sentence" in the message line** when the model is slower than the voice (the signal was never connected); the manual says so.
- Fix (READALOUD-4, READALOUD-5): see MODELS-4 and MODELS-1.
- Fix (READALOUD-6): **the one voice model (5.8 GB) is no longer "not installed" when the memory is short**: an installed model whose memory is not free right now is still chosen, the memory rule says why it cannot load ("Not enough memory ..."), and a model this program has loaded counts as fitting (`readaloud::fitOf`). With Kokoro installed, Automatic reads with Kokoro in that case (package P9).
- Fix (KOKORO-1, KOKORO-2): **a damaged or hostile voices file no longer ends the program**: the Kokoro engine reads the shape of each voice by hand, refuses a file above 64 MB or with more than 512 entries or with entries that share their data, reads the file once, and no exception leaves the engine library any more (Read Aloud says why the voice cannot be loaded instead of closing Quillbinder).
- Fix (KOKORO-3): **a Kokoro model with another audio output is refused**: the engine finds the sound output by its name ("waveform" or "audio"), checks that it is float32 at load and after each run, and caps one piece at 60 seconds of sound.
- Fix (KOKORO-4): **espeak-ng's 2023 flaws**: the pinned source (Ubuntu 24.04's 1.51+dfsg-12build1) carries the fixes of CVE-2023-49990 to 49994 (Ubuntu lists it as not affected); this is written in `tools/get-espeak.sh` and the security watch; the engine gives espeak-ng no more than about 1000 bytes of text per call.
- Fix (KOKORO-5): **the workflow that builds the German voices installs exact versions**: torch from PyTorch's CPU index alone, everything else from PyPI alone (no `--extra-index-url`), and the full `pip freeze` goes into the run's files. (The hashes follow in "The findings that were fixed only in part, finished" below; the published release is unchanged.)
- Fix (KOKORO-6): **Automatic no longer picks Kokoro when its engine package is not usable**, and when Kokoro's load fails during a reading Qwen3-TTS (when installed and fitting) reads instead; the writer is told which engine reads.
- Fix (KOKORO-7): **the message about the switch to Kokoro** says the memory is short only when the memory rule refused Qwen3-TTS (else: could not be loaded); when both loads fail, the error names both reasons.
- Fix (READALOUD-7): **the engine takes a synthesis call with the version 2 parameter size** again (the interface contract of `src/tools/QbAi.h`).
- Fix (READALOUD-8): **the pronunciation list is limited** (2,000 entries, a word of 100 characters, a respelling of 200), is applied without copying text per try, and a sentence that its respellings made far too long is split again.
- Fix (READALOUD-9): **samples that are not numbers (NaN, infinity) are made 0** before the gaps are looked for, Sonic or the sound output see them; the level of a sentence ignores them.
- **Read Aloud's engine choice on the page** (package P9's engine on the page): the **Engine** menu (Automatic / Qwen3-TTS / Kokoro) is the model form's engine row, with one line that says which engine reads and why; Kokoro's models are listed under that choice only; with Kokoro the voice list holds its two voices and emotion, expression, liveliness and the fixed seed are hidden; the message line tells which engine reads when it is not Qwen3-TTS, and when Qwen3-TTS could not be loaded and Kokoro took over.
- Not changed: READALOUD-2 (the pronunciation list was applied and edited by package P5 already).
**The small ones: messages, the mind map, the version, the Low audit findings (items 134, 139, 137, 130)**

- **A message that is cut off opens in full** (item 134): a click on a note in the footer, on its mark when the footer is narrow, on the save state shrunk to a mark, or on a message of the message line under the binder that needs more than three lines opens a small window with the whole text. It scrolls, has **Copy** and **Close**, and is never larger than 90 % of the program's window, so it fits the small interface and a tablet. A short message behaves as before (its click ends it).
- **The mind map's wheel and right button** (item 139): the **mouse wheel** and a touchpad's **two-finger swipe** zoom around the pointer (with or without Ctrl; the wheel scrolled before); **holding the right button and moving** moves the map; a **right click that does not move** opens the menu when the button is let go (on Linux Qt opens it at the press: the view now holds it back, with a small movement allowance). The left-drag selection box, the middle button, Space + drag, the menu key and the touch gestures stay as they were.
- Fix (system test S-I06): **undoing the making of a note that is being edited crashed the program** (a signal of the note's text, its focus-out while the item was taken apart, reached the scene and asked a half-deleted item for its text cursor). The note now cuts its text from the scene before it goes. A check makes the same step.
- **The version is 0.100.0** (item 137). Every place that compares versions sorts numbers: the program (`compareVersions`, the project file's "needs"), `update-feed.py`, `make-package.py` (both), `addon-entry.py`, `download-page.py`, `security-watch.py`, `sort -V` in the workflows and Android's versionCode (0.100.0 is 10,000,000 + ..., above 0.99.x's 9,9xx,xxx, below 1.0.0); none sorted as text. A check sorts 0.9.3, 0.99.0, 0.99.9, 0.100.0, 0.100.1, 0.101.0 and 1.0.0 in all of them. The README's download links name 0.100.0.
- Fix (audit AU-05, Low): **a crash note and a crash report name no encrypted project**: the note "project opened" holds the project's ID, not its title, for every project; the report of an encrypted project has neither its title nor its file nor its folder, and the note of the next start keeps no project path. The names of backups keep the title and the ID (written decision, `docs/dev-notes/saving-and-safety.md`, 0.92.0); the manual now says so where it said that the names are numbers. The personal dictionary's file has no title in its name (one file in the data folder).
- Fix (audit AU-06, Low): **the handwriting lines have a limit**: 3,000 lines at most; a new one pushes out the oldest (the default stays: kept, nothing reads them yet). The manual says so.
- Fix (audit AU-07, Low): **the update request names no language**: it carried the system's language as Accept-Language (Qt adds it by itself); it now says "*" (any language), which is the least Qt can send (it cannot leave the line out).
- Fix (audit AU-09, Low): **the passphrase check has no dictionary of one language**: the English word list no longer makes English words cheap; text made of words (two or more runs of letters of three or more characters, in any script) counts at most 2.3 bits a letter, other text by its length and the kinds of characters; common passwords, repeats, runs and keyboard rows are refused as before.
- Fix (audit AU-10, Low): **"Encrypted backups" shows the state of "Encrypted project" at once**: ticking the project's switch ticks the backups' switch and fixes it (with a tooltip); unticking brings its own state back; it is no longer shown as off until OK.
**Live Sync, the third audit's fixes (LIVESYNC-1 to LIVESYNC-15)**

- Fix (LIVESYNC-1): **a file that is on its way to an encrypted shared project no longer lies as plain text in the project's folder.** The unfinished piece of a transfer is kept in the program's private folder (owner only, removed when the program ends), and plain leftovers of earlier versions in the folder are removed.
- Fix (LIVESYNC-2): **when sharing ends (Stop Sharing, Leave, or the host takes the device out), nothing you wrote is lost.** Changes that were not confirmed by the host become recovery drafts that stay with the folder (also listed after the sharing has ended), what the window had captured and not sent yet is written into the folder, and the final save of the window writes the files itself.
- Fix (LIVESYNC-3): **the service's socket never goes to the shared temporary folder**: where there is no runtime folder it is in a private folder of the user's own (`~/.cache/qb-ls`, else `~/.qb-ls`, owner only), and a connection is accepted or made only when the program at the other end runs as the same user.
- Fix (LIVESYNC-4): **a forged checkpoint cannot name a host.** A checkpoint of a shortened chain is checked against the step it replaces (its host and state must be the same) and is always signed by a member.
- Fix (LIVESYNC-6): **File > Options > Live Sync marks the devices that still have to be paired again** ("pair again") because they were paired before 0.100.0 and keep this device announcing a name that does not change.
- Fix (LIVESYNC-7): **the wallet is written and read without Qt's JSON classes**, so no copy of a secret stays as text in freed memory, and no core file is written for the program while a wallet is unlocked (Linux).
- Fix (LIVESYNC-8): **a received large file is copied in pieces also while a window of a shared project is open** (the decision is made per path, not per program). (An encrypted project's file is encrypted in pieces too: see "The findings that were fixed only in part, finished" below.)
- Fix (LIVESYNC-9): **the Join window keeps the reason why a join failed** until you choose another project or try again, and rebuilds its list only when the list changed.
- Fix (LIVESYNC-10): **paired devices whose clocks differ by up to 12 hours still find each other** (before: one hour).
- Fix (LIVESYNC-13): **Compare in Recovery Drafts writes the draft's text to the program's private folder** for an encrypted project, not to the shared temporary folder.
- Fix (LIVESYNC-14): **the number of recovery drafts is counted without reading and decrypting them**, so a commit of a co-author no longer stalls typing, and a locked key no longer shows "0".
- Fix (LIVESYNC-15): **a background service of 0.99.0 that is still running after the update is found and ended**, so that the project it hosted opens (the socket's place changed in 0.100.0).
- Known limits (LIVESYNC-5, LIVESYNC-11, LIVESYNC-12): a device that connects shows its long-lived certificate before it is known to be paired (so a listener on the network can recognize this device by it); a device that was removed keeps the discovery key it was given; a device that was away for more than 400 host changes has to leave the project and join again. See the manual, "Live Sync".
- Suite `v0100n`.
**The system test's cases of 0.100.0 (no change for a writer)**

- New cases: Read Aloud's page, its voices (presets) and the toolbar's drop-down (S-J07), without the model and then with it, with the note while it waits (S-J08), the engine choice and the controls Kokoro hides (S-J09), the pronunciation dialog kept in the project and its backup (S-J10), the settings of 0.99.0 (S-J11); the download window (S-G05); Speech Transcription's recording, Transcribe without the model, a failed transcription and Cancel (S-R06), the add-on Transcription Model (S-R07); the mind map with the real mouse (S-I13) and Undo of a note being edited, many times (S-I14); the full text of a cut-off message (U-30); Translation Helper 2.0 (S-A08, with a stand-in of its engine built by `tools/run-crashsafe.sh`); a part of the program switched off and on over three starts (S-A09); a spelling dictionary offered, downloaded and removed (S-A10).
- Fixed in the harness: the system test's program compiles again (a missing header since the speech audit), and `tools/run-crashsafe.sh` finds the add-ons' build script in `packaging/linux/`.

**The system test's full run: the freezes of the long run, the typing cases (no change for a writer)**

- S-E05 (the long run): the 14 freeze reports were the case's own work, not the program's. The case unpacked each backup it restores in its own thread, one synced file after the other (570 files of the large project, 1,366 of its Scrivener copy): on a slow disk that held the thread for 10 s and more, and it packed its backups there too. The program does both in a thread of their own while the window keeps answering (`backup::restore`, `backup::backupProject` with the window's progress handler); the case now does the same, and lets the events through between the parts of a cycle, so a freeze report names one operation of the program. Not new in 0.100.0 (the unpacking has synced each file since 0.81.0).
- S-I14 (Undo of a note being edited): in the full profile the 44th double click of the pattern landed on the board's first note, which a double click opens for editing, as it should; "Idea 43" was then typed into it. The case takes the next place of its pattern when one is on a note or on the overview.
- X-02 (killed while typing): no typed text was lost by the program. The last key typed before a round's kill was sometimes still held down in the X server in the next round, and with auto-repeat off the server drops a press of a key that is down: the first "k" of round 2 ("window itchen") and the first "a" of round 5 never reached the program. The key sender now releases every key that is still down before it starts (`tests/crashsafe/sender.py`, logged as "d"); X-02 waits until the main window has had the focus for 1.5 s, records the focus over the whole typing and the keys the X server delivers to the window (`tests/crashsafe/keylog.py`), and lets only keys that never reached the program be missing from the saved text.
- S-D01e (encrypted variant): the times of the saves while typing are recorded as in S-D01 (`QB_TIMING` was set for S-D01 only, so the run's stall could not be matched to a save). The stall of the full run (p99 1.6 s for the slow writer in the Scrivener copy, which stays unencrypted) did not come back in three runs on another machine (p99 8 to 12 ms, the largest autosave 87 ms); its cause is not known yet.
- S-R02 (Transcribe with the real model, 874 MB, on a worker machine): the slow writer's typing gate, which starts right after Transcribe, had one pause of about 1.2 s (the fast writer after it had none). Every step of the window's thread from Transcribe to the first text was gone through: none reads or hashes the model file, loads the AI engine or reads the device list (the work thread does), and the window's thread never waits for the work thread; the model registry's calls run there for a moment each. One step was moved: whether the model can translate is now read from the model file by the work thread (before, the window's thread opened the model file for that, so a model on a slow drive could hold the window). The cause of the pause is not known yet: with the real engine and a small test model the window's thread paused at most 33 ms during the run on this machine. Started with `QB_TIMING=1`, the program now also prints the time of each step of a transcription's start (window thread) and of the model's load (work thread), of the AI engine's load and device list (with the thread), of every model registry call (with the window thread's share), and, while a transcription runs, a line whenever the window's thread was held up 100 ms or more, with what the work thread was doing then. S-R02 records these lines as facts, and every typing gate says when its largest delay began and how long the window's thread paused at most. The only model work that can run during plain typing is the registry's idle check every 30 s, which unloads a model that has been idle too long (nothing when no model is loaded, as in S-D01e). Suite `v0100g`.
- Fix (STF4b): **an AI model is freed in the background, never in the window's thread.** Unloading a large model (Whisper, Qwen3-TTS, Translation Helper's models) gives back hundreds of megabytes and can take a moment; the rule that unloads models after the set idle time, the system's low-memory signal and the room a new model needs now have the model freed in a work thread of the program, so typing goes on meanwhile. A model counts as loaded until its memory is really free, and a load that needs that memory waits for it in its own work thread. Add-ons that load AI models are now asked to unload from that thread (tool interface: `ToolModels::unloadModel` from any thread).
- Fix (STF4b): **the AI engine is loaded, and the graphics cards are looked for, in the background.** The first Play of Read Aloud and the first opening of Options > Speech or Options > Read Aloud after the start no longer load the engine (and Vulkan's drivers) in the window's thread: Play is greyed out for that moment and then starts reading by itself, and the device lists say *Checking ...* until the cards are known. Suites `v0990b`, `v0990m`, `v0990n`.
- Fix (STF4c): **the background work of the AI models is safe at every moment.** Quitting the program waits (at most 5 s, the window still answering) for a model being freed and for the AI engine's load, so the program never ends while one of them is inside the engine. Two models waiting for the same free can no longer both be allowed past the 80 % limit (a load allowed but not loaded yet counts as used). A model that is used again while its free waits is kept (Read Aloud's next sentence, Translation Helper's next run), and if it went anyway, Read Aloud and Translation Helper load it again instead of stopping. A model whose owner ends while it is being freed is no longer reached after its end, and closing Speech Transcription never hangs on a load waiting for a free. Suites `v0990b`, `v0990h`, `v0990n`, `v0100g`.

**Fixes of the audit of the rest (REST-1 to REST-12)**

- Fix (REST-1): **one long word, or words written together, are no strong passphrase any more** ("Schmetterlinge", "sunflowerbutterfly", "Hausaufgaben2024", a Chinese phrase): a run of letters that has the shape of a word (the case of a word, vowels in a usual share, no long stretch of consonants, or a script written without spaces) costs what a word costs, also when it stands alone. Random letters keep their value.
- Fix (REST-2): **three words of the program's own suggestion are refused again**: a word of the list the suggestion is drawn from costs 12.9 bits again (the list is public).
- Fix (REST-3): **the key store's wait no longer ends the key store for the whole session**: after a timeout only the program's own reads (when a project opens) wait out five minutes, or until the store answers late; Remember and Forget, which you ask for, always try. The window shows a wait cursor while it waits.
- Fix (REST-4): **a passphrase that the key store takes after the wait was over is removed again**, and the message says that it could not be confirmed (not "not kept").
- Fix (REST-5): **the lock of the device's keys is not held while the key store answers**, and a second key store request that starts while one waits (autosave, the idle lock) is refused at once instead of queuing behind it.
- Fix (REST-6): **crash reports name no encrypted project**: the lines "Things to look at" say "the drive of the project" without a path, the recent projects in the menu are recorded as "(a recent project)", and once an encrypted project has been open, the recent actions hold no menu, button or window texts, only their names in the program. The report says which parts are left out.
- Fix (REST-7): **the mind map's right button**: a release that never comes (a message box, Alt+Tab) no longer makes the map follow the pointer or swallows the mouse moves; a right press during a left drag (a marquee, moving notes, a palm on a touchpad) is ignored.
- Change (REST-8): **a sideways swipe and Shift + mouse wheel move the mind map sideways**; the wheel and the up-and-down swipe still zoom.
- Fix (REST-9): **File > Options > Read Aloud > Voice fits a narrow window**: the names of the slider's ends are under the slider, the voice buttons are in two rows, and a sub page wider than the window has a scroll bar.
- Fix (REST-10): **Read Aloud voices**: sliders moved away from a voice's own values no longer leave the voice ticked in the toolbar, and Remove asks first.
- Fix (REST-11): **changing the program's language no longer changes the language your texts are checked in** without asking: after the dictionary download a question of its own ("Check the spelling of your texts in French from now on?", default No) decides, and the open editors are told.
- Fix (REST-12): **the pronunciation list is prepared once** and not for every sentence (the comparison itself was already done without copies).
- Suite `v0100t`.

**The findings that were fixed only in part, finished (suite `v0100x` and the suites named below)**

- Fix (TRANSCRIPTION-6): **a recording is read and turned into 16 kHz sound in the engine's worker thread**, not in the window's. Transcribe returns at once; a file that cannot be read is told as the run's fault, and Cancel stops the reading.
- Fix (TRANSCRIPTION-12): **Cancel returns at once, also while the model is still loading** (or the file is being read). The run ends there; what the worker still holds of it (the load, the waiting pieces) carries the old run's number and is dropped. The model that was loaded stays loaded for the next run.
- Fix (TRANSCRIPTION-13): **the check of a model file of one's own asks the program's memory rule first** (the same rule as for a model that is used; "not checked now" with the reason when the memory is needed elsewhere), and the check process runs with an address-space limit that follows the model's size and a processor-time limit (Linux).
- Fix (TRANSCRIPTION-14): **the Transcriptions tab no longer looks at the model file in the window's thread**: the file is looked at in a thread of its own now and then (only while the tab is shown), so a model on a slow network drive cannot stall typing.
- Fix (LIVESYNC-8): **a received large file of an encrypted project is encrypted in pieces** (from file to file, the same OpenPGP file as before), never held whole in memory; the save batch and the blob store use it.
- Fix (MODELS-8): **checking what an earlier, stopped download left (the kept part, the finished parts, the joined file) runs in a thread of its own**; the download window says "Checking what was downloaded..." and Cancel works during the check.
- Fix (REST-5): **the key store no longer holds the window**: remembering and forgetting a passphrase go on in the background (the Options page and the unlock dialog continue when the store has answered), and when the window must wait for a key read (opening an encrypted project) a small note with **Stop waiting** appears after a few seconds. A passphrase that the store takes after the writer stopped waiting is removed again.
- Fix (KOKORO-5): **the German job of the workflow that builds the Kokoro models installs from a hash-locked list** (`tools/models/models-7-lock.txt`: every package, the dependencies too, with the SHA-256 of the wheels; `--require-hashes --no-deps`), PyPI alone; torch comes from PyTorch's CPU index alone and its wheel's SHA-256 must match `tools/models/models-7-torch.sha256` (the job stops otherwise).

## 0.99.0 beta (2026-11-27)

New functions and fixes (Linux first; the AppImage stays on the runtime `u2404-qt6.12-r2`).

**The second audit's fixes (Live Sync)**

- Fix (AU-20): **pairing errors are sentences**, not codes; a stopped code match or a failed commitment warns of a possible interception; the confirm step says to press Codes Match only if the other device shows these same six digits now.
- Fix (AU-16): **the wallet's and the keys' passphrase questions work where Live Sync starts**: the dialogs are installed before the service starts (so a device that keeps its keys in the Quillbinder wallet no longer loses the Live Sync switch at every start), the background service process can ask too, and a hand-off of hosting to that process waits for its answer and tells you when it did not start.
- Fix (AU-15): **with Live Sync off, opening a shared project starts nothing**: the folder opens read-only without the background service, and a service process started while the switch is off ends at once (it used to listen, announce itself and resume hosting).
- Fix (AU-18): **one failed save on the host no longer blocks every commit until a restart**: the host recovers by itself (finishes the interrupted save, reads its state again, every 30 seconds) and goes on; the host says so in a notice, and every device shows Problem with the reason (no free space, could not save, host busy for a while) until the changes are taken.
- Fix (AU-13): **an encrypted shared project** works after a restart. Live Sync's own files in it (the record of who hosts, the list of members, the ledger of own commits, the recovery drafts) were written encrypted but read as plain files, so hosting failed with "membership.json is damaged" and the drafts were not listed (or held ciphertext). All are read through the vault now, and the drafts of a split copy the decrypted text.
- Fix (audit AU-11): **Remove and access None take a device's access away at once**, as the manual says. The device leaves the project's access list and its signed list of devices (which is published without it), its connections and direct links are closed and its locks revoked; a joined device whose access changes to Reader loses its locks and joins again as a reader. A removed device can be paired again. (Before, Remove only deleted the pairing: the device stayed a member, could go on editing, join again and take over hosting, and could not pair again; an access change took effect only at the next connection.)
- Fix (audit AU-12): **a member can no longer take over a shared project with a list of devices it signed itself**. A device checks the chain of hosts it is sent against the list of devices it already holds, and takes a newer list only when the host of that checked chain or the current host signed it. (Before, a reader could send its own failover with a list in which it may host; the host stopped hosting and replaced its files from the reader's.)
- Fix (audit AU-14): **a project id from another device is never used as a path**. Only an id of the form Quillbinder makes (36 characters of hex digits and dashes) is listed, joined or kept in the registry, and a new copy's folder lies in the copies' folder and is new or empty (an earlier copy kept as a project of its own gets a new folder beside it). (Before, a paired device could send an id such as `../../Documents` and Join made, and then emptied, a folder of the writer's own.)
- Fix (audit AU-17): **Stop Sharing on the host ends the sharing for the others**, as its confirmation says. The host sends a last signed list of devices that names only itself; each connected device verifies it, says so, keeps its copy as a project of its own and never takes over hosting (also after a restart). (Before, the others only lost the connection, and a device that may host took over about 30 seconds later.) A device that is not connected at that moment is not told; Leave ends it there.
- Fix (audit AU-19): **connections that come in are freed when they close**, and one that says nothing within 10 seconds of its handshake is closed. (Before, every incoming connection, also each refused one of a device that was never paired, stayed in memory with its socket and its TLS state for as long as Live Sync ran.) A refusal's last message (NOT_PAIRED) is still sent before the connection goes.

- **Navigate > Inspect lists the tabs that are shown, when it opens**: a tab that appears later (Live Sync's while Live Sync is on, Handwriting's while it is on, the tab of a tool from an add-on installed while the program runs) is in the list, and a hidden tab is not; the list was made once when the window opened (suite `v0940c`).
- **Live Sync, the devices talk to each other** (off by default; no change for a writer with it off): the devices of a shared project keep direct links to each other (the same TLS and pinning; a device in the project's signed list is trusted for that project only), so with three or more devices the votes for a new host travel without the lost host, and an old host that was cut off meets the new one when the network is whole again: it follows the newer host, keeps what it accepted after the split as recovery drafts per document, makes its copy again from the new host's files (nothing merged), and the device first in the order takes hosting back after a minute in step. Each device tells its addresses and name in a signed message, so the others find a new host without discovery or a typed address, and a changed device name shows on the other devices at once. **Transfer Hosting** keeps the locks of the documents being edited (the same lease); after a takeover or a restart of the host the editors get their documents back first: another device's first key in a document that was being edited waits a few seconds instead of being refused (other documents can be edited at once after a takeover). Fixed: a device that crashed right after it took over a planned hand-over started from an older state of its folder, and its next changes did not reach the others. Suite `ls10` (with three real programs and crash tests).
- **Live Sync button only while Live Sync is on**: with Live Sync off the main toolbar holds exactly the buttons it held before Live Sync (the Standard Set, Customize Toolbars and View > Toolbars are unchanged); switching Live Sync on adds the button at the end of the toolbar, switching it off removes it, and a toolbar layout you saved keeps working either way.
- **Live Sync, finished** (off by default; no change for a writer with it off): the service now runs the host's backups and snapshot jobs: **Request Backup** (the toolbar menu and the inspector tab, for the host's own window and for other devices) starts the host's backup and shows its state, and the snapshot commands of a window of a shared project (take, rename, delete, roll back) are done by the host, also for the host's own windows; a snapshot job never writes an older project file over a newer one, and a job that was cut off by a restart is published when the host starts again. **Recovery Drafts**: **Compare** opens the Compare view with the draft's text and the document, **Keep as Copy** makes a new document beside the original, **Take Over** locks the document, keeps a snapshot of its present text and then writes the draft's text as a change, **Delete** asks; drafts of a refused change are listed with the document's title and can be deleted like the others; nothing is deleted by itself. A **Decline** leaves an edit request open (the holder's bar stays and the asker's waiting time starts again); the bar goes when the holder hands over, lets the document go, the asker gives up, or the asker takes over, and a holder's unsaved text is kept as a draft when the lock is taken over. **Keep hosting when the last window is closed** now hands the hosted projects to a Live Sync service process (`quillbinder --live-sync-service`, with its small status window) and a program that starts later takes them back; with the choice off, closing the last window of a project that others are working on asks first. Fixed: a window could lose the first state the service sent after its answer to the attach (it then showed "not ready" for good), and two windows of one program could lose the follower of the first one. Suite `ls9`; the second half of the screens test of `ls5` (parallel edits, Decline, Take Over with the protective snapshot and the draft) is part of the normal run.
- **Live Sync, backups and snapshots of a shared project** (off with Live Sync; no change for a writer otherwise): only the device that hosts a project makes its backups. A backup is made from a copy of the project that is whole at one commit (hard links where the file system has them, else copies; commits go on while it is packed), packed and checked by the usual backup code; Live Sync's own folders are never in it (the ZIP code leaves them out as well). Another device can **Request Backup** and sees running, done, waiting, incomplete or failed with the reason, and the time of the last success; a backup that could not be made is never shown as done, and older complete backups stay. A backup is restored only as a new project (a backup id of its own, no identity of the shared project). Snapshots of a shared project are jobs of the host: take, rename, delete and roll back are done by the host with the same locks (a roll back needs the asker's lock and first keeps the text as a snapshot of its own), and the snapshot files reach every copy as one commit. A protective snapshot is also made before a takeover. `Snapshots.cpp` writes through the write gate. Suite `ls8` (92 checks), with a security sweep over the network code (an unpaired device, a wrong certificate, paths that leave the project, a replayed message, an oversize frame, a hostile manifest, event and blob), and a measurement mode (`qb_ls8_tests --measure <folder>`: three programs over TLS on localhost).
- **Live Sync, the interface** (off by default; with it off no button, tab, mark or bar shows): **File > Options > Live Sync** (the switch, this device's name, hosting after the last window closes, the paired devices with Pair a Device and Remove, More Ways to Connect, Details), a **Live Sync** toolbar button with five states (icon shape, color and text) and its menu, an inspector tab (host, role, state, who edits what, last backup, drafts, Ask to Edit / Take Over / Stop Editing), marks in the binder (padlock, pen, dimmed padlock), bars above the editor (read-only with Ask to Edit, a request with Save and Hand Over / Decline, the waiting time with Take Over, not connected), and the windows for pairing (the six digits, Codes Match / They Differ), joining, hosted projects (access, priority, backup, Stop Sharing, Transfer Hosting) and recovery drafts, none of which blocks the program. **The Quillbinder wallet's passphrase windows** (create with the passphrase typed twice and a strength check as the key wizard does; unlock once per session), and a line on the Live Sync and Encryption pages saying where the keys are kept. The manual has a chapter "Live Sync" (with what is not encrypted for plain projects and ZIP backups and the advice to use device encryption), the quick start a line. The inspector's picture removal and the project look go through the write gate (suite `ls7`, the menu audit of `m13`).
- Fix: **the welcome project's mind map is readable in dark themes**. Its notes had pastel fills but took the board's light text (1 : 1 on the fill), their borders and two line colors fell below 3 : 1; the notes now carry dark text and a dark border of their own and the two colored lines are lighter, in the English project and the ten translations (suite `welcdark`).
- Mind map: **the format bar works on notes**, through a small interface (`NoteFormatTarget`): the whole text of every selected note (bold, italic, underline, strikethrough, text color, size, alignment, clear formatting; mixed states shown neutral), or the selected words of a note being edited; one undo step per change. Several selected notes change together from the right-click menu as well. A note with a fill and no text color of its own takes black or white text (and border) by contrast against the fill (at least 4.5:1), so light text no longer sits on a pastel fill of a dark board.
- Live Sync, groundwork (no change for a writer while Live Sync is off, which is the default): the program can find other Quillbinder devices on the local network with a small multicast DNS of its own (a strict reader that refuses oversized, looping or malformed packets, a responder, a browser; only an opaque instance id, the port and the addresses are published, never a device or machine name) and accepts a manual address as well; on Android a multicast lock is held while it looks.
- **Live Sync, first part (nothing a writer sees yet)**: the transport and trust of the coming Live Sync, built into the program and off: a device identity (an ECDSA P-256 key kept in the key store, a self-signed certificate, the device id and the pin from the public key), TLS 1.3 links with Botan (both sides show a certificate, trusted only by their pin), the frames and their limits, the list of paired devices, the pairing exchange with its six-digit code and its 120-second window, and a fake network for the tests. The encryption pack gets the Botan modules `x509`, `tls13` and `argon2` (Linux and Windows scripts; the pack is built again).
- **The Quillbinder wallet** (groundwork; the window that asks for its passphrase comes with Live Sync's pages): where the system has no key store, the key store's fallback is one file in the data folder, sealed with AES-256/GCM under a key made from a master passphrase by Argon2id. It is asked once per session, never stored, and holds the device key of Live Sync and, there, the encryption passphrase. The system's key store stays first where it exists; without a way to ask for the passphrase the answer is "no key store", as before.
- Fix (audit AU-03): **Alt and a letter** no longer types the letter into the text when no command uses it. In the small interface (no menu bar), Alt and the letter of a menu opens that menu at the round menu button, and Alt alone opens the button's menu. **View > Small Interface** has the shortcut **Ctrl+Alt+S**, named in the menu button's tip. In the mind map, the four "With Arrow" entries of **New Connected Note** have Alt letters of their own.
- **Read Aloud: the voices of Qwen3-TTS are made** (German ships with the other six languages). Six voices in three styles for each of English, German, Spanish, French, Portuguese, Italian and Russian were designed from written descriptions with Qwen3-TTS VoiceDesign (no real person's voice) and are offered as one small **voice pack** per language (release `models-5`, kind `voicepack` in the catalog). Installing a Qwen3-TTS model also installs the pack of the Read Aloud language, and choosing another language installs its pack; the zip is checked (SHA-256, only the expected file names, nothing outside its folder) and unpacked into `read-aloud-voices/<language>/`; the clips of the first trial builds in the flat folder still count as a fallback. Deleting the last Qwen3-TTS model deletes the packs. German and Russian can now be read. Read Aloud starts in the system language only when a model and a voice can be had for it, else in English. (Workflow `models-5.yml`: the dispatch input `voices` adds the packs to the existing release and its catalog; `tools/models/design-voices.py` and `design-voices.cpp`.)
- Fix: **Forget the passphrase** no longer locks the key while an encrypted project is open (it is locked when the project closes), so saves make no false "changed elsewhere" copies; a document read with the key locked asks for the passphrase.
- System test (no change for a writer): the cases of the new functions (handwriting, encryption, the model rule, the small
  interface, Read Aloud, toolbar sizes, Cancel in Compile, the focus line, link contrast, the menu walk), four kill cases and
  encrypted variants of the data-safety cases.
- System test (no change for a writer): Live Sync between real programs, each device with its own folders (pairing, sharing,
  writing on two devices, Ask to Edit and Take Over, the host killed, failover and the old host's return, Remove and Stop Sharing,
  Live Sync off, an encrypted project, recovery drafts), and the mind map's format bar, Navigate > Inspect and the welcome project
  in the dark theme through the window.
- Texts with numbers and texts built from pieces are now whole sentences, so every language can translate them correctly; the menus' access letters are unique. Counts go into plural texts (`%n word(s)`), English writes them through a small translator that is installed first (`language::englishPlural`); the Translation Helper's notice about missing parts is one sentence for one part and one for several; the manual names the pages of File > Options as they are (General > AI Models, Extras > Add-ons and Plugins).
- Build files only (no change for a writer): the encryption libraries are linked on Windows and Android by the shared build
  file too, and the Linux workflows fetch the encryption, AI engine and ONNX Runtime packs before they configure.
- Showing a document no longer marks it as changed; it is only saved when you change it. (Before, every shown document,
  its empty notes too, was marked changed by the link-color pass and kept in memory and written again at the next save.)
- Live Sync, the last writers routed through the gate (no change for a writer; Live Sync stays off): the removal of a mind map's file
  (an emptied board), the removal of an object's file and of pictures that go with it, the copy that keeps a damaged object schema
  aside, and the folder a failed import removes now go through `safesave` and `pathsafety`, so a shared project's follower captures
  them like every other write (suite `lsroute`).
- Live Sync, the core's write gate (no change for a writer; Live Sync stays off and nothing it adds runs): a window of a shared
  project will be a "follower" that never writes the shared files. `Project::open` takes a follower; the writes that reach
  `safesave`, `savebatch`, the vault and the remove helpers are then captured as plain bytes in a change set instead of reaching the
  disk (a path of no class is refused). New in the core: the path classes, the project file turned into operations by item id and
  section (`IndexDiff`) and applied again (`OpApply`, to the XML and to a project in memory), the reasons a document cannot be
  changed here (`DocumentStore::whyNotEditable`), `DocumentStore::reload`, and files that the authority's save adds to its batch.
  Suite `ls3`, with a source audit that lists every place of the program that writes or removes files.
- Live Sync, the protocol (no change for a writer; Live Sync stays off and nothing it adds runs): the messages between devices
  (their envelope, types, error codes and a strict validator), the host's side of a shared project (connections, the lock
  table with leases of 3, 10 and 30 seconds and fencing by epoch and generation, edit requests, commits written in one batch
  with the host's state and a commit log, replay and resync) and the client's side (a replica made by manifest and kept by
  events, an outbox on disk that is sent after a break, drafts for changes that can no longer be sent, the locks of a
  device). A lock is never given up by itself while a document is shown; another device asks, the holder hands over or
  declines (a decline starts the 20 seconds again and tells the asker), and a takeover is possible only after 20 seconds with
  no answer, after a protective copy of the text. Everything waits on an injectable clock. Suite `ls4`, with one run of two
  programs over TLS on localhost.
- Live Sync, the service and the windows (no change for a writer; Live Sync stays off until a project is shared): the service of a
  device (`quillbinder --live-sync-service`, a program without a window that ends by itself ten seconds after the last window
  unless it keeps hosting) holds the device's identity, listener, pairing and the sessions of every shared project, and the
  registry of what is shared or joined. A window of a shared project opens the folder as a follower, hands what its saves would
  have written to the service through a local socket, takes a document's lock at the first key (the keys of the next 1.5 seconds
  wait for it), applies what other devices changed into the open documents without overwriting unsaved text, and hands its
  changes over and gives its locks up when the project closes. The host keeps its own project: when it applies a commit it
  recomputes word and character counts, modified times and the list of documents with its normal code. A small status window
  shows what the service hosts after the last window closed. The service also carries out the decisions of who hosts: it founds
  the project's authority when a project is shared, publishes the list of devices when access changes, hands hosting over on
  "Transfer Hosting" (the old host stays connected until it follows the new one), takes over after a host has been lost for about
  half a minute (two devices; the copy must be complete), writes every commit a device made into a ledger, tells the authority
  who is connected, and shows a warning in the project's status when an unknown device announces hosting. The list of paired
  devices now keeps each device's public key (needed for the signed list; a device paired before this version is paired again to
  be a member). The program that has Live Sync switched on runs the service itself (Live Sync's screens use it: pairing,
  sharing, joining, access, hosting hand-over, edit requests, drafts list); a project shared from a window opens again as a
  follower; the editors' lock gate is per project; the old sync-lock marks stay off while a project is shared. Suite `ls5`.
- Live Sync, who hosts a shared project (no change for a writer; Live Sync stays off): the list of a project's devices in
  the order of their priority, signed with the host's device key; proofs of authority (the founding, a planned handover signed
  by the old host, a failover with the signed votes of a majority) and a chain of them that every device can verify; the
  planned handover of hosting (old host: active, draining, prepared, retired; target: follower, prepared, active), written to
  disk before each message that depends on it, so that a crash at any step leaves one host and never two in one epoch; failover
  after about 30 seconds without the host (two devices: the other alone; three or more: only with more than half of all
  devices); a device that is no member, or whose proof does not hold, is refused with a warning; when two hosts meet again the
  newer one stays, the old one becomes a client and everything it accepted after the split is kept as one recovery draft per
  document and author (never merged); then hosting goes back to the highest-priority device after it was in sync for 60
  seconds. Suite `ls6`, with every handover step killed in turn and a clock moved by hand.
- **0.99.0 is a security update on every system** (Linux, Windows and Android). The update window says "recommended
  (security)" for a Quillbinder with an older version and offers no "Ignore This Version", also when a newer version has
  come out since (every version after the installed one, up to the newest, counts).
- **The data of the AI functions, the release `models-5`** (items 112 and 114; developer tool, no change to the program's code):
  the workflow `models-5.yml` makes the handwriting line model (PP-OCRv6 small, converted to ONNX), ten word lists (wordfreq's
  100,000 most frequent words of en, de, es, fr, pt, it, pl, nl, and as many as there are for id and tr), Pocket TTS in five
  languages with the preset voices whose license is stated (never one without), and Qwen3-TTS 0.6B and 1.7B with the 12 Hz
  tokenizer, each file with its SHA-256 and the license texts, and writes `catalog.json`. `resources/ai/models.json` lists the same
  models; the Qwen files carry their checksums already, the rest get theirs from the first run. The designed voices are not
  in it yet.
- **The system test runs on GitHub in shards** (item 124; developer tool, no change to the program): the workflow "Linux system test" builds the program once and runs the cases on several machines side by side (a run file names shards, profile and cases), the summaries are joined on the pre-release `linux-st`; the harness is ready for Windows (`TerminateProcess`, `SendInput`, the program's `.exe`), Linux unchanged.
- **The word after the version number is one setting per system** (Linux "beta"; Windows and Android "experimental"), so
  that the first normal release, 1.0.0, changes only numbers and one word per system. The names of the files, the tag,
  the title of a release, the update file and the download page follow it, and a release without a word gets plain names
  (`Quillbinder-1.0.0-x86_64.AppImage`, tag `v1.0.0`).
- **Read Aloud (item 114).** A toolbar **Read Aloud** (shown at first on Linux and Windows, hidden on Android; View > Toolbars >
  Read Aloud) with Play/Pause, Stop and a Voice button whose menu has the groups Voice (Female 1 to 3, Male 1 to 3), Style
  (Calm, Neutral, Action) and Speed (Slow, Medium, Fast) and "Read Aloud Settings..."; a choice the model cannot make is greyed
  with the reason. Play reads the marked text, else from the cursor to the end, and marks the sentence being read; the first
  click, and every click while no engine or model is installed, opens the new page **File > Options > Read Aloud** (language,
  model with its size and fit, device, speed test, install part of the AI engine). Pocket TTS reads with its licensed preset
  voices (no style); Qwen3-TTS with reference clips that come later (greyed until then). Speed stretches the finished audio with
  the pitch kept. Only a few sentences are made ahead; the memory rule and the unload time are those of all AI models. The
  sound is only played, never saved, and needs no other add-on: the AI Engine plays it itself (a sound output in libqbai with
  miniaudio, public domain / MIT-0, loading the system's sound libraries at run time; no new library dependency).
- **Handwriting (part 1 of item 112): everything but the recognizer.** A button on the Tools bar (hidden at first on Linux
  and Windows; shown on Android) with four looks (off, editor, inspector, both): a tap switches between off and the last mode,
  a long press or right-click opens the four choices. One writing area for the three modes: the inspector's new tab
  **Handwriting** (a pad with a grid), a see-through layer over the editor's text, or a layer over the editor, the pane line
  and the inspector's pad. A pen writes, a short pen tap puts the cursor, the pen's side button selects, fingers scroll and tap;
  without a pen one finger writes and two scroll; scratching words out deletes them. Hand protection (a rest zone while the pen
  writes, large contacts, a strip at the screen's edge). A line is read right after the pause, the ink stays about 3 seconds and
  fades over about 2, and the text appears in a strip with **Insert**, **Pin**, **Space**, **Backspace** and **Enter**; a tap on
  a word shows its other readings, writing over it corrects it. Grid styles (ruled, writing lines, squares, dots, none) with a
  size slider and a live sample. **File > Options > Handwriting** (a page of the General section's list) holds the install part, the languages (Russian greyed
  out), writing, grid, hand protection, pen and finger, and learning the hand (corrected lines kept only on the device, with an
  off switch and a delete). The recognizer itself (and the install behind the page's Install button) follows in a later part: until
  then the first use of the button opens the page.
- **Handwriting (part 2 of item 112): the recognizer and the word layer.** A line of ink is drawn alone, scaled to 96 px height
  with 16 px of white at both sides, and read by the PP-OCRv6 small model (ONNX; the program opens ONNX Runtime from the
  installed Handwriting Engine with QLibrary and asks for `OrtGetApiBase` only; CPU, the cores of the AI setting, low
  priority, the model in the memory registry with the idle unload). The characters come from a greedy CTC decode (NFC after
  decoding). The **word layer** then corrects each word: listed words within 1 to 4 edits (compared without diacritics) are
  scored by how well the frames fit them (CTC forward over the word's frames, softened by 1.5) plus 0.5 times the word's
  frequency; the raw reading competes as an unknown word, so a name stays as read; a word is split in two only when no single
  word fits, with a clear penalty; each line is read with the main and the fallback language and the better total is kept; a
  tap on a word shows the next candidates and the raw reading. The word lists (ten languages, from wordfreq, CC BY-SA 4.0) and the
  model are downloads; the Install button of the page opens the install panel (engine, line model, word lists). The header
  `onnxruntime_c_api.h` of ONNX Runtime 1.32.0 (MIT) is kept in `src/third_party/onnxruntime/` so that a plain build needs no
  pack. New suite `v0990o`.
  then the first use of the button opens the page. The pad's six buttons sit in two rows of three, so that the
  hidden Handwriting tab no longer keeps the inspector at least 510 px wide.
- **One size for all toolbars: Small, Normal, Large.** **View > Toolbars > Toolbar Size** (also in the right-click menu of
  every bar, and in **Customize Toolbars**, where "Medium" is now "Normal") sets the icons of every bar at once: the main
  toolbars, the format bars (they were fixed at 18 px), the icon bar, Labels and Profiles. The lists and fields on the bars
  (style, font, size, line spacing, quick search, themes) grow and shrink with the size, so that the bars of a row keep one
  height. Normal is 22 px; Android starts with Large (32 px). The size belongs to the profile in use. The button
  "Standard Set" of Customize Toolbars is now called **Reset**.
- **The small interface** (item 122): **View > Small Interface** gives the text the whole window and puts a few round
  buttons at its edge (a column at the right in a wide window, a row at the bottom in an upright one): the menu (all menus
  of the menu bar and the way back), a new document, bold, italic, a style choice, the binder, labels and icons, record
  only and the document's notes. The binder and the notes are slide-in panels (from the left and the right, or a sheet in
  an upright window). The toolbars and the menu bar are hidden while it runs; switching it off gives the full interface back
  exactly as it was. Off at first on Linux and Windows and switched by hand only; a profile keeps it. On Android it is
  automatic below 1920 x 1080 physical pixels, with the choice Full, Small or Automatic. The buttons are at least 9 mm wide
  and high and follow the theme and the toolbar size. **Record Only** needs the speech add-on, which has a new command
  "Record Only" (also in Edit > Writing Tools); without it the button is grayed and says why.
- **The update file and the download page follow the label of their system.** The update file names the label of the
  system it is made for (`beta` for Linux, `experimental` for Windows and Android), and the download page leaves out
  the sentence "This is a ... version" when a release has no label.

New functions and fixes (Linux first).

- **Speech Transcription 1.10** (items 110, 117; UR-11; add-on `plugins/tools/speech-transcription`, `addons/speech-transcription`).
  0.95.0 had changed the add-on's language lists without raising its number; the number is now 1.10. The recognition runs in
  the program's **AI Engine** (tool interface 1.3: `aiEngine`, `aiPickDevice`, `aiPanel`, `aiModelFile`; the model registry,
  `ToolModels::unloadModel`, `modelMessage`, low-priority threads): the add-on carries **no whisper.cpp of its own** any more
  (its `libwhisper.so.1` had the same name as the engine's). Because of that **1.10 needs Quillbinder 0.99.0** (`minApp`
  0.99.0): the update file offers it only to a program of 0.99.0 or later, and to an older program only together with the
  update of the program itself (a 0.95.0 installation without that update keeps 1.9). The device list shows **Automatic**, the
  processor and **the graphics cards of the engine** (NVIDIA, AMD, Intel through Vulkan). The fields for threads and for the
  time to free the model are gone: the page points to **File > Options > General > AI Models**. The accuracy choice
  "Careful" stays: the C interface of the AI engine is now **version 2** (`tools/QbAi.h`; version 1 is its prefix, the program
  accepts engine packages of both): `qbai_transcribe_params` gets beam search (`beam_size`), the no-speech limit
  (`no_speech_max`), `suppress_nst`, `no_timestamps` and `no_context`, and the table gets `detect_language` (the probabilities of
  languages for a piece), so the silence guard and the choice between the two spoken languages work as in 1.9. A model of the program's list ("whisper-<id>", installed
  with the AI panel at the top of the options page) is used when no model of the add-on's own download is installed. New: the
  button **Insert at Cursor** in the Transcriptions tab (the marked part or all of the text, at the cursor of the text being
  edited, one undo step) and the option **Write into the text as I speak** (off at first; the transcription is still kept in
  the tab). For Android (written here, compiled by the Android probe): Record only is the default, the microphone permission
  is asked before recording (Qt's `QMicrophonePermission`; Linux and Windows answer "granted"), and `keepRunning("recording")`
  surrounds a recording. Suite `v0990m`. The Windows add-on still carries its own whisper.cpp (the Windows packages are made
  by the Windows part).
- **Translation Helper 1.6** (item 126; add-on `addons/translation-proofreading`). With tool interface 1.3 (the program 0.99.0)
  the add-on registers its models with the program's model list: it asks before every load (a refusal comes back with its
  reason), reports loaded, used and unloaded models with their sizes ("ram"), and unloads them when the program asks
  (`ToolModels::unloadModel`; a model a job uses now stays). The cores come from the shared setting (`aiThreads()`), the
  message "Model change in progress" goes around each load and unload, and its own fields "Processor threads" and
  "Unload models after" are gone from its options page, which names **File > Options > General > AI Models** instead
  (the interface has no call that opens that page, so the text stands alone). The 15 minutes of 1.5 are the program's 10.
  With a program of interface 1.2 the add-on works as 1.5 did (own timer, own fields). CTranslate2 4.9.1 in the Linux
  engine (Windows and Android: 4.9.0); SentencePiece stays 0.2.1. The texts are in the eleven languages. The official
  entry names version 1.6.
- **One rule for the memory of every AI function** (Speech Transcription, Translation Helper, Read Aloud and Handwriting; tool
  interface 1.3). The program keeps the list of the loaded AI models. A model unused for 10 minutes is unloaded (the time is
  set in **File > Options > General > AI Models**). Before a model loads, when more than half of the memory it goes into (the
  computer's RAM, or a graphics card's memory as its driver reports it) is in use, the model of Quillbinder unused longest
  goes first; when the new model would still bring that memory over 80 %, it is not loaded, the message line under the inspector says why, and
  the function can offer the next smaller model or the processor. The system's own low-memory signals unload idle models at
  once (Linux: a pressure trigger on `/proc/pressure/memory` when it can be opened; Windows: the low-memory resource
  notification; Android: the memory figures before each load). The AI's threads run at a low priority.
- **Message line "Model change in progress"**: a slim line at the bottom of the inspector (no room while empty; the line under
  the binder when the inspector is hidden), from the start of an unload or a load until the new model is ready, also at a
  first load. The reason a model was not loaded (the 80 % rule) is shown there too. The binder's line keeps its other messages.
- **File > Options > General > AI Models**: the CPU cores for the AI (one setting for every AI function; default three
  quarters of the cores rounded down, with 6 cores or fewer the cores minus 1, at least 1), "Unload a model after 10 minutes
  unused", and a line with the memory in use and the loaded models. Kept per computer, not in a project. The add-ons' own
  fields for threads and unloading are replaced by this page in a later version.
- **Tool interface 1.3** (for add-ons): `aiThreads`, `modelMessage`, `keepRunning` (for Android's foreground service; nothing on
  Linux and Windows), `lowerThreadPriority`, the model registry (`requestModelLoad`, `modelLoaded`, `modelUsed`,
  `modelUnloaded`, `reportDeviceMemory`) and a third interface `ToolModels` through which the program asks a tool to unload a
  model. Tools of 1.0 to 1.2 keep working unchanged.

- **The AI engine packages**: the engines of the AI functions that run on the computer come as two packages of their own,
  installed from the settings page of a function that needs them and never by default: **AI Engine** (ggml with its compute
  modules for every processor generation and, in the published package, Vulkan for NVIDIA, AMD and Intel graphics cards;
  whisper.cpp for speech recognition, Pocket TTS through llama.cpp and Qwen3-TTS through qwentts.cpp for reading aloud, Sonic
  for the speed of speech) and **Handwriting Engine** (ONNX Runtime). The program has no link-time dependency on them: it
  opens the engine through a small C interface of its own (libqbai) when a function is first used. A settings page offers
  **Install the Engine** (this version's package from the project's release page, checked as every add-on: only with the
  project's signature) and **Install from File...** (for a computer without a connection), and the function's models from a
  catalog built into the program (the release `models-5`, published later), each with its languages, size, memory need and
  license; a download shows its progress, every file is checked against its SHA-256, a stopped download goes on where it
  stopped, and models can be deleted. The network is used only when one of these buttons is pressed. Devices: **Automatic**
  takes a graphics card when the model fits into its free memory (as its driver reports it), else the computer's memory and
  the processor; a card or the processor can be chosen. Every model is registered with the rule for the AI's memory. Speech is
  only played, never saved.
- **Tool interface 1.3** also gives add-ons the program's engine (`aiEngine`, the device rule `aiPickDevice`,
  `aiDeviceChoices`, the install panel `aiPanel`, `aiModelFile`), so that Speech Transcription 1.10 uses the same engine.

- **Encryption: the encrypted project and the encrypted backups** (item 113, part 2). Two switches per project (File > Options >
  Encryption). **Encrypted backups**: each backup is `<name>.zip.gpg`, encrypted to the writer's key and the recovery key; the
  device needs only the public keys to make one, so a stolen device or a leaked sync folder does not open it; also for projects
  in Scrivener format. Restore From Backup asks for the passphrase when the key is locked and then restores as before; the
  backup list, the number of backups kept and Move Old Backups count them with the plain ones, which stay readable; every
  encrypted backup is checked by decrypting it again when the key is unlocked (else by its structure). **Encrypted project**:
  every file of the project folder is encrypted on its own (texts, notes, the project file, snapshots, conflict copies, the save
  journal and its waiting files, settings, objects, mind maps, pictures and media), so sync programs, the lock and the conflict
  copies work per file as before; only the lock and a small plain marker (`encryption.json`, the two keys' fingerprints) stay
  plain. Quillbinder's own format only: the switch is greyed for a Scrivener project with the reason, and an encrypted project
  is not saved in Scrivener format. Turning it on or off converts the whole project once with a progress window; a crash in the
  middle leaves every file either old or new, the project opens, and the next opening finishes the conversion. An encrypted
  project opens with the passphrase kept on the device (asked once and then remembered), or says that the key is not on this
  device and offers Import Keys, without changing anything; a damaged encrypted file is reported for its document and the rest
  opens. Pictures, PDF files and media are shown from decrypted copies in a private folder in memory, removed when the project
  closes.

- **Encryption: the findings of the review** (item 113). Save As and Save a Copy of an encrypted project stay encrypted; a computer
  without both public keys, a marker that cannot be read, or a conversion while another computer has the project open are
  refused; no handwriting learning, plain temporary files or title in a conflict copy, interrupted-save copy or emergency
  copy while an encrypted project is open (they carry the document's number); smaller fixes and manual sentences (Encryption
  section of the manual).
- **Encryption: the key wizard, Import Keys, Export Keys and File > Options > Encryption** (item 113, part 3). **Create
  Keys** proposes six random words as the passphrase (an own one is allowed, a weak one refused), makes the writer's key and
  the recovery key and writes the folder "Quillbinder Keys yyyy-mm-dd" at a place the writer picks (a USB stick; the project,
  backup and sync folders are refused): the two secret files each locked by their own passphrase, the two public files and
  a README.txt in the program's language without any secret (what each file is, where to keep it, how to open files in
  Kleopatra, Gpg4win or with gpg, how to add the key on another device). The recovery passphrase is shown once, to be written
  on paper, and is stored in no file. The wizard checks by asking for two of its words, reading the files back and opening a
  test file with each key, and offers a second copy of the folder. **Import Keys** takes the folder on another device with the
  passphrase typed once; **Import a Key File** takes a key file of the writer's own (version 4 Curve25519 only); **Export
  Keys** writes the folder again; **Forget the passphrase on this device** clears the key store entry. The page shows the keys
  of the device with their fingerprints and the two switches of the open project (Encrypted backups, Encrypted project, the
  second greyed for a Scrivener project with the reason). The manual has a page on opening the files without Quillbinder and on
  what encryption protects; design decision 5 is rewritten (optional encryption at rest, OpenPGP).

- **The groundwork of the built-in encryption** (no function in the menus yet): OpenPGP keys of version 4 on Curve25519 (an
  Ed25519 key with a Cv25519 subkey) are made, exported and imported as `.asc` files; texts and files are encrypted to the
  writer's key and the recovery key (AES-256 with the integrity check of OpenPGP, no newer packet kinds), and GnuPG 2.4 and
  2.5, and so Kleopatra and Gpg4win, open them without Quillbinder; files GnuPG makes and keys GnuPG makes work in
  Quillbinder too. Keys of other kinds (RSA, versions 5 and 6, post-quantum, other curves) are refused with a message. A
  passphrase generator gives six words of the EFF's word list (English); a passphrase of the writer's own that is too short
  or too easy to guess is refused. The passphrase can be kept in the system's key store (KWallet or the Secret Service,
  Windows Credential Manager, Android Keystore) through QtKeychain 0.18.0; the program gets no new library for any of it.

- **Third-party parts for the built-in encryption and the AI add-ons are prepared** (no function of the program yet): three new
  ready-made packs of libraries for the Linux build (Botan, RNP, json-c, bzip2 and zlib; ONNX Runtime; ggml, whisper.cpp,
  llama.cpp, qwentts.cpp and Sonic), the daily security watch follows each new part, and `THIRD-PARTY.md` and Help > Third-Party
  Licenses (at the next AppImage) name the parts that go into the program.

### Fixes found by the first full test

- **Options > Read Aloud**: the language, model and device boxes now tell in their tool tips where they are kept (fixed to the
  program: the voice models belong to this computer), like the other option pages.
- **The focus frame** no longer listens to the application's focus signal while the window is being closed.
- The checks of the toolbar rows (suites v0910, v0911), the spelling menu (v0403) and the View > Toolbars list (v0990g) now
  know the Read Aloud toolbar and the Appearance menu in the short spelling menu.

### Menus and names

The menu walk (UR-06, UR-15, item 118): names that said the same thing in two ways, menus that were too long or too deep,
and commands without an Alt letter. Renamed commands (old -> new):

- Navigate > Inspect: the long tooltips are gone from the menu: "Synopsis and Notes", "Bookmarks", "Metadata", "Snapshots",
  "Comments and Footnotes", "Mind Map", "Objects" (the tab buttons keep their tooltips).
- Paste Formatting -> **Apply Copied Formatting** (Ctrl+Alt+V as before); Paste with Formatting -> **Paste With Formatting**.
- Appearance menus use the View names: Fixed Width Editor, Label Color in Binder, Label Color in Icons, Status Stamps, Label
  Color in Index Cards. The Search button's menu shows **Find...** (the Find command itself).
- Navigate > Open: In Editor, In Other Editor, In Copyholder, As Quick Reference; Documents > Split: At Selection, With
  Selection as Title; Edit > Move: Move Left and Move Right (the tooltips say "Out of the folder" and "Into the item above").
- Default Text Formatting... -> **Project Formatting Settings...** (menu and format bar); Image From File... -> **Picture
  From File...** (its window: "Insert Picture"); Convert to File -> **Convert to Text Document**; Sheet to Object ->
  **Convert Sheet to Object**.
- One capitals rule: Load Project Settings From File..., Icon From Text..., Remove From Application Menu, Take Snapshot
  With Title..., Paste With Formatting.
- No "..." on commands that only show something: Report a Problem, Third-Party Licenses, System Information, List of All
  Placeholders, Project Statistics, Writing History, Print Preview (also the mind map's), Window > Objects. **Add to Application
  Menu...** asks, so it has it. The Appearance menus write the one character instead of three periods.

Shape of the menus:

- Format > Style lists the styles of the style list (as the format bar and the right-click menu do); with more than ten
  styles it is the scrolling list. All styles stay in the Styles Panel.
- The right-click menu of a binder item leaves out Convert to Folder, Convert to Text Document, Convert Sheet to Object and
  Merge when they cannot act (the Documents menu keeps them grayed).
- Edit > Select (one entry) is gone: **Select Annotation or Note** follows Select All.
- View > Toolbars and the toolbars' right-click menu are in groups; **Show Format Bar** is also in View > Text Editing.
- On a misspelled word, Appearance is in the short menu right after Ignore. In the mind map, Format > Note Style lists the
  note styles directly; Redefine and Delete ask which style.
- Every command has an Alt letter (also Label and Status, whose names are the project's); Find Command no longer lists the
  entries of Go To, Open Quick Reference, Back To and Forward To.
- The line spacing menu has 1.09 as the format bar's list has. F1 in Project Statistics opens section 10 of the manual.

New suite `v0990g` checks all of it.

Three usability points (Linux first).

- **Tables no longer catch the keyboard**: **Ctrl+Return** and **Down** in the last row leave the table below it, **Up** in
  the first row leaves it above (an empty paragraph is made there where none is beside the table; one step for Undo). In a
  cell of several lines Up and Down first go through its lines.
- **A clear line shows the part with the keyboard**: 2 px in the theme's highlight color around the binder, the editor, the
  corkboard, the outliner, the inspector or the copyholder, in every theme, one at a time.
- **Compile can be cancelled**: the progress window has a **Cancel** button (and **Esc**) and shows "12 of 148" (the
  documents done and their total). Cancel stops after the document being made, makes no file, leaves an older file of that
  name as it was (the output is written under a temporary name beside it and moved into place at the end), stops outside
  converters (LibreOffice, Pandoc) with what they started, and says so in the message line.
- **Link colors reach 4.5 : 1**: the links in the text and in the interface of every built-in theme, on every paper and
  background the theme shows them on, each text area with the link color of its own paper (editor, index cards, synopsis, notes, composition mode; the standard olive paper had 4.05 : 1). Own colors are never changed; **File >
  Options > Appearance** shows a note, which blocks nothing, when own colors fall below 4.5 : 1 (it names the pair and the
  ratio).

## 0.95.0 beta (2026-11-26)

New functions and fixes (Linux first; the AppImage stays on the runtime `u2404-qt6.12-r2`).

- **Quillbinder speaks eleven languages**. Besides English and German: Spanish, French, Portuguese (Brazil), Italian,
  Russian, Indonesian, Turkish, Polish and Dutch. Each is shown by its own name in the language list; the nine new ones are
  machine translations and are marked so ("(machine translation)", in the language of the program) until a speaker has
  checked them. The list is on the first-start page and in **File > Options > General > Startup**; a new language is used
  from the next start. At a true first start the program takes the language of the system when it is one of the eleven
  (else English); an installation that is updated keeps what it had. Numbers, dates and units follow the language.
- **The manual, the quick start guide and the welcome project follow the language** (English where a language has none).
  F1 and the links between sections find the right place in a translated manual by its place in the list of headings, so a
  translated manual has the same headings as the English one. The note in the options that they stay in English is gone.
- **Spelling dictionaries for the nine new languages as add-ons**, one per language (Spanish es_ES, French fr_FR, Portuguese
  pt_BR, Italian it_IT, Russian ru_RU, Indonesian id_ID, Turkish tr_TR, Polish pl_PL, Dutch nl_NL), unchanged from
  LibreOffice's dictionaries (tag libreoffice-25.8.7.3), each with its license and source; the download page lists them. The
  spell checker now reads the Polish dictionary's encoding (ISO 8859-2).
- **Speech Transcription**: the main and the fallback language are chosen from the eleven languages (a language stored
  earlier stays selectable).
- **Keyboard sets for more layouts** (0.94.0): French, Belgian, Spanish, Italian, Portuguese, Turkish and Dutch keyboards
  get the keys without AltGr at the first start, as German keyboards do; the Polish programmer's layout and the others that
  use AltGr for letters also move four commands that sat on Ctrl+Alt+letter (copy and paste formatting, go to notes, show
  ruler). Russian and Indonesian keep the usual keys.
- **Plural forms** follow the language: Russian and Polish have a third form for 2 to 4, French and Portuguese call 0
  singular, Indonesian and Turkish have no plural after a number.
- **The inspector's menu entries** (Navigate > Inspect) get their Alt letters from the translated names.
- **The object lists' values** (role, kind, season, precipitation) are marked for translation like every other text, and the
  welcome project of each language stores the values the program's list shows in that language (`tools/align-welcome-choices.py`).

- **Themes and profiles.** A theme is only the look; a profile keeps everything else: the language, all options, the
  toolbars and their places, the window's size and place, the panels, the keyboard set, the backups and the backup
  folder, the checks for updates, the standard colors and the saved layouts, and it names its theme. **View > Profiles**
  switches at once (the language needs a restart; the program says so). **Manage Profiles** saves the settings as a
  new profile, renames, copies, deletes, exports and imports profiles (a file that names folders or programs asks
  first). A program that has been used before takes its settings as the profile **Default** at the update; a new
  installation starts with the standard settings, in the light or dark theme as the system is set. A profile made on a
  large screen fits a smaller screen or a tablet. The old **Save Options to File** and **Load Options from File** are
  replaced by exporting and importing a profile (an old options file can be imported as a profile). A **Profiles**
  toolbar (off at first) shows the profile in use. The welcome project has a page about themes and profiles.
- **Shelin's Dark Theme** is a new built-in theme, at the top of the theme list. It can be deleted and then stays
  away after updates.
- **Shelin's** is a built-in profile, at the top of the profile list. It uses the new theme. It can be deleted and
  then stays away after updates.
- **Profiles, fixes found in a review.** Switching profiles while a project with its own settings is open no longer
  mixes the project's values into the profile that is left or writes the profile's values into the project (the export
  is refused while Options edit This Project). Renaming a profile by case only ("work" to "Work") keeps it. The marks
  of things done once (the first-start page, the placed tool buttons) are no profile settings, so a switch does not
  bring the first-start page back. Every non-empty value of a program, folder, file or address setting in an imported
  profile is asked about, and so are the places of a profile file that another computer wrote (a file copied into
  the profiles folder) at the switch. A switch to a profile that keeps fewer backups asks first; a failed write of
  the settings is told; layouts that cannot all be set leave the old ones; an own theme's name with a backslash or two
  dots is refused.
- **A Labels toolbar** (off at first, **View > Toolbars > Labels**): the label colors of the open project side by
  side, a click sets the label of the selected documents, and a button takes the label away.
- **Standard Colors** in **File > Options > Appearance**: the labels new projects start with (existing projects keep
  theirs), the six colors of the text color and highlight palettes, and the colors the two buttons start with. They
  belong to the profile. **Defaults** gives the program's standard back.
- **File > Options > Keyboard: Use the Set of My Keyboard Layout.** The keyboard set of 0.94.0 was chosen only
  at the first start, so a writer who had updated kept keys that need AltGr. The new button applies the set that fits
  the layout in use now, after listing what changes; shortcuts you set yourself are kept.

- **The Bookmarks tab keeps the sizes of its three parts**. The heights of the two lists and of the text below them
  were lost after a restart or a program update when no bookmark was chosen at that moment (the text part, being
  hidden, was written as size 0) or when the inspector was hidden. The sizes you gave are kept as they were and come
  back, also for the Synopsis and Snapshots tabs.

- **Each part of the Bookmarks tab zooms on its own**. Ctrl + mouse wheel over Document Bookmarks, over Project Bookmarks
  and over the bookmarked text below them changes only that part (before, the two lists zoomed together). With **View >
  Zoom Inspector Tabs Separately** on or off it is the same. The zoom you had for both lists is taken for both at first;
  **File > Options > Editing** lists the three parts, and the zoom list in the inspector names the one you zoomed last.

- **Cutting targets**. The target fields for the Draft, the session and a document take negative numbers (there is no
  option to switch on). A negative target is a cutting target ("cut 2,000 words today", "bring this chapter down to
  4,000 words"): its bar fills as the count falls, and a negative number is shown in red. With a negative session target
  today's count is net and goes below 0, in red, where more words were cut than written; with a positive one it stays as
  it was. In a project in Scrivener format the .scriv holds "no target" for a negative one (Scrivener has no such target)
  and the working copy keeps the number, also when the .scriv is read again.

- **Highlights are drawn exactly as picked**. A highlight was drawn about one third transparent, so a light green over a
  dark field or on a yellowish page showed as another color. It is drawn fully now. Where the text on it would fall below
  a contrast of 4.5 : 1, the text is shown dark or light on the screen only; the stored colors, the saved file and the
  compiled file keep what you picked.

- **The first-start page says plainly what moving the AppImage does**. The checkbox reads "Move the AppImage to
  ~/Applications, a fixed place the menu entry starts it from" (the bracket that sounded as if the move broke the entry is
  gone), and the grey line adds that an AppImage you move yourself has to be added to the menu again. Add to Application
  Menu always writes the file's current place and replaces an older entry.

- **25 backups are kept at first**. A new installation keeps the newest 25 backups of each project (it was 5); a number
  already saved stays. On the first-start page and in **File > Options > Backup** the field holds only the number and the
  words stand around it: "Keep the newest [25] backups of each project".

- **Translation Helper 1.5: eleven languages**. The add-on Translation and Proofreading is now called **Translation
  Helper** (Edit > Writing Tools, the Add-on Manager, the notice of a missing add-on, File > Options > Translation
  Helper) and says in its window, its description and the manual: "This tool gives suggestions only. Its translations
  are not precise: check each one, which needs a working knowledge of both languages." It translates between any two
  of English, German, Spanish, French, Portuguese (Brazil), Italian, Russian, Indonesian, Turkish, Polish and Dutch,
  chosen in two drop-down lists. Each language has two small OPUS-MT models (to and from English, Apache-2.0 or CC BY 4.0,
  pinned by revision and checksum, in the new release *models-4*); a pair without English goes through English, and a
  note under the result says so. A dictionary per language from the Wiktionary (CC BY-SA 4.0, a separate download
  with its license shown first) gives the word classes and meanings of a single word; a language without a usable
  extract gets the model's translations only. A single word keeps its correction, shown as a suggestion. The
  add-on's own texts come in the eleven languages of the program. The 1.4 settings keep working (German to English is
  the first choice, the German dictionary and downloaded models stay). The options page showed "%5</a>%6" for the
  download line of a dictionary (a model without a memory need); fixed.
- **Program**: the command in Edit > Writing Tools and the notice for an add-on that is not installed carry the new
  name (German: Übersetzungshelfer).

For developers: *models/convert.py* pins the revisions of the models of *models-4* and builds its catalog
(`--placeholders`, `--assemble`); the workflow *translator-data-4.yml* builds the release (models and dictionaries) on
GitHub's runner and writes the catalog; *tools/make-dictionary.py* builds the dictionary of any of the nine languages.

## 0.94.0 beta (2026-11-25)

New functions and fixes (a program update for 0.93.x; the AppImage stays on the runtime `u2404-qt6.12-r2`).

- **A Quick Reference window no longer crashes when it is closed while its menu is open**. The menu of the document
  icon in the window's header (Reveal in Binder, Open in the Editor, Project Bookmarks) kept the window from being
  deleted safely: a close request from the window manager while the menu was open ended the program with a "double
  free" error. The close request is now held until the menu has ended and then carried out. The same holds for the
  menus of the mind map windows, the Objects window and the media player of a panel.
- **A new mind map note gets the keyboard**. After **New Note** in the inspector's mind map (button, menu or a
  double-click) the note showed its text selected, but the keys went to the part that had the focus before, often the
  binder. The note's editor now takes the focus.
- **Documents moved to the Trash leave the corkboard at once**. Three documents chosen in the binder and moved to the
  Trash with **Delete** stayed on the corkboard ("3 documents") until another item was chosen. A corkboard or outliner
  that shows several chosen documents lets those go that were moved to the Trash.
- **The inspector shows the document chosen in the binder**. When the editor already showed the chosen document while
  the inspector showed another one, a click in the binder left the inspector where it was (found by a check that
  failed on Windows only). After a choice in the binder the inspector always shows the chosen document.
- **Imported text and pastes are no session words**. After **Import and Split** of a long text the Project Targets
  counted all imported words as written in the session; the first opening of a project counted its words too; and
  after **Reset Session Now** the tooltip of the quick-search field kept the old number until the next change. One
  rule now: imported text, the words a project holds when it is opened the first time, and a paste of more than 200
  words do not count as session words; the tooltip follows **Reset Session Now** at once.
- **Back Up Now tells its success under the binder**. The box "Backup saved" that waited for OK (and on Android blocked
  later steps when it was left open) is gone. The message line under the binder says "Backup saved." with a link **Show Folder**
  (the path is in the tooltip; a message with a link stays 10 seconds); boxes come only for failures and for a backup that is incomplete.
- **Small layout points**. The Project Targets window keeps the room of its progress bars from the start, so its
  fields no longer move under the mouse when a target is set. On a screen narrower than 1600 px the window opens
  maximized the first time (when no saved state exists). The window's size, place and state are saved a moment after
  each change, not only when the program ends (they were lost after a crash).
- **Translation and Proofreading 1.4**. A single word, German to English or English to German, shows the
  translation of each word class (a German word that is a verb in lower case and a noun with a capital gets both),
  then similar translations (from English to German: similar German words from the German dictionary), then the short
  description, instead of repeating the word. **Automatic** translates a lone German word instead of proofreading it
  (with the German dictionary installed). German typed in lower case translates better: the dictionary puts the
  capitals of nouns right in the copy the model gets (the writer's text stays as it is); without the dictionary a
  note says that German nouns need capitals. A notice at the top of the add-on's pane names what is missing (a
  translation model, the German dictionary) with a button to the add-on's options. Models are unloaded after 15
  minutes without use (File > Options > Proofreading > Speed). Fixes: no alternatives that differ only in capitals,
  no "Spelling" line for words of the result, "number" is no longer read as "numb", and the hints in the empty fields
  wrap.
- **One place per topic in the menus, and Find Command**. "Layout" stood in three menus; fonts under Navigate; the
  add-on commands in File, Edit and Help; the link commands in Edit while images, tables and notes were in Insert.
  Now **View > Layout** holds the positions of the binder, editor and inspector, the saved layouts, **Save Current
  Layout...** and **Manage Layouts...** (Window > Layouts is gone); **View > Editor Layout** is **View > Split
  Editor**; the font commands moved from Navigate > Fonts to **Format > Font**; **Link to Document...**, **Link to
  Object...** and **Insert Web Link...** moved from Edit to **Insert**; **Help > Add-ons and Updates** holds the
  Add-on Manager, Install Update or Add-on (out of File), Check for Updates Now and Check for Updates at Startup
  (Edit > Writing Tools holds the tools only). **Help > Find Command...** opens a window with a search field and the
  list of all menu commands with their menu and shortcut: typing narrows the list, Return or a double-click runs the
  chosen command, and a command that is off is shown grayed and does not run. It has no shortcut (Ctrl+Shift+P is the
  mind map's Page Setup). The commands keep their internal names, so saved shortcuts and toolbars are not affected.
- **Help has 13 entries instead of 18**. **Open Plugin Folder**, **Developer Guide**, **Crash Reports**, **This
  Computer** and **System Information** are in the submenu **Help > Troubleshooting and Development**.
- **The first start is one page**. The window with the backup settings, the question about the application menu (Linux
  AppImage), its confirmation box and the note about the check for updates are one page with one **OK**: the backups,
  the application menu (with a line that **Help > Add to Application Menu** or **Remove from Application Menu**
  changes it later) and the tick box for the check for updates. No box confirms the menu entry (a failure is still
  told), and the welcome project opens without an empty main window showing first. On Linux, **Help > Add to
  Application Menu** turns into **Remove from Application Menu** while the entry exists and takes away what adding made
  (the entry file, the icon and the file types).
- **The AppImage can move to ~/Applications with the menu entry** (Linux). Adding the entry, on the first-start page and
  with the Help command, offers to move the AppImage to *~/Applications* (a check box, ticked at first when it is not
  there yet), so that the entry points to a place where the file stays; before, an AppImage in Downloads that was moved
  or deleted could not be started from the menu. After the move, program updates, the *.before-update* copy and System
  Information use the new place at once. A move that fails (another file of that name, no room) loses nothing: the
  file stays, the entry points there, and a message says why.
- **The full AppImage shows its first start**. It unpacked its add-ons (13, about 159 MB) without any sign for 10 s or
  more. Now a window with the program's logo, a progress bar and "Installing 13 add-ons (159 MB)..." shows during the
  installation (one call of the program for the folder of packages, `quillbinder --install-folder <folder>`, instead
  of one call per package; the marker file and its rules stay: once per version, a removed add-on stays removed, no
  marker when a package fails). Without a display it runs without the window. The download page can name the space of
  the add-ons beside the full version's button when the release gives the number (a file `full-addons-size`).

- **One name and one key per command**. Ctrl+Shift+Return, **Insert > Media Timestamp** and **Navigate > Media >
  Insert Timestamp** were one command under two names; it is now **Insert Media Timestamp** in both places (the entry in
  Insert only shows the key of the one command), and the Alt letter of the Insert menu's entries (Alt+T was given to
  Table and to the timestamp) is its own. **Navigate > Inspect** listed 7 of the inspector's 9 tabs and called the first
  one "Notes" while its tooltip says "Synopsis and notes": it now lists every tab, also those of the writing tools
  (Speech Transcription, Translation and Proofreading), under the name of the tab's tooltip. A new check walks all
  menus: no two commands share a shortcut and no menu has two entries with the same Alt letter.
- **Return and Space in the binder: a menu option, off at first**. Return made a new empty document and Space opened a
  Quick Reference window (the quick-add keys); a file manager opens the item with Return, and a phrase with a space
  typed to find a title opened a window for each space. The new entry **View > Quick-Add Keys in the Binder** is
  unchecked (also after an update): Return opens the selected document in the editor and puts the keyboard there,
  Space belongs to the binder's type-ahead search (this also holds for the list of a collection or a search). Checked,
  the keys are as before.
- **Shortcuts follow the keyboard layout**. The menus showed Ctrl+{, Ctrl+|, Ctrl+} (align), Ctrl+[ and Ctrl+] (back,
  forward), Ctrl+\\ (list of script elements) and Ctrl+= (subscript); on a German keyboard these need AltGr, and with
  the German layout on X11 Ctrl+AltGr+7, < and 0 triggered the alignment as chords the labels did not show. At the
  very first start (no shortcut settings, no earlier start) the program asks the system for the keyboard layout and keeps
  the answer: a German or Austrian layout gets a set without AltGr (Alt+Shift+L, E, R to align, Alt+Shift+B and F for
  back and forward, Ctrl+Shift+O for the list of script elements, Ctrl+Shift+D for subscript; in the mind map also
  Alt+Shift+J, Ctrl+Shift+PageUp and PageDown), every other layout the set as before. A program that was used before,
  and every shortcut changed in **File > Options > Keyboard**, stays as it is. Linux asks the keyboard settings of the
  desktop (KDE, GNOME), the X server or the system's default; Windows the language of the keyboard layout; Android the
  language of the keyboard (this last way is not tried on a device).
- **Composition mode: the bar is readable in light themes**. After the theme "Light" the buttons Inspector, Exit (Esc),
  the one beside them and the zoom box of the bottom bar were light gray on light gray (1.2:1). The bar is dark in
  every theme now and its buttons, box and texts have their own colors; a check measures the contrast of the bar for
  every built-in theme (at least 4.5:1, as WCAG 2.2 asks for text).
- **Card text and ruler numbers are readable**. The text of an index card that is taken from the document (a card
  without a synopsis) was 3.1:1 on the card and the numbers of the ruler 2.5:1 in the default theme. Both have at
  least 4.5:1 in every built-in theme now (the text of a synopsis too); a check measures them.
- **One theme button instead of four buttons and a list**. Bright, Dark, U1, U2 and the theme list took 333 px of the
  toolbar. Now one button, **Theme**, has a menu: **Light**, **Dark**, **My Look 1**, **My Look 2**, then every theme
  (the one in use checked) and at the end **Save the Current Look as My Look 1** and **...as My Look 2**. Light shows
  the theme Light (it showed the theme that follows the desktop for some), an empty My Look says so in the menu and
  explains itself in its tool tip. U1 and U2 are called My Look 1 and My Look 2 in the menus, tool tips and the manual
  (the saved themes keep their file names). The button is in the Themes toolbar, which is off at first, also for those
  who had it shown (once; **View > Toolbars > Themes** shows it again). The theme choices moved from the Window menu to **View > Themes** (the same commands; Window has no Themes entry).
- **The manual has a contents list and a search**. F1 opened one long text without a contents list, a search or jumps.
  The window now has the headings of the manual on the left (a click jumps to one) and a search field (**Ctrl+F**;
  **Return** and **Shift+Return**, or the buttons Next and Previous, show the next and the previous hit; the line
  beside the field says which hit of how many is shown, and all hits are marked). **F1 opens the part that fits**: the
  document, the corkboard, the outliner, Combined Text, the binder, the tab of the inspector with the keyboard, and the
  open dialog (compile, options, project settings, themes, add-ons, styles and the other main dialogs); a dialog
  without a part of its own opens the start. What is meant for people who build the program (the design decisions, the
  environment variables, plugins and packages, the project folder's files) moved from the manual to the developer guide
  (**Help > Troubleshooting and Development > Developer Guide**); the manual's sections after section 19 are renumbered
  (troubleshooting is section 20).
- **The first compile with a title page asks for the author's name**. The title page of the project templates reads
  "by" and the author's name; a compile to Word gave "by" and nothing after it because the name is asked nowhere. The
  first compile that writes a title page now asks (first and last name, kept with the author information in **File >
  Options > General**), once. If the name is left empty, the "by" line is left out, in every format.
- **The add-on install window names what the add-on does**. The window of Speech Transcription began with whisper.cpp,
  Vulkan, Qt Multimedia 6.12.1, a TLS plugin and the runtime name. It now begins with what the add-on does for a writer;
  the technical lines are under **Details**, which is folded (a new optional field "details" of the add-on's
  manifest). The window of the full AppImage that shows the add-ons being installed names each one by its name from the
  manifest ("Media Playback"), not by its id.
- **The download page lists the add-ons and warns about the question of the desktop**. Under each system's other
  downloads the page lists the add-ons of the release (name, one line and size). The Linux steps say that the desktop
  (KDE Plasma) may ask whether to execute the file after the double-click. The release workflow writes the installed
  size of the full version's add-ons (**tools/full-addons-size.py**) for the line about disk space, which the page
  already read.

- **System test (Linux): S-P03 and S-T03 follow the Android copy**. S-P03 saves before its second Save As (since 0.93.0
  Save As writes nothing more into the original); a right click in S-T03 brings the place into sight in a scroll area
  around the editor. The system test runs only when asked.
- **A message line under the binder, and tool interface 1.2**. Short messages of the program and of add-ons appear in a
  small line under the binder: one at a time, each for 5 seconds (10 seconds with a link) or until it is clicked; the
  others wait. The tool interface has a new host call, `showMessage(text, milliseconds)` (add-ons call it only when the program
  says 1.2 or later; older add-ons keep working). Translation and Proofreading 1.4 and Speech Transcription 1.9 free their models
  after 15 minutes without use (the time can be changed in their options; Speech Transcription has a new field "Free the model
  after") and say "Model unloaded, RAM usage minimal" in this line. **Help > Troubleshooting and Development > System
  Information** names the memory the program holds (resident size).
- **Writing progress in the footer**. With a session or draft target set, the footer shows a small bar and "83 / 1,000 today"
  and "12,400 / 80,000 draft" beside the word count; a click opens **Project Targets**. The two thin lines under the quick search
  field stay as an option (**File > Options > Appearance > General Interface**, on at first).
- **Import and Split at headings**. For .docx, .odt and .md files: Heading 1 becomes a folder, Heading 2 a folder or a document
  (chosen in the window), the text between headings becomes documents, lower headings stay in the text. The window shows the
  resulting binder as a tree before anything is imported. The title of a document that no heading names follows one rule,
  stated in the window and the same in every mode: the first line of its text that is not empty (shortened to 120 characters
  when longer), otherwise "<file name> <number>"; before, most documents got the file name whenever the first line was empty
  or long.
- **Documents > Group**. The selected items move into a new folder at the place of the first one; its title is ready for
  typing; one undo step (**Edit > Undo** with the keyboard in the binder; Ctrl+Shift+J).
- **Objects: small points**. Tab from the name of an object goes to Full name; the dialog for "Appears in" takes several
  documents at once (Ctrl or Shift); the "+" buttons beside the link fields are framed buttons of normal size.
- **Characters and places as Objects**. **Documents > Convert > Sheet to Object** (also in the binder's context menu) makes an
  Object of each selected sheet document: the title is the name, the text goes into Other, a picture becomes the picture; the
  folder's name (Characters, Places) chooses the kind. The binder item stays and from then on shows the Object when it is
  selected and opens it with Return. The document keeps its text, in a Scrivener project too; the link is kept in the project's
  own Objects data. One undo step.
- **A notice for a missing add-on**. **Edit > Writing Tools** keeps "Translate and Proofread" and "Speech Transcription" while
  the add-on is not installed (or switched off); they show a notice with a button to **Help > Add-ons and Updates > Add-on
  Manager**. Before, nothing in the program led to them.
- **"This project" keeps only the changed option**. Options set for "This project" could take the toolbar lists, the hidden
  toolbars and the revision colors along with the one changed option (a fault of earlier versions too, shown by a new key
  count; it depended on the size of the settings files). Only what was changed goes into the project now.

## 0.93.1 beta (2026-11-24)

Fixes and small changes (a program update for 0.93.0; the AppImage stays on the runtime `u2404-qt6.12-r2`).

- **Fonts named by their kind** ("monospace", "serif", "sans-serif") work on systems that do not know these names.
  The style **Code Span** and other text in such a font is shown and written into Word, e-book and PDF files in a
  font of that kind wherever the system does not know the names (on Android tablets it was the system's default font, so a text
  message in Code Span reached a Word file without its fixed-width font). On Linux, which knows the names, nothing
  changes.
- **Search and the counts keep less in memory.** The plain texts kept for search, the word counts and the targets are
  held up to about 8 MB; past that a text is read from its file each time it is needed (large projects use less
  memory, mostly on tablets; nothing changes in what is found or counted).
- **Help > System Information names more for reports from tablets.** It also names the area a window can use on
  each screen, the input devices (keyboard, mouse, touch screen, pen) and whether the on-screen keyboard is shown.
- **Help > Third-Party Licenses names Qt PDF with its own source.** Since Qt 6.12 Qt PDF is released with Qt
  WebEngine and has a version of its own (Qt PDF 6.140.0 for Qt 6.12), and Qt's own source release no longer holds
  it: the list names it as a part of its own with its source, `qtwebengine-everywhere-src-6.140.0.tar.xz`, which the
  release "Third-party source code" gets with this version. The parts Qt carries inside itself are listed in the
  versions of Qt 6.12.1 (0.93.0 still showed those of Qt 6.12.0, such as zlib 1.3.2 instead of 1.4 and HarfBuzz
  14.5.0 instead of 15.1.0); the made-up parts of Qt's own tests are left out.

For developers (nothing changes in the program): the official entry of Translation and Proofreading describes 1.3
and names the add-on's folder in this repository (`folder`, used by the three official add-on workflows through
`tools/addon-entry.py`); the add-on's own packaging script names the program's runtime (it named the runtime before
0.93.0); `tools/get-ffmpeg.sh` builds FFmpeg anew when a folder holds another FFmpeg version; the workflows use the
artifact actions that run on Node.js 24; the security watch follows Qt PDF's own releases; the official add-on
workflows try a cut-off download of test data again.

## 0.93.0 beta (2026-11-24)

A new AppImage for Linux, on Qt 6.12.1, whose built-in libraries bring safety fixes: the check for updates offers it
as a recommended security update (a program update cannot bring those libraries, so 0.93.0 needs the new AppImage
once; later program updates fit it). Four new functions (the panes placed by the
window's shape, File > Save As, an overview for the mind map, the translator for single words and both directions),
and many fixes of the safety nets around saving and backups. The add-ons that bring their own libraries are rebuilt
and need 0.93.0 (the check for updates and **File > Install Update or Add-on** tell you).

- **Qt 6.12.1** (before: 6.12.0). The libraries Qt carries inside itself are newer, with safety fixes: zlib 1.4,
  HarfBuzz 15.1.0, PCRE2 10.49, libpng 1.6.59, libjpeg-turbo 3.2.1, FreeType 2.15.0 and md4c 0.6.0. Because the
  AppImage carries them, a program update alone cannot bring them: the check for updates offers the new AppImage
  (the runtime is called `u2404-qt6.12-r2`).
- **The panes placed by the window's shape.** A window taller than wide now shows two rows: the editor in the full
  width, and the binder and the inspector beside each other in the other row. **View > Layout > Upright window**
  chooses whether the editor's row is the upper one (Editor in the Middle) or the lower one (Editor at the Bottom),
  and whether the binder is left or right. A wide window (a square one counts as wide) keeps three columns; **View >
  Layout > Wide window** chooses any of the six orders. The window follows its shape by itself (also when a tablet is
  turned), and each shape comes back as you left it, places and sizes. **Reset Layout** puts the shown shape back to
  its start values. The choices are kept per computer in the program's settings, never in a project. A hidden binder
  or inspector leaves its room to the other one. With the on-screen keyboard (Android) the row of the binder and the
  inspector keeps its height.
- **File > Save As…** (Ctrl+Shift+S) replaces the menu "Project Format" of the File menu. Type the name and choose the place; the
  file type in the dialog (Scrivener 3 Project or Quillbinder Project) decides the format, so the same command changes
  the format and saves a project under another name or in another place. The window then works on the new project, and
  every later save goes there; the original stays on disk as it was, and what you had not saved yet goes into the new
  project only. The new project starts its own series of backups (the backups so far stay with the original), and
  its title is the name you typed. The copies that leave the window on the original are in **File > Export** now:
  Scrivener Project... and (new there) Quillbinder Project.... A toolbar or shortcut you set for the old entries
  (Quillbinder Project, Scrivener 3 Project, Save a Copy as ...) is left out quietly.
- **An overview for the mind map.** A small map in the top left corner of a board (in the inspector's tab and in the large
  window) shows all of the board and a frame for the part you see; click in it to move the view there, drag the frame to
  move the view with it. It shows by itself when some of the board lies outside the view and hides when all of it fits;
  the new button after **Menu** in the board's bar (or the entry Overview Always Shown in the board's View menu) keeps it shown. Drag the grip in its
  corner to change its size. The text **Fixed: ...** of a fixed board now stands in the bar itself, shortened when the
  bar is narrow, and the row under the bar is gone.
- **Translation and Proofreading 1.3: a word on its own, and both directions.** Type one English word: below it the
  panel says what the word means, in English, with the classes it belongs to (the meanings are from the dictionary
  WordNet 3.0, built into the add-on, and the output says so); a word WordNet does not have gets a meaning written by
  the add-on's chat model (Qwen3 4B, or Qwen3 1.7B) with a warning that it may be inaccurate, and without such a model
  the output says what can be downloaded. Type one German word: it is looked up first in a German dictionary (an
  extract of the Wiktionary, a separate download in the add-on's options, shown with its license, CC BY-SA 4.0, before
  it comes), which gives the base form, the word classes, the meanings and the English words of each meaning
  ("fluchen", verb: to curse, to swear); the first five meanings of a class are shown and the rest is behind "more".
  A class the dictionary has no English word for, and a word it does not have, are translated by the small model, with
  a warning. "Similar" follows the English word you chose, and only its word class. The old lines "The model's other
  words here:" (word pane) and "Other translations:" under a single word are gone: they were beginnings of other
  sentences, which with the large model were often names. For a short text of several words, "Other translations:"
  now lists the model's best complete translations, without names it made up.
- **Swap and Translate back; English to German.** Two new buttons: **Swap** turns German to English into English to
  German and back (the result moves into the text and is translated the other way), **Translate back** shows below
  the result what the translation says in the language of your text, until you change the text. English to German is
  new: **OPUS-MT English to German (small)** is downloaded on request (the reverse model is offered when you press
  Translate back without it). One English word in English to German is translated by its word classes, as one
  German word is the other way round. The second row of the controls shows the translation model while you translate
  (switching it changes the translation), and the list of styles ("Correct", "More Formal") is only there while you
  proofread.
- **Single words and up to three words never go to the large translation model**, which puts names first on single
  words: the dictionary first, else the small model (also when the large one is chosen; when the small one is not
  downloaded, a note offers it). The large model's description now says it is for whole sentences. (The models are
  on the new release *models-3*; the workflow `translator-data.yml` makes it.)
- **Notes start as plain text.** The notes of a document and the project notes no longer take the font, size, indent, spacing
  or style of the project's text formatting: new notes and new text in empty notes are plain, in the interface's font; what you
  format by hand stays, and notes that already have text are unchanged. Pasting into the notes gives plain text; **Edit > Paste with
  Formatting** keeps the formatting.
- **The save text moved into the editor's footer bar**. The window's bottom row is gone. "Saved", "Not saved yet",
  the red "Not saved" sign, the "No backups" link and the short messages of the program (a backup's result, "Saved
  again ...", and the like) show in the empty stretch of the footer bar of the first editor (the left or upper one);
  a message takes the place for its seconds, a message too long is shortened (its tooltip reads it all), and in a very
  narrow editor a small colored mark stands there instead (the text is its tooltip). The status bar row is no more, so
  the window gains that row. Toolbars at the bottom edge stay where they are.
- **A new background shape starts medium gray and not magnetic** (before: pale gray and magnetic). The values you set in Mind
  Map Options stay, except a stored pale gray fill and a stored "Magnetic", which are changed once.
- **Less memory with large projects.** The texts of a session no longer stay laid out until the project closes: a
  document that is not shown, has no change that is not saved and no step to undo is let go a moment after you moved
  on, and read again from its file when you show it again (its text, formatting and the place of the cursor are as
  they were). Showing 500 documents of 1,000 words one after another took about 52 MB more before; now about 2 MB more.
  Search, Combined Text, Compile and the word counts still see every document.
- **The emergency copy is whole, or says it is not.** When texts cannot be saved, the copy of what was not saved now
  counts its files: every message and the notice after an ending by a signal say "n of m files" and name each file that
  is missing with the reason, and an incomplete copy is headed as incomplete (a warning sign), never as done. The copy
  is also made when only the binder or the Objects changed, and it holds the project file as it is in memory and the
  Objects not saved; its README says how to put the project file back. A folder that is there is never used again: a
  second copy in the same second gets a number.
  The project file in the copy is named *.copy, so that the folder can no longer be opened as a project by mistake.
- **Saving tells a drive's error for a folder, and an unreadable journal stops the saves.** When the drive reports an
  error while a folder is synced after a save (not a file system that cannot sync: that is no error, as before), the
  save counts as failed, the journal stays, and the next save or opening finishes it. While an unreadable journal of an
  earlier save could not be moved aside, no save writes a new journal over it: the save waits and its message names the
  file. After a drive error for a folder, the retries no longer report conflicts that are none (a project file or a text
  "changed elsewhere" that was the program's own), and a picture is not written twice.
- **Backups.** The note of a backup that an ending by a signal left undone is removed only when the next opening's
  backup was made (in the folder, or waiting beside it); a backup that fails leaves the note for the next opening. An
  older backup that the clean-up cannot delete is told once with the file and the reason, in a notice that takes no keys
  while you write. **Restore From Backup** says
  "restored", "restored incompletely" (headed so, with the files named) or "not restored", and says when the
  restored project's title could not be saved.
- **Backups that wait are listed, and the old backups can be moved.** **Restore From Backup** now also lists the backups
  of the open project that wait in the program's own work folder (they were made while the backup folder could not be
  reached); they are marked "waiting (not yet in the backup folder)" and are restored like the others. The new command
  **File > Back Up > Move Old Backups Into the Backup Folder** moves the backups that versions 0.70 to 0.90 kept in a
  folder of their own for the project into the backup folder, under their names; it asks first, never overwrites a
  backup of the same name (that one stays where it was and is named in the report), tells what it moved and what it left,
  and removes the old folder when it is empty. The command is on only while the project has such a folder with backups.
- **Temporary files that a crash can leave are removed.** The files Qt writes while it replaces a file (*name.json.AbC123*)
  are removed from a project at the opening, and from a Scrivener project when it is read, when they are ten minutes
  old. A Word export no longer leaves its *.docx.part* file when the file cannot be put in place, the old file is not
  deleted before the new one is in place, and an old *.docx.part* of a cut-off export beside the target goes at the next
  export. The speech add-on removes old *.txt.part* files of a cut-off transcription from its folder. (The list of all
  temporary names is in the developer notes.)
- **Copies that were not checked.** The speech add-on's copy of a model file you choose is checked (a full disk gave a
  part of the file that went on to the model check); the failure is told. When the application menu entry is made and
  the program's icon cannot be copied, the message says so.
- **Saving options and themes to a file never destroys the file that was there.** **Manage > Save Options to File** and
  **Save Theme Options to File** (File > Options) write a temporary file beside the target, check it and only then put
  it in place. When the write fails, the file that was there stays as it was and the message says so (before, a
  failed write could leave no file, or an empty one). A new options file holds only the new options.
- **Web Page Import fetches the pictures of a page from the internet only from public addresses.** A picture that lies
  on this computer or on a private network (also after a redirection, and when a name leads there) is left out, and the
  import's result says how many pictures were left out and why. A page that itself lies on such an address (your own
  computer or network) works as before.
- **Four limits for prepared input.** **Install Update or Add-on** refuses a package of more than 400 MB without
  reading it (as the check of the package already did); a backup archive whose sizes cannot be added up is refused
  by **Restore From Backup**, with nothing made; and the link between {{APP}}'s windows and the writing tools reads a
  request of 64 KiB at most.
- **No crash when a window ends.** A window that was closed while the keyboard moved to another window or panel could
  crash at its very end (found by the system test on Android: the program answered the focus change with a window
  already half deleted). The window now cuts its links to the application's signals before anything of it is deleted.
- **FFmpeg 9.1 in the media add-ons** (before: 9.0.2). Media Playback and Extra Video and Audio Formats 2.1 play the
  same formats, with the newer FFmpeg's safety fixes. The source is taken from FFmpeg's own site and checked by its
  release signature.
- **The other add-ons with libraries** (Import Web Page, Import Word 97, Name Generator, Scratch Pad, Text Statistics,
  Speech Transcription) are rebuilt for the new runtime, with a new last number each. Translation and Proofreading
  is 1.3 (next item).
- **Help > Report a Problem…** opens the project's issue forms in the browser; the manual's troubleshooting section says
  where to report a problem and that a security problem goes privately (`SECURITY.md`). The README has a picture of the
  main window.
- **The download page lists the official add-ons** (Translation and Proofreading so far): name, one line of what it
  does, the systems it is for, whether it is inside the full version, and the note for a model that may be used
  non-commercially only. Each system's card shows that system's newest version.
- **The security watch** (the daily check of the parts the project ships) now also looks at PDFium inside Qt PDF, the
  ggml library inside whisper.cpp and the AppImage's own starter, and says in its report when the repository has had
  no change for 50 days (GitHub stops such a check after 60). For the project's builds: a third ready-made pack, for
  the translator's libraries, and the packs' pages name what is inside, the license and the source.
- **Documents:** the manual and the Quick Start take the label of the version ("beta") from the program (a placeholder, as for its name), so
  they cannot say "alpha" again; `docs/design-decisions.md` gives the reasons behind choices that can look like faults
  (README, SECURITY.md and the manual's introduction link to it).

## Android 0.106.0 rc2

The functions of 0.102.0 to 0.106.2 for Android tablets (Android goes from 0.101.0 rc1 to 0.106.0; a new APK, as always, which
installs over 0.101.0 and keeps the settings). Everything in 0.102.0 rc2 to 0.106.2 rc8 above that a tablet has is in it, and what
Windows 0.106.0 changed in the shared program. What is Android's own, or new in this version:

- **The tablet reads its battery**: on battery the AI functions use their smallest models and the processor alone (the
  energy-saving mode, on by itself, without a warning); plugged in again, they go back to what was set.
- **Read Aloud's small voices on the tablet**: Pocket TTS and Phonon read with the engine package
  `voice-engine-android-arm64.qbpkg`, in place of Kokoro's engine (as on Linux and Windows).
- **Read Aloud with Qwen3-TTS follows the setting of processor cores** (File > Options > General > AI Models) on the tablet too.
- **The tablet's graphics chip**: the AI engine package can use it (Vulkan), but only where the tablet measured it faster than its
  processor for that model, and never in the energy-saving mode.
- **Android 17's memory limit**: the rule that unloads the AI models before memory runs short counts the memory Android 17 gives
  the app, not the whole tablet's.
- **Every sentence of Read Aloud equally loud** (all systems): each sentence is brought to the same loudness while it is read (by
  at most 6 dB), so a voice reads at the same level from one reading to the next.
- **The Handwriting button and the toolbars** (all systems): putting Handwriting on a toolbar in View > Customize Toolbars switches
  the button on; taking it off every toolbar switches it off.
- **Quitting with Live Sync hosting on the tablet no longer waits**: "Keep hosting when the last window is closed" is not offered on
  Android (an app leaves no program behind there; the hosting ends with the app, and a connected device that may host takes over).
  Before, File > Quit waited 20 seconds for a background program that Android does not allow, and then said it had not started.
- **The app ends cleanly**: on Android 16 the app could end with a crash after File > Quit (Android's drawing thread and the
  libraries' own ends), and the next start then reported it.
- **Format > Bibliography/Citations... opens your citation manager's app**: File > Options > General > Citations takes an app of the
  tablet (Choose... lists Android's apps), which the command opens beside Quillbinder (before, the tablet tried to start a
  program, which Android does not allow).
- **The Name Generator has its name lists on the tablet**: the APK now carries the 62 lists (and their license); before, the tool
  opened with no names to choose from.
- **Old Word files (Word 6.0 and 95) say what to do on a tablet**: save them as .docx on a computer and add that file (before, the
  message named a Linux install command). Export formats that need an outside program are no longer offered on a tablet.
- **Audio and video playback names what it uses on a tablet**: File > Options shows one way of playing, built in (FFmpeg for the free
  formats, the tablet's own decoders for H.264, H.265, AAC and the like); Help > About names FFmpeg among the parts of the program.
- **The welcome project's fresh copy** says what happens on a tablet: the copy you changed is kept beside the new one, with the
  date in its name (the text spoke of a desktop's trash). Help has no command to add the program to a desktop's menu on a tablet.
- **Fonts with several designs on the tablet**: a font you install there that keeps several designs under one name (such as the
  optical sizes of Sitka) is listed as one font per design, as on Linux and Windows, so that bold and italic stay within the design
  you chose (before, bold text could come out in another design).
- After a save that failed, the keys go back to your text, not to the notice.
- The texts new in this version are translated into all ten languages; the About text of Windows uses the program's own words
  in every language (it named snapshots and credits differently from the rest of the program in some of them).

For developers: the test tablets run Android 16 (the app's target; Android 14 before), and a short run of the run file's
`apis:` checks the start, the window and the memory on Android 9, 14 and 17; the suites and the system test on the tablets each
have their own results (`android-suites`, `android-st`) and run side by side, and the release needs both clean on the same source
and starts its own signed APK on an emulated tablet before it publishes. The system test drives real programs on the tablet
(second processes of the test app, Android's own keys and pointer), injects file faults there, runs Live Sync between two tablets
and with a Linux computer over the internet, and checks that the window stays clear of Android's bars (A-W01).

## Windows 0.106.0 experimental

The functions of 0.105.0 to 0.106.2 for Windows (Windows goes from 0.104.0 to 0.106.0). Everything in 0.105.0 rc5, 0.106.0 rc6,
0.106.1 rc7 and 0.106.2 rc8 above is in it. What is Windows' own:

- **The same look as on Linux**: the program draws its windows in the same style on every system (Fusion), so the themes, the
  bars and the dark mode look as they do on Linux; Windows' own title bar still follows the theme.
- **The same text font as on Linux**: the program brings Noto Serif (SIL Open Font License) in its folder *fonts* and uses it
  where a project says "automatic". Projects with the automatic font show it after the update: their line breaks and page
  count change once.
- **Characters typed with Ctrl+Alt**: on Windows the left Ctrl and Alt together also act as AltGr. Where the keyboard layout
  types a character with Ctrl+Alt and a key (German: Ctrl+Alt+7, 8, 9, 0 for { [ ] }), the key now types it; before, the
  program's styles and headings took those keys. The commands stay in their menus and on the toolbars. A key that puts an accent
  on the next letter (French Ctrl+Alt+2 for ~) does so as with AltGr.
- **The built-in themes and compile formats in your language**: their names show in the program's language (ten languages);
  projects and settings still find them by their stored name. Names that are names (Shelin's Dark Theme) stay.
- **The folder where the program and its writing tools find each other** is checked on Windows as on Linux: it must be the
  user's own folder (no link to another place) that nobody else can open; otherwise the program closes it to others first.
- **Logging off or shutting down** with the program open leaves no stale entry for the writing tools behind any more (the work was
  saved before, as it is).
- **Backups and junctions.** A junction in a project that points back into the project, or to a folder that is not there, now
  makes the backup "incomplete" and is named in the message, as a symbolic link does on Linux; before, Windows' backup went round
  and round inside such a junction, and one whose folder was gone counted as an empty folder.
- **Deleting never goes through a junction.** A junction (a link to a folder that any Windows user can make) inside a project
  or the data folder was followed when the program deleted a folder: Empty Trash, removing an add-on or model, and the uninstall
  deleted the files the junction pointed to, outside the project. Now the junction itself is removed and the folder it points
  to is left as it is, as with symbolic links on Linux.
- **Co-Op no longer loses a letter when you start typing.** A key typed just after Live Sync gave you a document's lock, before
  the window knew it, waited for an answer that never came and was dropped after 12 seconds (over the internet: the second
  letter a guest typed). A request for a lock that is already yours is now answered at once. (Shared code: Linux and Android
  get this with their next version.)
- **Deep folders save.** A project whose files' paths are longer than 260 characters (a long folder path, a Scrivener project's
  working copy or a shared project's copy in a deep data folder) could not be saved on Windows: "could not be put in place",
  and Live Sync stopped for a shared project. Quillbinder now uses Windows' long paths there, as it already did everywhere else.
- **Playback says the right things on Windows.** Options > Behaviors > Playback names the FFmpeg that "Extra Video and Audio
  Formats" brings, with its version, instead of "the FFmpeg of Qt"; the note under it and Help > About no longer say that The Qt
  Company builds it (the add-on brings the project's own build without GPL or non-free parts since 0.93.0). Without a sound
  output the message points to Windows' sound settings instead of PipeWire and PulseAudio.
- **A full work drive leaves no stray lock file.** When the drive of the backups' work folder was full, a backup failed as it
  should but left an empty lock file there for good; now it leaves nothing.
- **A full disk is called a full disk.** A save that failed on a full drive said "The files could not be written." on Windows;
  now it says "The disk is full.", as on Linux, also in the notice about the word counts.
- **A save waits for a file that is open for a moment.** Windows does not replace a file while another reader has it open (a
  virus scanner looking at a new file, the program itself reading it); the save then stopped with "could not be put in place".
  Now it tries again for up to three seconds.
- **A drive that cannot sync no longer makes saving fail.** Some network and virtual drives answer that they cannot bring a file
  to the disk at once; Quillbinder took that as a failed save on Windows. Now, as on Linux, only a real error (a full disk, an
  I/O error) fails the save.
- **LibreOffice is found where Windows installs it** (Program Files): Compile through LibreOffice (PDF, OpenDocument) and old Word 6.0
  and 95 files now work with an installed LibreOffice; before, it was looked for only on the PATH, where its setup does not put it.
  Without LibreOffice the message points to libreoffice.org instead of a Linux command.
- **Help > Troubleshooting and Development > This Computer** has its own Alt letter (T); it shared C with Crash Reports.
- **Closed in full screen, started in full screen.** With "Start in full screen when the program was closed in full screen"
  (Options > General), the window's own hiding at closing could count on Windows as leaving full screen, and the next start then came up
  in a normal window. Only full screen left while the window is shown counts now, and the window goes into full screen again once it
  shows if Windows dropped it on the way.
- **For the project's builds**: the system test runs every case on Windows (its own Open, Save, folder and print windows
  through UI Automation, injected file faults, permissions, keyboard layouts, two programs over the network and the
  internet), and a Windows release is published only after the full system test passed on the same source (each machine's result
  names its run, so that two runs at once cannot mix their results). The build guide
  (`docs/building.md`) describes the build on Windows.

## Windows 0.104.0 experimental

The functions of 0.102.0 to 0.104.0 for Windows (Windows goes from 0.101.0 to 0.104.0). Everything in 0.102.0 rc2, 0.103.0 rc2,
0.103.1 rc3 and 0.104.0 rc4 above is in it: Read Aloud by hardware, the Save buttons, the new bottom line and bars, the new
Welcome project, Live Sync's places and the official connecting server with its Legal Notice, the PIN, the battery warning and
Energy-Saving Mode, Help > Uninstall. What is Windows' own:

- **Read Aloud's small voices on Windows**: Pocket TTS and Phonon read on the processor alone, with the package
  `voice-engine-windows.qbpkg` (the same engine built twice; processors with AVX2 get the faster one). Kokoro and its package
  are gone, as on Linux since 0.102.0. The AI Engine package follows the program's thread setting for Qwen3-TTS too.
- **A security update for the encryption**: RNP has the fix of CVE-2026-144690 on Windows as well.
- **Help > Uninstall** also takes away the Start menu entry, the desktop shortcut, the file types and the invitation links it
  registered, and the program folder a few seconds after the program has ended; projects, backups and emergency copies in it
  stay, and so does the folder around them.
- **Live Sync over the internet after an update**: the program update now carries the WAN library (`qbwan.dll`); before, an
  updated program could not start sync over the internet until a new setup brought it. An update made earlier takes the one
  in the program folder.
- **The first PDF of a session** no longer stands still for a few seconds on Windows: its one-time preparation (about 2.6 s on
  GitHub's machines) runs in the background while the Compile window is open. Measured on the large test project: the longest
  pause of the first PDF 0.23 s (before 3.0 s).
- **Numbers in the English program**: on a system of another language (a German desktop) the English program writes its
  numbers the English way (44,825 and 1.5), as it does on an English system; units and paper still follow the system. (Shared
  code: Linux and Android get it with their next release.)

For developers: the release's tag, file names and update file follow `APP_VERSION_LABEL_WINDOWS` (1.0.0 needs no change
there); `tools/build-qbvoice.sh windows`; the Windows suites try the suites of 0.102.0 to 0.104.0.

## Android 0.100.0 experimental (2026-12-05)

The functions of 0.99.0 and 0.100.0 for Android tablets (Android goes from 0.95.0 to 0.100.0; a new APK, as always,
which installs over Android 0.95.x and keeps the settings), and a security update. Everything in 0.99.0, 0.100.0 and
0.100.1 above that a tablet has is in it: Read Aloud, Handwriting, the encrypted projects and backups, Live Sync
(protocol 2), the model menus and the download window, the program's parts (Translation Helper and the former official
add-ons are built in). What is Android's own:

- **A security update for Android**: audio and video in the editor use FFmpeg 9.1, built by the project, in place of
  the FFmpeg 9.0.2 that Qt Multimedia for Android brings (its High findings); OpenSSL 3.5.10; on Android 9 and 10 the
  program's own data (the encryption's keys, crash reports, the standard backups) moved from the shared storage, where
  other apps could read it, into the app's private folder (the old folder is copied once).
- **Speech Transcription on the tablet**: Record only, also with the screen off or another app in front (a notification
  shows that Quillbinder records; a tap brings it back); Transcribe with the one model on the tablet's processor. Android
  asks once for the microphone and, on Android 13 and later, for the notification. The recordings are kept in
  Documents/Quillbinder/Transcriptions with the projects.
- **The AI functions run on the tablet's processor**: the engine packages `ai-engine-android-arm64.qbpkg`,
  `kokoro-engine-android-arm64.qbpkg` and `handwriting-engine-android-arm64.qbpkg`; Install the Engine downloads the
  one of this version. How fast they are depends on the tablet (not tried on a real tablet yet).
- **The pen**: its side button and its eraser end reach Handwriting.
- **Crash reports on Android**: a crash or a hang leaves a report, offered at the next start as on Linux.
- **The program's parts come with the app** and are installed at the first start of each new APK; the encryption's
  passphrase can be kept by the Android Keystore.
- A saved web page in windows-1252 or ISO 8859-15 keeps its curved quotes, dashes and euro signs (Qt for Android has no
  converter of its own for them). Transcription Model cannot check a model file of one's own on Android (the check runs
  the model in a second process of the program, which an app cannot start).
- The font names "serif", "sans-serif" and "monospace" (Markdown and EPUB use them) take the tablet's own fonts; "serif"
  showed in a clock typeface before. **View > Small Interface** has the same Alt letter as on the other systems.
- **Play** in File > Options > Read Aloud > Pronunciation without the AI engine no longer ends the app: the window of the
  models that it opens closes with the pronunciation window (on a tablet its closing afterwards gave the focus to a window
  that was going away).

For developers (nothing changes in the program): the engines, the encryption's libraries, FFmpeg, ONNX Runtime and
espeak-ng are ready-made Android packs; the suites run on emulated tablets as one test app (`android-tests.sh`); the
system test has one harness for Linux, Windows and Android (`tests/crashsafe`); the full test on the tablets counts the 50
suites that pass there (3,171 checks) and lists the others with their reasons (30 of them still to be examined); the release's names follow the label in
`CMakeLists.txt` (1.0.0 needs no change there), and it needs a passed test run of the same source and the published update
file.

## Windows 0.100.0 experimental (2026-12-04)

The functions of 0.99.0 and 0.100.0 for Windows (Windows goes from 0.95.0 to 0.100.0), and a security update. Everything
in 0.99.0 and 0.100.0 above is in it: Read Aloud, Handwriting, the encrypted projects and backups, Live Sync, the model
menus and the download window, and the program's parts (Translation Helper and the former official add-ons are built
in). What is Windows' own:

- **A security update for Windows** (`packaging/update-feed/security.json`): besides the fixes of 0.100.0, the libraries
  the program loads while it runs (plugins, engines) come only from its own folders and Windows' system folder, not from
  the working folder or PATH; Live Sync's link between the program and its background service accepts only a program
  of the same Windows user; an update's setup program starts only after the background service has stopped.
- **The engines as Windows packages**: `ai-engine-windows.qbpkg` (Speech Transcription and the Qwen3-TTS voices),
  `kokoro-engine-windows.qbpkg` (the Kokoro voices) and `handwriting-engine-windows.qbpkg`. **Install the Engine**
  downloads the one of this version from the Windows release; the full version brings them along. The AI engine can
  use a graphics card through Vulkan, as on Linux (not tried with a real graphics card yet: the build machines have none).
- **Folders named with any letters**: the program uses UTF-8 as its code page (Windows 10 version 1903 or later; the
  setup program checks it), so a folder named with letters outside the system's code page (Cyrillic on a German
  Windows, for example) works for the engines too.
- The parts of the program are installed at the first start of the version, as on Linux; the spelling dictionaries of
  the nine other languages are the same files as Linux's (`dictionary-<code>.qbpkg`). The encryption's keys are kept by
  Windows' Credential Manager for this computer only. Hunspell 1.7.6 (before: 1.7.5). Live Sync refuses a junction
  on the way to a file as it refuses a symbolic link.
- **Live Sync: a connection between two devices failed now and then** (both ends gave up after 10 seconds): the first
  bytes of the other device could come before the encrypted channel was ready and were lost. They wait now. (Linux has
  not shown it; it takes the same change with its next version.) File > Options > This Computer: the file types' line is one short
  line, the whole text its tool tip.
- **A second start that hands its project to the running program ends at once** (it could stay in the background for a
  minute before), and **a file with very deeply nested parts no longer ends the program**: the program's stack is 8 MB,
  as on Linux (Windows' standard is 1 MB).

For developers (nothing changes in the program): the engines, the encryption's libraries, ONNX Runtime and espeak-ng are
ready-made Windows packs (`windows-packs.yml`, pinned in `packaging/windows/win-packs.txt`); every suite of a function
Windows has is counted on Windows (their Linux-only checks have a Windows form, see `packaging/windows/win-tests.sh`);
the system test runs on Windows (`windows-system-test.yml`, with the real models); a full run posts the commit status
`windows/full`; the signing jobs run in the environment `release`.

## Windows 0.95.0 experimental (2026-11-26)

The functions of 0.95.0 for Windows (a program update for Windows 0.94.x; the libraries stay those of 0.93.0).
Everything in 0.95.0 above is in it: eleven interface languages with their manuals and welcome projects, themes and
user profiles (View > Profiles), "Shelin's Dark Theme" and the profile "Shelin's", the Labels toolbar, File > Options >
Appearance > Standard Colors, File > Options > Keyboard > Use the Set of My Keyboard Layout, cutting targets in red,
highlights drawn as picked, the Bookmarks tab's zoom per part and its sizes kept, 25 backups at first, and Translation
Helper 1.5. What is Windows' own:

- **The spelling dictionaries of the nine new languages are add-ons, as on Linux**: `dictionary-<code>-windows.qbpkg` in the
  release and inside the full version (English and German still come with the program). Install the one you need
  with Help > Add-ons and Updates > Install Update or Add-on, restart, then choose it in File > Options > Editing. The
  update with all add-ons leaves the dictionaries out, so that it does not install nine languages at once.
- **"Default" follows Windows' own light or dark setting**, and the profiles are kept in the portable folder's data
  folder (`data\profiles`), with everything else of the program.

For developers (nothing changes in the program): the suites of 0.95.0 run on Windows (v0950b leaves out the AppImage's
move and its menu entry); the dictionary add-ons' build script ignores the carriage returns of the Windows checkout;
the official add-on entry's Windows block names the source of Translation Helper 1.5.

## Android 0.95.0 experimental (2026-11-26)

The functions of 0.95.0 for Android tablets (a new APK, as always on Android; it installs over Android 0.94.x and keeps
the settings). Everything in 0.95.0 above that a tablet has is in it: eleven interface languages with their manuals
and welcome projects, themes and user profiles (View > Profiles), "Shelin's Dark Theme" and the profile "Shelin's", the
Labels toolbar, File > Options > Appearance > Standard Colors, File > Options > Keyboard > Use the Set of My Keyboard
Layout, cutting targets in red, highlights drawn as picked, the Bookmarks tab's zoom per part and its sizes kept, 25
backups at first, and Translation Helper 1.5. What is Android's own:

- **The tablet's own texts in every language**: the window "Where Your Work Is Kept", the messages when a file or
  folder cannot be opened, and Help > About were in English or German only; they now follow the interface language.
- **The spelling dictionaries of the nine new languages are add-ons, as on Linux and Windows**:
  `dictionary-<code>-android.qbpkg` in the release (English and German still come with the app). Install the one you
  need with Help > Add-ons and Updates > Install Update or Add-on, restart, then choose it in File > Options > Editing.
- **"Default" follows Android's own light or dark setting**, and a profile's sizes are fitted to the tablet's screen
  when it is applied.

For developers (nothing changes in the program): the preview tests check the Profiles and Labels toolbars at the
tablet widths, the built-in profile's columns on a 1280 px tablet and a dictionary add-on installed on a tablet; the
start check waits for the program's line "menu open" and chooses a File menu row by the name the program logs for it, and on the
Android 14 tablet tries a virtual mouse and keyboard (Ctrl + wheel over the text, Alt + F); the official add-on entry's
Android block names the source of Translation Helper 1.5.

## Android 0.94.0 experimental (2026-11-26)

The functions of 0.94.0 for Android tablets (a new APK, as always on Android; it installs over Android 0.93.x and keeps
the settings). Everything in 0.94.0 above that a tablet has is in it: Help > Find Command, the menus with one place per
topic (Help > Add-ons and Updates, View > Layout, View > Themes and its one theme button, Format > Font), the message
line under the binder (Back Up Now says there where the backup went; the window with OK that, left open, took the
keys and touches is gone), Documents > Group, the writing progress in the footer, and Translation and Proofreading 1.4,
which frees its model after 15 minutes without use. What is Android's own:

- **A new window comes up in the middle of the screen and gets the keys**: Enter and Esc reach it (they went to the
  main window), and with a keyboard attached it no longer stands at the top left under the menu bar.
- **A long menu of the menu bar scrolls on a small screen**: the View menu, longer in 0.94.0, fits a screen of 960 x
  540 but not the room below its title; it was cut there and its last entries could not be reached. It now scrolls,
  as the menus taller than the screen do.
- **The shortcuts that follow the keyboard layout** take the language of the tablet's input method at the first start
  (German: the set without AltGr). Help has no "Add to Application Menu" on a tablet.

For developers (nothing changes in the program): the start check follows the menus of 0.94.0 (File no longer has
Install Update or Add-on; Back Up Now's message line needs no closing), takes a picture after Esc in each window it
opens, measures whether an open menu stands still, and lists the layout the input method reports, which window each
new window and each Enter and Esc reached, and the emulator's input devices with its uinput tool; the preview test
switches the Themes toolbar on before it checks how the toolbars fit (it is off at first since 0.94.0); the official
add-on entry's Android block names the 1.4 source. The download page has, per system, the full version, the program
alone and the program update, and links to a page of its own (`addons/`) with every add-on on its own, the audio and
video add-ons, the Windows zip files and the official add-ons.

## Windows 0.94.0 experimental (2026-11-25)

The functions of 0.94.0 for Windows (a program update for Windows 0.93.x; the libraries stay those of 0.93.0).
Everything in 0.94.0 above is in it: Help > Find Command, the menus with one place per topic (Help > Add-ons and
Updates, View > Layout, View > Themes and its one theme button, Format > Font), the message line under the binder, the
manual's section of the current view with F1, Documents > Group, the writing progress in the footer, Translation and
Proofreading 1.4, Speech Transcription 1.9, and the inspector that always shows the document chosen in the binder (its
check had failed on Windows only). What is Windows' own:

- **The first-start page has no part about the application menu**: Windows has none of the Linux desktop's, and
  Help shows no "Add to Application Menu" there; the setup program and the portable program's guide make the Start
  menu entry, as before. Its first line names **Help > Troubleshooting and Development > This Computer** (it named
  the place of 0.93.x).
- **The shortcuts that follow the keyboard layout** read Windows' own layout at the first start (German: the set
  without Ctrl+Alt, which is AltGr on a German keyboard).

For developers (nothing changes in the program): the suites of 0.94.0 run on Windows (v0940b leaves out the AppImage's
move and the Linux application menu) and v017 counts again; on Qt's offscreen platform, where the Windows build's
program checks start the program on a screen 800 px wide, the first window does not open maximized (showing it
maximized there ended the program inside Qt's toolbar layout); the official add-on entry's Windows block names the 1.4
source and fetches the models of models-3 for its tests, as the Linux block does; the download page names Help >
Add-ons and Updates > Install Update or Add-on.

## Windows 0.93.1 experimental (2026-11-25)

Fixes and small changes of Windows 0.93.0 (a program update for it; the libraries stay those of 0.93.0). Everything in
0.93.1 above is in it: fonts named by their kind, search and the counts keeping less in memory, the new lines of
Help > System Information, and Qt PDF named with its own source in Help > Third-Party Licenses. What is Windows' own:

- **The list of the Windows files' third-party sources names Qt PDF** (`THIRD-PARTY-SOURCES-windows.txt`), with its
  source `qtwebengine-everywhere-src-6.140.0.tar.xz` in the release "Third-party source code", as Help > Third-Party
  Licenses now does. The parts Qt carries inside itself were already listed in the versions of Qt 6.12.1 on Windows.

For developers (nothing changes in the program): the description of the script that builds FFmpeg for "Extra Video and
Audio Formats" says how MSVC's environment reaches MSYS2 (the same FFmpeg 9.1 and configuration; its pack was built
anew); the official add-on workflow for Windows lets Git take long paths, which the add-on's folder in this repository
needs, and the entry's Windows block names a commit of its own (one of the add-on's own checks now waits for the
other translations it asks for in the background, which GitHub's Windows machine gave late); the Windows build's early pick of its own version line is checked (a build with another Linux line names the
Windows line); the generic font names are checked on Windows too.

## Android 0.93.2 experimental (2026-11-25)

Fixes of Android 0.93.1 (a new APK, as always on Android). Everything in 0.93.1 above is in it: fonts named by their
kind (on a tablet the style Code Span now reaches Word, e-book and PDF files in a fixed-width font), search and the
counts keeping less in memory, the new lines of Help > System Information, and Qt PDF named with its own source in
Help > Third-Party Licenses. What is Android's own:

- **No on-screen keyboard while a keyboard is attached**: Qt's text fields asked for the on-screen keyboard after every
  key typed and every click, so with a keyboard attached to the tablet it kept coming up while you typed. The program
  now asks for it only while Android reports no physical keyboard in use (a keyboard folded away counts as none).
  Help > System Information names the keyboard Android reports and Android's own setting for the on-screen keyboard
  while a physical keyboard is in use.
- **Built with the Android NDK that Qt 6.12 is built with** (r30 instead of r27c); the C++ runtime inside the APK is
  r30's. The app still runs from Android 9 on.
- **A picture or figure cut and pasted inside the program comes back with it.** After a cut the program's own copy
  (with the picture) was replaced by an empty one, so the paste took Android's clipboard, which keeps only text and
  HTML, and the figure was gone.
- **File > Show Project in File Manager on Android 9**: the Files app of Android 9 could not open a folder's address
  and closed itself; before Android 10 it now opens at the top of the tablet's shared storage.
- **Help > Third-Party Licenses** names Qt PDF 6.140.0 as a part of its own with its source (the Qt Project's archive
  of Qt WebEngine and Qt PDF) and the C++ runtime of NDK r30; `THIRD-PARTY-SOURCES-android.txt` names Qt PDF's source.

For developers (nothing changes in the program): the Android system test app starts again (its Qt Test library needs
NDK r30's C++ runtime); a system test run without cases fails, and lines of the emulated graphics driver are no longer
read as cases; its checks of a Word file's fixed-width font and of an e-book's tables work on a tablet, it answers the format question
of File > Save As, translates in the direction of the model it gives, leaves out Help > Report a Problem (Android's
browser puts the app away) and keeps the program's own log lines of each case; a paste on Android writes to the log
what the clipboard gave and whether the program's own copy was used. The start check runs a
second tablet with Android 9 and no keyboard attached in the last run before a merge, checks that the on-screen
keyboard stays down while a keyboard is attached, closes the text's popup before its File menu steps and reaches the
File menu's last command with the keys. The translator's Android libraries are built with NDK r30 too (the official
entry's Android block names the add-on's commit with that note).

## Android 0.93.1 experimental (2026-11-24)

A fix of Android 0.93.0 alone; everything of Android 0.93.0 below is in it.

- **Translation and Proofreading works again on the tablet.** The package of it inside the APK of 0.93.0 (and the one
  published beside it) still named the libraries of Android 0.92.0 (Qt 6.12.0), so Quillbinder 0.93.0 refused to
  install it, at the first start and from File > Install Update or Add-on. Its package now names the app's own, and
  the build checks that the two are the same.

## Android 0.93.0 experimental (2026-11-24)

Quillbinder for Android tablets at the level of Linux 0.93.0. Everything in 0.93.0 above is in it: the panes placed by
the window's shape (also when you turn the tablet), File > Save As, the mind map's overview, the translator for single
words and both directions, and the fixes around saving and backups. What is Android's own:

- **Qt 6.12.1 for Android**, with the safety fixes of its built-in HarfBuzz and PCRE2 (and newer libpng, libjpeg-turbo
  and FreeType). This is a security update; it comes, as always on Android, as a new APK.
- **New windows and the keys with the mouse now work through Qt itself.** Qt 6.12.1 repairs both faults Android
  0.92.0 worked around: a window that opened while the on-screen keyboard was busy could end the program, and mouse
  clicks and wheel turns came without the keys held down. Quillbinder's own workarounds are gone. On an emulated
  tablet, windows opened from the File menu with the keyboard up and the app put away right after typing ended
  nothing, and Ctrl + click, Shift + click and Ctrl + wheel work as before.
- **The mind map's overview by finger.** A tap in the overview moves the view there, a finger drags the rectangle of
  the part shown, and the grip in its corner changes its size. Before, a finger on the overview scrolled the board
  under it, the other way.
- **File > Save As asks for the format first** (Scrivener 3 or Quillbinder), then opens the file window.
- **Newer add-ons without libraries are offered on the tablet too.** The extra themes, the templates and the formats
  come with the Linux release; the check for updates now names them for Android as well.
- Translation and Proofreading 1.3 comes with the app, as on Linux and Windows.
- The tests: the preview test checks the overview by finger in an upright tablet's window and in a phone-sized one,
  the unloading of documents in a project of 300 documents (a word the on-screen keyboard is still composing is
  kept), and the update file's Android block; the start check on the emulated tablet also opens File > Save As with
  the keyboard up.

## Windows 0.93.0 experimental (2026-11-24)

Quillbinder for Windows 11 at the level of Linux 0.93.0. Everything above is in it. What is Windows' own:

- Qt 6.12.1 for Windows, with the safety fixes of its built-in zlib, HarfBuzz and PCRE2, and zlib 1.4 inside
  `quillbinder.exe` (1.3.2 before). This is a security update. Because the program's libraries changed, a
  Quillbinder 0.92.0 for Windows gets the new setup program from its check for updates, not the program update.
- **Extra Video and Audio Formats** carries FFmpeg 9.1 with its safety fixes. Qt 6.12.1 for Windows still brings
  FFmpeg 9.0.2, so the project now builds FFmpeg itself, with the same configuration Qt uses.
- Mind maps: background shapes keep their size when a board is opened. In 0.92.0 a shape drawn elsewhere showed as
  a tiny circle at its corner, and a board saved on Windows kept the shrunk sizes. A board saved with 0.92.0 on
  Windows keeps those sizes; draw such shapes again where needed.
- Installing an add-on or a program update tries again for a few seconds when Windows still holds a file of the
  installed version (a virus scanner reading it, for example), as it already did for the new version.
- Translation and Proofreading 1.3, as on Linux.

## 0.92.0 beta (2026-11-20)

A new AppImage and a program update for Linux, and the first version from the project's one repository,
`Shelin-boop/Quillbinder_Collection`. Three new functions, an add-on that moved in, and four groups of fixes. The add-ons of 0.80.0 and later
fit it, and 0.80.0 and later can take the program update (the check for updates needs the new AppImage once, for
its secure connection).

- **A fixed mind map**. One document or folder of a project can be fixed: the inspector's Mind Map tab then keeps
  showing that item's mind map, whatever is selected. A pin on the binder's rows (on the fixed row, and on the row
  under the mouse) fixes and releases, and so do the pin button of the tab and two commands in **Navigate > Inspect**.
  While an item is fixed, a slim bar at the binder's bottom names it and has **Release**. Kept with the project,
  released when the item goes into the Trash.
- **A padlock on what another device works on**. Each device notes beside the project's lock which documents it has
  open or has changed; a second device that opens the project shows a padlock on those rows and on the folders
  around them, with the device's name in the tool tip. A hint: nothing is blocked. The note is written only when it
  changes and goes when the project is closed.
- **Check for updates**. **Help > Check for Updates at Startup** (on at first, after a note at the first start) and
  **Help > Check for Updates Now**. At most once a day the program fetches one small signed file from the project's
  page, sends nothing about you, and compares on its own. A window offers a newer program version or add-on:
  **Download and Install**, **Ignore This Version**, **Delay** (1 day, 1 week, 2 weeks, 4 weeks, then one last
  reminder). A security update is marked as recommended, cannot be ignored and keeps reminding. A version that needs
  a new AppImage is put in the place of the AppImage you started, wherever it is, and the one before is kept beside
  it. It is the only thing for which Quillbinder contacts the internet on its own; switched off, it contacts nothing.
- **Translation and Proofreading is one of Quillbinder's own add-ons now**. Version 1.2 comes inside the full
  version, its source is in Quillbinder's repository, and it downloads its language models from there (before: an
  official add-on with a repository of its own). English text is checked, German text is translated into English,
  on your own computer. Nothing else changed since 1.1; models you already have stay. Quillbinder itself still has
  no AI functions: the add-on can be switched off or removed.
- **No more false "Other Versions Kept" in a synced folder**. Some sync programs set a file's time again a few
  seconds after Quillbinder wrote it. That alone counted as a change from elsewhere, so the notice came at every save
  and left a copy and a snapshot each time. Now the content decides: the same bytes are no other version, nothing is
  kept, told or written, and a project file that already holds what a save would write is left alone. A real change
  elsewhere is kept and told as before. The notice has a button **Don't Show Again Until Quillbinder Is Closed**.
- **Backups carry the project's ID**. A backup is now named *Title #K7T2M bak 2026-11-20 15-40-00.zip*. Two projects
  with the same title keep their own backups and their own number kept; before, each could push the other's older
  backups out. The ID is the same on every computer the project is opened on. Backups of earlier versions (no ID in
  the name) are no longer deleted by the clean-up and are still offered by **Restore From Backup**: delete them
  yourself when you no longer need them.
- **A copy that fails is told**. At **File > Import > Scrivener Project**, at **File > Import > Files** and when a
  Scrivener project is read again after a change elsewhere, a file that could not be copied was left out without a
  word. Now the report names it, a file import leaves no empty item, and a re-read that cannot carry a file over
  stops and leaves everything as it was. An import whose final save fails is told as failed.
- **Failures that were told too quietly**. The reason of a failed save ("The disk is full.") no longer depends on
  the system wording its errors in English. A manual save whose backup cannot be made shows a notice, not only the
  status bar. A choice in the Add-on Manager, or an install, that could not be written is reported as failed; and
  when a failed install cannot put the earlier version back, the message says where it is.

## Android 0.92.0 experimental (2026-11-20)

Quillbinder for Android tablets at the level of Linux 0.92.0, and the first Android version released from the
project's one repository. Everything in 0.92.0 above is in it. What is Android's own, most of it for a tablet with an
external keyboard and mouse:

- **Ctrl and Shift work with the mouse.** Ctrl + mouse wheel zooms every part, and Ctrl + click or Shift + click
  chooses several documents in the binder. Qt 6.12.0 for Android hands mouse clicks and wheel turns to the program
  without the keys held down; Quillbinder now remembers them from the keyboard (until a Qt version with the repair
  is used).
- **Every window can be closed.** About is a window whose text scrolls above its buttons (before, its buttons could
  lie below the screen). The manual, the Quick Start Guide, the Developer Guide and the Objects window have a Close
  button. A dialog that is taller or wider than the screen (or than the room the on-screen keyboard leaves) scrolls,
  its buttons stay in view.
- **Back closes the menu, the tip or the window in front** instead of putting the app away. With nothing open in
  front of the main window, Back does what Android does.
- **The line between two panes is easier to find and to move.** It is wider and shows a grip, and a mouse pressed a
  few pixels beside it takes it along. On a tablet held upright the binder can be made wider or narrower: only the
  page a pane shows counts for its least width, so the binder, the text and the inspector fit side by side.
- **Menus stay below the menu bar.** A menu that is longer than the room below the bar scrolls there, instead of
  wrapping into columns or covering the other menus.
- **The fixed mind map and the shown lock by touch.** The pin shows on the selected binder row (a tablet has no
  place "under the mouse"); a click on it fixes the mind map, and the row's menu has Fix and Release too. A tap on a
  row's padlock shows who works on it and since when.
- **Translation and Proofreading 1.2 comes with the app**, built from the same source as on Linux and Windows and
  installed at the first start of the version; its models are downloaded only when you choose one. The release also
  carries its package on its own. Before, it was the official add-on 1.1 from a repository of its own.
- **Help > Check for Updates knows Android.** A new version is always a new APK: Quillbinder tells you when there is
  one and opens its download in the browser (Quillbinder asks for no right to install apps); newer add-ons are
  installed inside Quillbinder, as on Linux.
- The tests: a preview test on the desktop opens every menu and every window a command opens at nine tablet sizes
  (upright, and with the on-screen keyboard up) and checks that each fits, shows its buttons, and closes with a
  button and with Back; it also checks the keys with the mouse, the line between panes, the pin and the padlock.

## Windows 0.92.0 experimental (2026-11-20)

Quillbinder for Windows 11 at the level of Linux 0.92.0, and the first Windows version released from the project's
one repository. Everything above is in it. What is Windows' own:

- Translation and Proofreading 1.2 comes inside the full version (setup program and zip) and as a package of its
  own, built from the same source as on Linux. Before, it was an official add-on from a repository of its own.
- The check for updates knows Windows' files. The usual update is installed inside Quillbinder, as on Linux. A
  version that needs the whole program anew (new libraries) is downloaded as its setup program into Quillbinder's
  own folder, checked against the project's signed list, and started when you choose **Close and Update Now**:
  Quillbinder closes, the setup program unpacks the new version into the folder you use, without its pages, and
  starts it. Your settings, add-ons and everything else in `data` stay. Where Windows blocks the setup program
  (it carries no code-signing certificate), Quillbinder says so and names the file.
- The Windows release now also carries the program update alone and every add-on as a package of its own (their
  names end with `-windows`), which is what the check for updates offers.
- A setup program can be run as an update (`/QBUPDATE=1`): it waits until the Quillbinder in the folder has ended.
- Installing a program update no longer fails with "Cannot create ...\data\core\<version>" when Windows still
  holds a file of the new version for a moment (the new version is started once before it is put in place, and a
  virus scanner may be reading it): Quillbinder tries for up to five seconds before it gives up.

## 0.91.3 beta (2026-11-15)

A new AppImage and a program update for Linux. It prepares the list of official add-ons, which other authors can
also write: their add-ons are signed with a key of their own that the project vouches for. The add-ons of 0.80.0 and
later fit it, and 0.80.0 and later can take the program update.

- **Official add-ons can carry a key of their own**. Besides the project's own key, which signs the program and its
  updates, there can now be keys for official add-ons. Such a key is trusted when the package carries a certificate
  in which the project's own key vouches for it, for add-ons only. The install window then names the key, for
  example: *Signed with the add-on key "Quillbinder official add-ons", which the Quillbinder project vouches for*.
  From this version on, the project's own add-ons are signed with that key, and the translation and proofreading
  add-on will be the first official add-on of another author.
- **A program update still needs the project's own key**. An add-on key can never stand in for it: a program update
  signed with an add-on key is refused like an unsigned one, and an installed one is not started.
- **Everything you installed stays as it is**. Add-ons signed with the project's own key, as all of them were up to
  now, stay trusted, and an add-on without a signature can still be installed after the warning. Versions up to
  0.91.2 do not know add-on keys: they treat an add-on signed with one as unsigned and warn before installing it, so
  install the program update to 0.91.3 first (it is still signed with the project's own key), then the add-ons.
- **The release checks every signature by the program's rule**. Before the packages of a release are handed on,
  each signature is checked against the public key the program carries, the same way the program checks it.
- **A workflow for official add-ons**. It builds an add-on of another author from the reviewed commit, runs the
  add-on's own checks, installs it into the newest AppImage, and only on request signs it with the add-on key and
  publishes it on a release of its own, with its sources and the note on data for non-commercial use only
  (`docs/official-addons.md`).

## 0.91.2 beta (2026-11-15)

A new AppImage for Linux with internal changes only: the program works as 0.91.1 did. The add-ons of 0.80.0 and later
fit it, and 0.80.0 and later can take the program update.

- **Nothing new in the program, a faster way to build it**. The parts that do not change between versions (the
  audio and video libraries, the speech recognition) are no longer built again for every version, and the compiled
  files of one build are kept for the next. The files you download are made from the same sources as before.
- **The download page shows each system's newest version**. Linux, Windows and Android now count their own fixes,
  so the newest Windows version can have another last number than the newest Linux version: the page keeps the
  Windows download of 0.91.1 next to Linux 0.91.2 instead of saying that it comes later.
- **The manual calls the Windows version published**. Its part about Windows said that the Windows version was in
  preparation and not published yet; it is experimental and published since 0.91.1.

## 0.91.1 beta (2026-11-13)

A program update for Linux after the writer's first hours with the toolbars of 0.91.0: they could not change their
order, a toolbar could not go from one row into the other, and a row could get stuck.

- **Toolbars can be put in any order and into either row**. Drag a toolbar by its grip onto another toolbar or into
  another row: a line in the highlight color shows where it will stand, and it goes there when you release the mouse
  button. A main toolbar can stand in the format row and a format toolbar in the first row. Dropped just under the
  toolbar rows, a toolbar gets a row of its own; dropped on the bottom edge of the window, it stands there. Esc leaves
  everything as it was. In 0.91.0 the order could not be changed, and on KDE with Wayland a toolbar could not leave
  its row: the program now moves the toolbars itself instead of leaving that to the desktop.
- **A toolbar row no longer gets stuck**. With a toolbar pulled to the far right of its row, the toolbars before it
  could not be moved anymore. A toolbar dragged along its row now takes the free space after it first and pushes the
  toolbars after it only when it reaches them, as far as they can stand together at the row's end.
- **Free space stays with the toolbar it stands in front of**. The space you leave in front of a toolbar is kept when
  other toolbars change their places or are switched off. In a window too narrow for it the space shrinks before a
  toolbar loses buttons, and it is back when the window is wide again. The rows, the order and the spaces of 0.91.0
  are taken over.

## 0.91.0 beta (2026-11-13)

A new AppImage for Linux with three requests of the writer: all backups straight in the backup folder, toolbars that
can be moved and switched off one by one, and theme buttons that switch the look with one click.

- **All backups are straight in the backup folder again**. The automatic backups of every project go into the folder
  chosen under File > Options > Backup itself, named *<title> bak <date time>.zip* as always; versions 0.70 to 0.90
  put them into a folder per project inside it. A project's backups are the files with its title, and only they count
  toward the number to keep. Two projects with the same title share their backups (give a copy a title of its own);
  after a title change the backups made under the old title stay until you delete them. An older backup with the
  project's title that lies in the backup folder counts again. The folders per project of 0.70 to 0.90 are left as
  they are, and Restore From Backup still lists their backups. Show Backup Folder opens the backup folder.
- **Eight toolbars that can be moved**. The two toolbars became seven: Main, Themes, Search and Tools in the first
  row; Style and Font, Character and Alignment, Paragraph and Insert in the second, followed by the icon bar. Each has
  a grip at its front (two columns of dots): drag it sideways to put the bar further right or left in its row, and the
  bars after it make room; drag it up or down to put the bar into another row or at the bottom edge of the window. The
  program remembers the places and the spaces between the bars.
- **A switch for every toolbar**. View > Toolbars, and a right-click on a toolbar, switch each bar on and off. Show
  Toolbar and Show Format Bar switch a whole row as before. Reset Toolbar Places puts every bar back.
- **Customize Toolbars works with every toolbar**. Buttons can be added to each of the seven bars; a control such as
  the quick search field moves from one bar to another. A toolbar arranged in an earlier version is split over the new
  bars, and what was taken off it stays off.
- **Theme buttons that switch: Bright, Dark, U1 and U2**. Bright and Dark show a bright and a dark theme with one
  click; a right-click chooses which theme each of them shows. U1 and U2 keep two looks of your own (the themes User_1
  and User_2): a click on an empty button saves the look you see, a click on a filled one brings it back, a right-click
  saves the current look there. The button "Both" is gone, and the list shows every theme.
- **A look of your own is not lost by a click on a theme button**. A button shows its theme as it is. Colors and fonts
  of your own on top of the theme shown before are saved first: into an empty U button without a question, otherwise
  the program asks whether to save them in U1 or U2 or to switch without saving.

## 0.90.4 beta (2026-11-13)

The first version built for Linux and Windows from one source. For Linux it is a program update for 0.90.3 (File >
Install Update or Add-on; it fits 0.80.0 and later) that changes nothing in the writing work. For Windows 11 it is an
experimental build, not published yet, with what Linux 0.90.3 has.

- **One source for Linux and Windows**. On Linux this update changes nothing in the writing work. It carries the
  number of the first Windows build made from the same source.
- **Windows: what Linux 0.90.3 has**. The Scrivener format in full (0.81.2 to 0.90.0), the usability changes of
  0.90.1, the theme list of 0.90.2 and the backups of 0.90.3, which are packed outside the backup folder and arrive
  there as one finished file. Only Speech Transcription on the graphics card is missing on Windows (it uses the
  processor there).
- **Windows: a setup program**. It asks for a folder and unpacks Quillbinder into it. It needs no admin rights and
  changes nothing else: no entry under Apps, nothing in the registry, no Start menu entry (the guide at the first start
  offers those). The zip files hold the same folders.
- **Windows: AltGr types its character**. Windows reports the AltGr key as Ctrl+Alt, so on a German keyboard AltGr+7,
  8, 9, 0 and < would have run commands instead of typing `{ [ ] }` and `|`. The commands keep their keys (left Ctrl
  and left Alt).
- **Windows: nothing outside the program folder**. A saved web page is unpacked for viewing, and copied for the
  browser, in a temporary folder that is removed when the program closes. Linux keeps the copy in Downloads, for
  browsers that run in a sandbox.
- **Windows: saved web pages in older character sets**. A page saved as windows-1252 or in a similar character set
  keeps its curved quotes, dashes and the euro sign.
- **Also**. File > Options offers Windows' program folder for the bibliography program; a Windows build without test
  switches refuses an unsigned program update, as Linux does; the download page and the release text know the setup
  programs.

## 0.90.3 beta (2026-11-13)

A program update for 0.90.2 (File > Install Update or Add-on; it fits 0.80.0 and later). Backups and sync programs:
found when a sync program filled a backup folder with copies of one backup after its upload was refused.

- **Copies of a backup no longer count as backups**. The clean-up counts and deletes only files named as the program
  names its backups. Copies that a sync program or you put into a project's backup folder ("...-MyComputer-safeBackup-0001.zip",
  "... (conflicted copy).zip", "... - Copy.zip") are left alone; before, they counted as backups of their date, and
  six of them would have pushed every real older backup out of a folder that keeps five. Restore From Backup still
  lists them.
- **A backup is put together outside the backup folder**. It is packed and checked in the program's own folder
  (`~/.local/share/Quillbinder/backup-work`) and only the finished file goes into the backup folder, in one step and
  under its final name (moved on one drive, copied and compared on two). A sync program that watches the backup folder
  sees one finished file arrive, and no ".zip.part" file any more.
- **A backup folder that is out of reach loses no backup**. When the folder cannot be made or written (a drive that
  is not plugged in, no room), the backup is made all the same, waits in the program's folder, a message names both
  folders, and the next backup puts it in place. A copy that was cut off is replaced by the whole backup.

## 0.90.2 beta (2026-11-13)

A program update for 0.90.1 (File > Install Update or Add-on; it fits 0.80.0 and later). The writer's list from testing
0.90.1.

- **A theme list in the main toolbar**. In the middle of the main toolbar, Bright, Dark and Both narrow the list of
  themes beside them; a theme chosen there is used as with Window > Themes (the open project and new projects). The
  choice of Bright, Dark or Both is kept; a main toolbar arranged by hand gets the list once, after Redo. On a crowded
  toolbar (a narrow window, large icons with text) the list gives way to the quick search and comes back with room.
- **A color of its own for Show Invisibles**. File > Options > Appearance > Textual Marks (and right-click >
  Appearance on the text) sets the color of the dots, arrows and pilcrows; it belongs to the project's look. Without
  one they look as before (the text faded into the paper).
- **No lone "Page View" entry in Appearance**. Its one color, the desk around the pages, is now in Main Editor as
  "Around the pages (only in page view)"; it had seemed to do nothing, since it only shows in page view.
- **No P and A circles in File > Options**. Where an option is kept stays in its tool tip; the circles drew too much
  attention, and the room they took pushed the color buttons of the Mind Map page to the far right.
- **A rare crash when a dialog closed** (from 0.90.1). Giving the keyboard back after a dialog read a window or field
  that had been deleted while the dialog was open; it is now guarded. Found by the regression run (the ui suite crashed
  in about one run of three).
- **The download page lists more**. Under the full version of each system: the program alone (the small AppImage),
  the program update and the audio and video add-ons.

## 0.90.1 beta (2026-11-13)

A program update for 0.90.0 (File > Install Update or Add-on; it fits 0.80.0 and later). Memory during long writing
sessions, and the findings of the usability review of 0.90.0 the writer chose (UR-01, 02, 05, 07, 08, 10, 12, 13, 14,
16, 18, 19).

- **Menus that grew at every opening**. Navigate > Go To and Open Quick Reference (the binder as nested menus),
  Documents > Change Icon, Format > Style (Edit Style, Delete Style), the mind map's menus and the script settings' menu
  are filled anew each time they open; the old submenus stayed in memory with all their entries. In the system test's
  writing day the program held 296 MB after 10 minutes, about 70 % of it these menus; now 83 MB (measured with
  heaptrack). With a large project each opening of Go To kept a copy of the whole binder.
- Measured, not changed: left open with a project, the program's memory stays the same (30 minutes, 110 MB); no memory
  is lost in the sense of a leak (under 0.4 MB at the end of the writing day). What remains is the texts shown in a
  session and their layout, which stay in memory until the project closes (documents are not unloaded yet).
- **Where an option is kept** (UR-10, UR-03). In File > Options a small circle stands before every option: green "P",
  kept in the open project; blue "A", kept by the program for all projects. Its tool tip says whether that place is
  fixed (the language, the backup folder ...) or depends on "Settings for" (and, for colors, fonts and widths of the
  look, on "Show and change the look of").
- **Dialogs on small screens** (UR-02). No window of the program is larger than the screen without the desktop's
  panels: Options scroll, Compile and the license list get smaller; OK, Cancel and Apply stay in view (before, a
  1366 x 768 laptop could hide them below the edge).
- **The keyboard comes back** (UR-01). When a dialog closes and no window of the program has the keyboard (seen on a
  desktop without a window manager; KDE usually gives it back itself), the window the dialog came from gets it again,
  in the control that had it: words typed after closing Options with Esc reach the text.
- **Undo and Redo name their step** (UR-12): "Undo Typing", "Undo Paste", "Undo Bold", "Redo Delete" (the step names
  of every menu command, of typing, deleting and pasting). They act in the field that has the keyboard and are off
  elsewhere, so after Empty Trash an enabled Undo no longer suggests it could bring the documents back. The arrow beside
  the toolbar's Undo and Redo lists the steps; choosing one takes back that step and every later one. Each Format
  command is one step now (Bold made two, so Undo had to be pressed twice).
- **Shortcuts** (UR-07): Navigate > Inspect > Go to Synopsis (Ctrl+Alt+Y) and Go to Document Notes (Ctrl+Alt+N) put
  the keyboard there; Back Up Now is Ctrl+Shift+B; Ctrl+Alt+4 to 9 apply the next six styles of the style list (after
  No Style and Heading 1 to 3, which keep Ctrl+Alt+0 to 3). [Not checked: whether a desktop takes one of these for
  itself; File > Options > Keyboard changes them.]
- **Right-click on the binder's empty space** (UR-14) offers only New Text, New Folder, New From Template and
  Appearance (before: every command of the selected document, such as Move to Trash and Merge).
- **Close buttons** (UR-16) in Find by Formatting and in Print Preview (Qt's preview had none).
- **Project Statistics** (UR-08) shows the busy pointer while it counts (2.7 s on the system test's large project).
- **The question before a link to a file opens** (UR-05, self-descriptiveness as ISO 9241-110 asks) names the kind of
  file ("plain text document (.txt)"), the whole name and the folder. A long name wraps anywhere, so its ending can be
  read, and a file that is not there is said to be missing.
- **Large numbers** (UR-18): always with a separator between the thousands, as the system writes numbers (44,825 in
  English, 44.825 on a German desktop or in the German program); before, a system set to plain "C" (such as the test
  machines) wrote 44825. File > Options > General > Startup, "Group the digits of large numbers", switches it off.
  Units, paper sizes and the decimal mark follow the system as before.
- **Hint texts readable** (UR-13): the grey text in empty fields (the synopsis' "Synopsis: a short summary ...", Quick
  search) has a contrast of 4.5:1 or more, in light and dark looks (before about 3:1).
- **Compile window** (UR-19): the Formats column is at least as wide as its longest name at any scale (at scale 2
  "Default (Editor Formatting)" touched the edge); the widths of the three columns set by hand are kept; the arrow of
  "All categories" no longer covers its text.
- The German texts of all of this.

## 0.90.0 beta (2026-11-12)

A new AppImage on the runtime of 0.80.0 (`u2404-qt6.12-r1`, the same libraries: the add-ons of 0.80.0 fit, and 0.80.0
and later take the program update). The Linux version that completes the work on Scrivener compatibility: everything
found in two projects of Scrivener 3 for Windows is read, shown where Quillbinder has it, and written back in
Scrivener's own form.

- **Texts written back as Scrivener wrote them**. Checked with every text of two real projects written anew and
  measured by a reader of the checks' own: the same characters, bold and italic, colors, fonts, sizes, indents, tab
  stops, lists, pictures and links. Before, a text changed in Quillbinder lost in Scrivener: right indents below zero
  (lines that run past the page for a tab stop out there), the link of a picture linked to a file, the underlining of
  links to web addresses, and the list table of bullet and numbered lists (numbered lists became bullets); and it gained
  bold and italic switches on fonts that are named by their bold or italic face (as Scrivener for Windows names fonts).
  The place of a picture whose data is missing stays in the text.
- **Comments and footnotes keep what Scrivener keeps with them**: their IDs, whether the box is folded, the comment's
  color and the formatting inside an unchanged note.
- **Bookmarks**: the bookmarks of each document are read and written (they stayed in Quillbinder only), and bookmarks
  of the project to web addresses or files stay in the Scrivener project (every write took them out).
- **Targets**: a document's target, the deadline of the draft target (it was not read, and every write switched
  Scrivener's deadline off), and whether only the draft counts and whether the session target follows the deadline.
- **The writing history** (the words written each day) is read from the Scrivener project and written into it. Opening a project no longer counts its whole text as written that day.
- **Compile**: the title, the author and the language of the compiled file are shared with Scrivener's compile settings
  (Scrivener's compile formats stay its own).
- **The binder as Scrivener left it**: the first opening shows the folders that were open in Scrivener and the documents
  selected there.
- **The corkboard**: cards placed freely in Scrivener keep their places in Quillbinder and back (Scrivener keeps them in
  card widths: Quillbinder turns them into its own card size); each folder keeps its corkboard arrangement, freely
  placed or in a grid, as it does in Scrivener.
- **Labels and statuses**: the default label and status of new documents stay as set in Scrivener (every write set them
  to none), and the names of "No Label" and "No Status" stay as the project has them (with the German interface they
  were written in German).
- **Saved searches**: Scrivener's saved searches are search collections in Quillbinder, and Quillbinder's search
  collections go into the Scrivener project as saved searches (they stayed in Quillbinder only). Checked with a search
  for any of the words; the other kinds were not seen in a real Scrivener project yet (see the manual).
- **Index card pictures**: a card that shows a picture instead of its synopsis keeps it, in both directions.
- **Found on the way, fixed**: a list that began with the first paragraph of a text lost its first item (at every
  import of a Scrivener project, Roll Back and the like); an empty last paragraph of a text was dropped; a project file
  without section types got Quillbinder's standard ones at the first write; keywords were put in another place among a
  document's parts than Scrivener puts them.
- **Found by the system test, fixed**: a list item with a paragraph style (a heading, a caption ...) lost its style at
  the next opening in projects that keep their texts as Markdown (the list's mark took the place of the style's mark;
  now written as `{: style=...}` before the mark, which earlier versions ignore).

## 0.81.3 beta (2026-11-12)

A new AppImage on the runtime of 0.80.0 (`u2404-qt6.12-r1`, the same libraries: the add-ons of 0.80.0 fit, and 0.80.0
and later take the program update). Projects in Scrivener format, part 2 of complete Scrivener compatibility: styles,
inline notes and web pages go into the Scrivener project in the form Scrivener 3 for Windows writes them.

- **Styles in Scrivener format**. A text changed in Quillbinder lost its paragraph and character styles in Scrivener
  (they stayed only as the look of the text). They are written as Scrivener keeps them now (marks in the text and the
  list of styles each text uses), so Scrivener shows the same styles; a style made in Quillbinder is added to the
  Scrivener project's styles. Scrivener's character styles and its styles that Quillbinder had no style of that name for
  are read too (they became plain formatting before).
- **Inline footnotes and annotations in Scrivener's own form**. A text changed in Quillbinder gave them to Scrivener as
  linked notes on the word before them. They stay inline footnotes and annotations now, the annotations in their color.
- **Pictures in the texts of Scrivener for Windows** (found while checking). Quillbinder did not show them, and a text
  written by Quillbinder lost them in the Scrivener project. They show and stay now. A picture placeholder that
  Scrivener keeps without the picture's data is not written back.
- **Web pages**. A web page Scrivener saved showed as codes (it is one archive file, `.mht`). It shows as a page now,
  with its address and two buttons above it: **Open Saved Page in Browser** shows the page as it was saved (a copy goes
  into the Downloads folder, "Quillbinder web pages": a browser installed as a sandboxed package, such as Firefox on
  Kubuntu, cannot read the program's own folders) and **Open Original Address** opens the page as it is today. Web pages
  saved by Quillbinder keep their address and go into a Scrivener project as Scrivener's own saved web pages.
- **Notes of pictures, PDFs, audio and video** go into the Scrivener project too (only the notes of texts did).
- **Audio, video and web pages that earlier versions turned into text documents** in a Scrivener project (a text that
  named the file) are put right at the next save: Scrivener's own audio, video or web page document again.
- **The checksum file of Scrivener for Windows** (found while checking). Every write rebuilt it in another form: lines
  Scrivener wrote were lost, and a text written by Quillbinder got a second line beside its old one. It keeps
  Scrivener's form now. Scrivener's backup copy of the binder is removed only when Quillbinder writes the binder (it was
  removed at every save, also without a change).

Not yet written into a .scriv: Quillbinder's search collections (Scrivener's form of a saved search is not known yet).

## 0.81.2 beta (2026-11-12)

A new AppImage on the runtime of 0.80.0 (`u2404-qt6.12-r1`, the same libraries: the add-ons of 0.80.0 fit, and 0.80.0
and later take the program update). Projects in Scrivener format: keywords, custom metadata and collections go into the
Scrivener project now, in the form Scrivener 3 for Windows writes them (part 1 of complete Scrivener compatibility).

- **Keywords, custom metadata and collections in Scrivener format**. They stayed in Quillbinder's working copy and
  never reached the .scriv, so Scrivener did not see keywords, values or collections made in Quillbinder. They are
  written into the .scriv now, under Scrivener's own numbers and names, so a keyword is the same in both programs. A
  project opened and saved without a change stays as Scrivener wrote it.
- **Nothing lost when the project was changed in Scrivener**. When Quillbinder read a project again after work in
  Scrivener, its keywords, fields and collections could replace the ones made in Quillbinder, and things deleted in
  Scrivener could come back. Everything comes from the .scriv now. The first time a working copy of an older version
  opens, Quillbinder joins its keywords, fields, values and collections with the Scrivener project's once, so nothing
  made in Quillbinder is lost.
- **Custom metadata values from Scrivener**. Scrivener keeps a ticked box as "Yes", a list's choice as a number and a
  date with its time; Quillbinder showed such boxes unticked, lists empty and dates as "none". They show as in
  Scrivener now; in projects imported earlier, boxes and dates are put right when the project opens (a list's choice
  cannot be: import the project again for it). A text field's wrap setting is kept with the project (it was lost at
  the next save).
- **Collections from Scrivener for Windows** opened empty (it lists their documents in one line). They show their
  documents now.
- **Inline notes from Scrivener for Windows** showed as codes in the text (`{\Scrv_fn=` ...). They are inline footnotes
  and annotations now, the annotations in their color; projects imported earlier and working copies are put right when
  they open.
- **Audio, video and web pages became text documents** (found while checking). Every save into a .scriv turned
  Scrivener's audio, video and saved web pages into text documents in Scrivener's binder. They keep their kind now,
  and audio and video added in Quillbinder go in as Scrivener's own audio and video documents (before: a text that
  named the file).
- **A save without a change rewrote the binder** of a project of Scrivener for Windows (found while checking):
  Quillbinder left out the file type of texts and the titles of project bookmarks. Both stay now.

Not yet written into a .scriv (part 2): styles, inline notes in Scrivener's own form (a text changed in Quillbinder
gives them to Scrivener as linked notes), Quillbinder's search collections, and web pages saved by Quillbinder.

## 0.81.1 beta (2026-11-11)

A new AppImage on the runtime of 0.80.0 (`u2404-qt6.12-r1`, the same libraries: the add-ons of 0.80.0 fit, and 0.80.0
and 0.81.0 take the program update). It brings the fixes of the four findings at function level of the audit of
0.81.0 (part 1).

- **Documents whose file cannot be read** (F-01). Such a document (damaged, saved by another program in another
  character encoding, or not arrived yet through a sync folder) is shown read-only and never written over. Commands
  could still change it in memory, and the save then counted it as saved: a roll back seemed to repair it until the
  project was opened again, and a merged text existed only in memory while the other documents went to the Trash. Now
  Roll Back repairs a damaged document (its damaged file is kept as a copy in `settings/conflicts` first, then the
  snapshot's text is saved in its place); Merge Documents and Split refuse with the reason; Project Replace, Convert
  Quotes and style changes leave it as it is and name it. A change a command makes all the same is kept as an RTF file
  in `settings/conflicts`, and a message says where.
- **Pictures in notes** (F-02). A picture pasted into notes from a word processor was written as a new file with every
  save of those notes; the project folder, the backups and the sync folder grew. It is written once now.
- **An interrupted save whose journal cannot be read** (F-03). The journal and the files of that save were deleted, and
  the notice said the project was as at the save before, though some of its documents could be from the newer save.
  Now nothing is put in place or deleted: the journal and those files are kept in `settings/conflicts`, and the notice
  says what was found. In a sync folder, the journal of the other computer's save is left alone for 15 minutes (that
  save may still be running there or its files still arriving); this computer does not save the project meanwhile
  and tries again by itself.
- **A freeze on a damaged RTF file** (F-04). A damaged RTF file could give a table that a figure ran across; writing such
  a text (a save in RTF storage, the emergency copy, Copy, Scrivener format) never ended, and the program had to be
  stopped. The reader no longer lets a figure and a table row take the same paragraphs, and the writer stops at the end
  of every table cell. The auditor's file is a fuzzing input of the tests now, and the fuzz tests write RTF as well.
- **Roll Back showed an empty page** (found while checking F-01). After a roll back, the editor kept the old layout of
  the text and showed an empty page until something made it lay the text out again; the text is shown at once now.

## 0.81.0 beta (2026-11-11)

A new AppImage on the runtime of 0.80.0 (`u2404-qt6.12-r1`, the same libraries: the add-ons of 0.80.0 fit, and 0.80.0
takes the program update). It brings the fixes of the audit of 0.80.0 (part 1 of 2: usability, performance,
trustworthiness, stability, data protection, data security, robustness; 24 points).

- **Backups after a new title** (F-01, critical). The age of a backup is read from the date in its name. Before, the
  whole name was compared, title first: after the title changed to one that sorts earlier, every new backup counted
  as the oldest and was deleted the moment it was made, while the program reported success. The backup just made is
  never deleted now, and the program checks that it is still there after the clean-up.
- **Restore of any size** (U-01, F-03). The ZIP reader knows ZIP64 and unpacks each file in pieces to the disk:
  backups of 2 GB and more, files of more than 1 GB (a video, a recording) and more than 65,535 files come back.
  Before, such a backup was called "not a complete ZIP file", and large files were left out.
- **Restore onto a full disk** (F-02). Every restored file is written under a temporary name, synced and checked to
  the end; a file that cannot be written is never left cut short or empty, and the message names each file that is
  missing with the reason. A restore that needs more room than the drive has is not started; a restore shows its
  progress and can be cancelled.
- **Folders that are links** (F-05) are backed up with their files; a link that points nowhere or back into the
  project makes the backup incomplete and is named. Of incomplete backups, the newest ones up to the number to keep
  stay (before, they were never deleted).
- **A backup missed at a shutdown** (S-03). When the program is ended by a signal (a shutdown that does not wait, a
  kill command) with the backup at closing switched on, the next opening of the project makes the backup and says so.
- **Snapshot titles** (F-04). A damaged list of titles is no longer taken for an empty one: the titles that can still
  be read stay, the damaged file is kept beside it, and a list that cannot be written is reported.
- **Saves nobody looked at** (F-06). A failed save started by File > Compile, Project Replace, Empty Trash, the boards
  and other places is told like a failed autosave (the sign in the status bar, the notice, new attempts).
- **Empty Trash** (F-08) asks with the number of snapshots that go with the documents, saves the project first and
  removes the files only after a save that works.
- **Safer copies**: the kept copy of a version changed elsewhere is synced to the disk (F-07); the project file of the
  last three openings is kept (`settings/spare-copy`, `-2`, `-3`; U-02).
- **Memory** (U-04): converting the storage format holds only the documents that are open; the comparison of
  snapshots gives up on two long, very different paragraphs at 2,500 steps (about 25 MB, before up to 144 MB).
- **Autosave at 10 seconds at the latest** (S-04; 30 s before) when typing goes on without any pause.
- **Readable explanations** (S-01). The lines that explain options (File > Options, First Start, Compile, Format,
  Crash Reports, Bookmarks) were drawn in the gray of unavailable controls (contrast 1.62:1); they are drawn in the
  text color now, a little lighter, with a contrast of at least 4.5:1 in every look.
- **First Start asks only about backups** (S-09); which settings come first stays in File > Options > General >
  Startup. **Window titles** no longer repeat the program's name (S-07).
- **The failed-save notice** (S-08) leads with the reason in plain words ("The disk is full.") and the documents,
  keeps the paths in its details, and opens in the window's lower right corner instead of over the text.
- **No computer name in the project** (S-06): the window-state file is named by the computer's anonymous key
  (`settings/ui-<key>.json`); the file of earlier versions is read once and replaced.
- **Test switches are out of the released program** (S-10): the 14 variables only the test suites use are not read
  by a release build any more; the ones a release still reads are listed in the manual (appendix "Environment
  variables").
- **Release** (S-02, S-11): nothing is published before the full test suite has passed (from 2026-11-11 to 0.80.0 the
  release did not wait for it), and a new job runs cppcheck over the saving, backup and update code
  (`tools/code-check.sh`), which must find nothing.
- Checks: `qb_v0810_tests` (new).

## 0.80.0 beta (2026-11-11)

A new AppImage with a new runtime (`u2404-qt6.12-r1`): program updates of 0.70.0 and earlier do not fit it, and the
add-ons with program code come in new versions for it (Media Playback 2.0, Extra Video and Audio Formats 2.0, Speech
Transcription 1.6, Scratch Pad 1.3, Text Statistics 1.1, Name Generator 1.1, Web Page Import 1.1, Word 97-2003
Import 1.3). It does the "runtime step" the external audit of 2026-11-09 asked for (X-6, X-7, ST-4, ST-5) and changes
the license.

- **Qt 6.12 instead of Qt 6.4.2**. The AppImage carries The Qt Company's own build of Qt 6.12.0 (the current
  long-term version, released 2026-09-30) instead of Ubuntu 24.04's Qt 6.4.2, which gets no fixes from Qt any
  more. The program still runs on Ubuntu 24.04 and newer (the same minimum Linux). The separation of fonts with
  several designs (Sitka) works on the new Qt's font list; Qt 6.12's PDF writer fills in the author itself, and
  the program's author, subject and keywords now replace its empty entries.
- **The runtime's age in Help > System Information**: the runtime line names its Qt, the day that Qt was released
  and how many months ago that was, with a note when it is older than 18 months.
- **FFmpeg 9.0.2 in the media add-ons** (before: 6.1.1, a release line FFmpeg no longer maintains), the version Qt
  6.12's FFmpeg backend is made for. Qt 6.12's own build has no GStreamer backend, so the choice "GStreamer of the
  system" is listed as no longer available; a writer who chose it before gets the built-in decoding.
- **Add-ons are tied to the runtime**. Add-ons with program code name the runtime they were built for, and need
  0.80.0 or newer. Old ones (built for Qt 6.4) stay installed but their code is not loaded, and the Add-on Manager
  says to install the new version; the install window refuses an add-on of another runtime with that message.
- **The readers are tested against damaged files** (`qb_fuzz_tests`, 11 checks): RTF, Markdown, XML, ZIP, DOCX,
  ODT, Word 97 and .scrivx files damaged in many fixed ways must all come back without a crash, an exception or a
  hang. `tests/fuzz/` has a harness for long runs with libFuzzer.
- **License: Apache License 2.0** instead of the Zero-Clause BSD license. Quillbinder stays free; whoever passes it
  on keeps the license and the new `NOTICE` file, which names the project and its source (no person). Versions up
  to 0.70.0 stay under 0BSD for those who have them. About, Help > Third-Party Licenses, README, THIRD-PARTY.md and
  the AppStream file say so.
- **Help > Third-Party Licenses** lists Qt's own build with the parts Qt builds in (from Qt's attribution files),
  Qt PDF's parts and the ICU that Qt ships; their source is the Qt Project's source release of Qt 6.12.0 in the
  release "Third-party source code".
- **What Qt 6.12 does differently, made right**. A title, synopsis or note with a control character in it (pasted
  from another program) was left out of the project file by Qt 6.12's XML classes without a word; it is kept
  again, with the character taken out as before. Characters such as `*` or `#` in a colored text of an object field
  are written as numbered references again (Qt 6.12 wrote the character itself). A dialog started from the Styles
  panel stays above the panel. A click or right-click on a line that the bottom edge of the view cuts through no
  longer moves the text by a few pixels. Dragging documents from the binder hands other programs their links as
  before. Qt 6.12 plays sound through PipeWire when PipeWire's library is installed; where the library is there
  without its settings (a system that runs PulseAudio only), the first sound ended the program: Media Playback and
  Speech Transcription then use PulseAudio. A video plays its picture also without a sound output again (Qt 6.12
  reads a file in the background, and Play came before it knew the file had a picture).

## 0.70.0 beta (2026-11-10)

A new AppImage and a program update for the AppImages of the same runtime (0.60.0 alpha and later); Scratch Pad 1.2,
Speech Transcription 1.5 and Word 97-2003 Import 1.2. It fixes what two external audits of 2026-11-10 found, speaks
German if you want it, and is the first beta.

- **The save state is always on screen**. The status bar says Saved, Not saved yet, or, in red, that the last save
  failed and when; the title is marked while saves fail. The message of a failed save no longer takes the keyboard
  (before, the next typed key closed it unread), names the documents, offers Save Texts Elsewhere, and comes again
  after five minutes of failing; the program tries again by itself until a save works.
- **Mind maps are saved like texts**. A board that cannot be saved is told, kept in the window, counted when the
  project closes, and written into the emergency copy; before, its changes were dropped without a word. A board file
  that cannot be read opens read-only instead of being replaced by the first change.
- **Backups per project, and restored by the program**. Each project's backups are in a folder of their own, so a
  copy of a project, a restored backup or another project with the same title can no longer delete them (before,
  backups were told apart by the title). File > Back Up > Restore From Backup lists them and opens one in a new
  folder beside the project. A backup shows its progress and can be cancelled, is on the disk before older ones are
  deleted, and no longer carries the lock file with the computer's and the login's name.
- **Fixed: bold inside italics came back with asterisks** in Markdown storage (the standard). Files written so far
  are read right again, and touching formats are written so that they cannot be misread.
- **Fixed: Merge Documents and Split at Selection lost pictures**; they go along with the text now.
- **Fixed: a damaged RTF file could crash the program, or open empty and be replaced by an empty file**; a text file
  saved in another character encoding lost its umlauts. Such files are shown as far as they can be read, read-only,
  with a message, and never written over.
- **Questions before deleting have Cancel as the default**: Enter or a space typed too early no longer empties the
  Trash or deletes a snapshot, a keyword, a collection, a layout, a style or a note; the button names the step.
- **Safer settings**: File > Options opens for all projects; a project's own settings can make saving safer, never
  less safe; the latest automatic save is 30 seconds after a change whatever the delay; a folder with several
  project files (a sync program's conflict copy) opens the one named like the folder and says so.
- **Damaged and hostile files**: a Word 97 file with wrong lengths, a binder nested thousands of levels deep, two
  items with one id, other XML named .qbx, huge counts in a project file or a board are handled without a crash or
  a loss; long formatted paragraphs and long screenplay dialogue are read much faster.
- **Releases are tested and signed apart**: the release workflow runs the full test suite on every release (beside
  the publishing, which does not wait for it), and the signing key is used only in jobs that run no third-party code. An installed program update is
  checked for the project's signature before every start, and a program built as the README says now behaves like
  a release (the test switches are off unless asked for).
- **Deutsch**: File > Options > General > Startup > Language switches the menus, windows and messages to German
  (from the next start). The manual and the welcome project stay in English. Each Alt letter is used once per menu,
  also with entries that are hidden at first or change their name (View > Document or Combined Text).
- **Dark themes get a dark page**: a very dark gray page with white text instead of the light paper (a page color
  you chose yourself stays).

## 0.65.0 alpha (2026-11-10)

A new AppImage and a program update for the AppImages of the same runtime (0.60.0 alpha and later); Scratch Pad 1.1
and Speech Transcription 1.4. It fixes what the external audit of 2026-11-10 found, and signs every package.

- **A save lands as a whole**. When one save writes several files (texts, their pictures, the Objects sheet, the
  project file), they are written beside their places first, listed in a journal, and then put in place together. A
  save cut off in the middle is finished at the next opening, or, if it had not got that far, the project stays as
  it was at the save before; a notice says which. One file that cannot be written stops the whole save, and your
  changes stay in the window for the next try.
- **A list of the documents by title**: *contents-by-title.txt* in the project folder names each document, its place
  in the binder and its files, so that a file can be found outside the program.
- **Signed packages**. The release page's packages and checksum list are signed with the project's key; the program
  installs program updates only with that signature, warns before an add-on without it (Cancel is the default), and
  refuses a package whose signature does not match. On the command line, `--allow-unsigned` installs a package
  without the signature. The manual (section 17) shows how to check a download yourself.
- **Fixed: documents made in Scrivener on another computer were deleted**. A project in Scrivener format that was
  open here while Scrivener added documents to it elsewhere (through a sync folder) lost those documents' folders at
  the next full save. They are kept now, and the binder that names them is not replaced; open the project again to
  see both. Pictures, PDFs, sound and video files and mind maps changed in the *.scriv* elsewhere are no longer
  overwritten with the old version, and they are replaced in one step (before, the file was deleted first, so a
  failed copy left none).
- **Fixed: pictures could be lost without a notice** in projects stored as Markdown: a picture that could not be
  written left the text pointing at a file that was not there. Now the save fails and says so.
- **Fixed: Roll Back could empty a text** when the snapshot could not be read. Now the snapshot is read first, one
  that holds no text replaces the text only after a question, and when the snapshot of the current text was asked
  for but cannot be taken, nothing is rolled back.
- **Fixed: the scratch pad could throw a note away** after a save that failed (switching notes, a new note, another
  notes folder, the end of the program). The note stays open with its text now; at the end its text goes into the
  emergency folder. The same for an edited transcription of Speech Transcription.
- **Backups**: a backup with files missing is named *(incomplete)* and never counts among the backups to keep, so no
  complete backup is deleted for it; the automatic backups when a project opens or closes tell such a backup (and
  the one at opening tells a failure, which it did not).
- **The end by logging out or shutting down**: when the save then fails, the texts not saved go into
  *~/.local/share/Quillbinder/Emergency*, the next start says so, and the program ends with status 1.
- **Closing a project that cannot be saved**: *Keep Open* is the default; *Save Texts Elsewhere…* writes the texts
  not saved into a folder you choose.
- **Also fixed**: Duplicate takes out a copy that is not complete (and says so); an object's old picture is deleted
  only after the object's new file is written; a text read only in part is not saved over; a file changed elsewhere
  with the same size and time is noticed; changing the storage format is all or nothing; a lock that cannot be
  written is told; command exporters check the program's exit status, keep the earlier export when they fail, and
  the window keeps being drawn while they run; a bundle installs all its parts or none; large archives are mapped
  instead of read whole; the view state is written again after a failed write; the test runner ends with status 1
  when a suite failed or was not built.
- **The manual** says that the program does not encrypt projects or backups, and what to use instead.

## 0.64.2 alpha (2026-11-10)

A new AppImage and a program update for the AppImages of the same runtime (0.60.0 alpha and later). It fixes what the
full run of the system test of 0.64.1 found.

- **Fixed: crashes**. Adding a comment or a footnote over text of several formats (seen after a long run of edits and
  undos); choosing an entry of Navigate > Go To, a Quick Reference or a bookmark menu whose document had been deleted
  meanwhile; a speech model download that was cut off and resumed (Speech Transcription 1.3). The same mistake (changing text while walking
  through it) was also taken out of the Scrivener writer, the import options, the objects' texts and the inspector's
  snapshot view.
- **Fixed: a picture cut and pasted was lost when the text was saved**, and letters typed right after a picture
  could take the picture's format and were then saved as pictures, one per letter.
- **Scrivener projects**: a picture in the notes is kept; a synopsis that starts with a space keeps it; a text
  changed in Scrivener (or on another computer) while the project was open here is shown at the next opening (before,
  the old text stayed until the project changed again); a project opened and closed without a change stays as it was
  (the .scrivx was written anew in this program's layout, the label colors, the top folders, the name of the computer
  that wrote it last, and the search index were changed); the leftover of a save that Scrivener did not finish (`content.rtf.XXXXXX`) is no longer imported as a
  document; Scrivener's lock names who has the project open in either form of the file.
- **A project folder or a Scrivener project renamed or moved while open is no longer made anew**. Saving made a new
  folder under the old name that held only the documents changed since; the real project could then not be put back
  under its name. Now saving fails with a message, your changes stay in the program, and the next save after the
  folder is back writes them.
- **The spare copy of a project file opens the project**. Opening `settings/spare-copy.qbx` showed every text empty,
  and a backup made then held only the settings folder.
- **Word counts**: an accent written as a character of its own, letters outside the common Unicode range and numbers
  such as 3,500 or 1.000.000 now count as one word each.
- **Superscript and subscript at the end of a word** act on what you type next (H₂O); before, they changed the word.
- **German quotes while typing**: an apostrophe typed after a word closes an open ‚ with ‘; an apostrophe inside a
  word (geht’s) stays one.
- **Markdown storage**: a paragraph of the style Centered keeps its style (it came back as a paragraph centered by
  hand); a bold or italic run that ends with a space of a format of its own no longer comes back with its asterisks as
  text; a centered paragraph keeps no-break spaces at its ends.
- **Notices that come while you type no longer take the keys**: "Project Opened Elsewhere" and "Other Versions Kept"
  appear beside the window without taking the keyboard, so what you type still goes into the text. Before, the keys
  went into the notice, and a Space could press "Close the Project Here"; the typing after it was lost.
- **A save that fails when you switch to another program is told** (the window saves when it loses the focus); on a
  full disk it failed silently. A Scrivener project's search index that cannot be written fails the save as well.
- **Backspace at the start of a list item** takes the paragraph out of the list with the spacing and indent of its
  style; it kept the list's until the project was opened again.
- **RTF files whose font is named after its italic or bold face** ("SitkaTextItalic") give italic or bold text also
  in projects that take the project's own fonts for imported text.
- **A second start with a project that is open** brings its window to the front (before: the question whether to open
  it anyway, and then a second window on the same project). Another project still opens in a window of its own.
- **The Documents menu** names the label and status lists as the project calls them (Project > Project Settings).
- **File > Options in "This project"**: settings that belong to the program alone (the computer's name and the like)
  changed there are kept (they were dropped).
- **File > Save while Scrivener has the project open** shows the notice once, as the automatic save does, instead of a
  second message.
- **Documents > Snapshots > Take Snapshot** says so when the snapshot cannot be written.
- **Compile through Pandoc (EPUB) without an author** no longer writes an empty author (e-book checkers refuse it).

## 0.64.1 alpha (2026-11-09)

A new AppImage (also as the full version with all add-ons) and a program update for the AppImages of the same runtime
(0.60.0 alpha and later). It fixes what the first run of the system test (crash safety and usability) found, and the
points of an external review of the program's safety (2026-11-09) that are changes of the program.

- **Fixed: a text only looked at could be saved over a newer version from another computer**. Showing a document
  marked it as changed, so a version a sync program had brought in was replaced by this computer's older text (kept
  only as a copy and a snapshot). A document that was not edited here is no longer written over.
- **Fixed: the other version of a changed file could be lost when it could not be kept**. When a file was changed
  elsewhere and here, and its other version could not be kept (a full disk, a folder that cannot be written), this
  computer's version replaced it anyway, and the notice still said it was kept. Now nothing is replaced until the
  other version is kept: saving fails with a message naming the file, and your changes stay unsaved. This holds for
  texts, notes, the project file, and Scrivener projects.
- **Fixed: empty paragraphs in table cells came back as "<p/>" (Markdown storage)**. A cell that began or ended with an
  empty paragraph was read back with the text "<p/>", and the text of a table inside a cell was not saved (in RTF
  storage neither: such a table comes only by pasting from a word processor; its text now stays in the cell). Projects
  saved by 0.62 to 0.64 are read right.
- **Fixed: Split at Selection could lose a table**. Inside a table cell, or at the paragraph right after a table, the
  split took the whole table out of both documents. Inside a table or a picture's caption the split is refused with a
  note now; next to a table it keeps the table.
- **Fixed: a figure cut and pasted lost its picture**. The picture now comes along on the clipboard.
- **Compiling shows its progress**. A long manuscript (with long tables) held the program for half a minute without
  drawing the window, and the program's own watchdog wrote a freeze report. Compile and its preview now show a progress
  window and keep the program responsive while they work.
- **Table cells are no longer justified with the body text**. In the editor, PDF, Word and e-book a narrow cell spread
  its words over its width. An alignment you give a paragraph in a cell stays.
- **Merge also merges the notes**. Before, the notes of the documents after the first one stayed behind in the Trash.
- **Fixed: a crash after Merge Cells, Undo, Redo and Delete Rows**. It happened in a table whose merged cells were empty.
- **Fixed: a save on a full disk could report success and leave a cut-off file**. The last part of a file (and its
  sync to the disk) was written without looking at the result. Now a file replaces the old one only when it was
  written whole; otherwise saving fails with a message and the old file stays. A backup is made only after a
  successful save (before, it went on without the latest changes and reported success).

From the safety review:

- **A project, archive or package from someone else can no longer reach outside its folder**. Names of documents in a
  project file, of files in ZIP archives (templates, backups, add-ons) and of files in Scrivener projects are checked;
  before, a made-up name could make Empty Trash delete a folder beside the project, or an archive write a file
  anywhere. Damaged archive entries (a wrong checksum, cut off) are no longer read as text or written as empty files.
- **Links that lead out of the program are checked**. Web and mail links open at once; a link to a file, a folder, a
  network share or another program is shown in full and opened only when you agree; links to programs, scripts and
  shortcuts are never opened. This holds for texts, mind maps, bookmarks and imported web pages.
- **Scrivener's lock is looked at before every save into a Scrivener project**. When Scrivener opens the project while
  it is open here, nothing more is written into it (both programs used to write); a notice says so, and the changes
  stay in the working copy until Scrivener has closed it.
- **Settings a project may bring are limited**. Programs to start, folders, converters and your contact data are never
  taken from a project, and from an options file only after you have seen them and agreed.
- **A name of your own for this computer in shared folders**. Set it in File > Options > General > Saving; your user
  name is then left out of lock files. Locks tell two computers of the same name apart.
- **Speech models are checked before they are read**. The checksum (now SHA-256) comes first; a model from the
  official source must be the known one, and other addresses must be https.
- **A warning before packages with program code**. Also versioned libraries, plugins and templates count. Damaged Word 97 files and very deeply nested Word or XML files are refused instead of filling the memory or
  crashing. The folder for the links between running programs in /tmp is checked.
- **Safer builds**. The switches of the tests (plugins from other folders, skipped checks) are only in test builds;
  the AppImage tools are pinned to tagged releases with checksums; the release workflow keeps its write permission in
  a publishing job of its own.
- **A privacy section in the manual**. "Privacy: what leaves your computer" (chapter 1).

## 0.64.0 alpha (2026-11-08)

A new AppImage (also as the full version with all add-ons) and a program update for the AppImages of the same runtime
(0.60.0 alpha and later).

- **Safer with a project in a synced folder on several computers**. It works on the level of files, whatever the sync
  program is (OneDrive, Dropbox, Nextcloud, Syncthing ...). The lock in the project names the computer and is renewed
  every five minutes, so another computer shows who has the project open, since when, and its last sign of life (a lock
  not renewed for 15 minutes counts as left over). A notice comes when another computer opens the project while it is
  open here. A file changed elsewhere and here is no longer overwritten silently: the other version is kept as a
  snapshot and as a copy in settings/conflicts (also the project file, and in Scrivener format). Opening and closing
  without a change changes no file (the window layout is kept per computer in settings/ui-<computer>.json; a .scriv is
  no longer rewritten at every close). Texts whose files have not arrived yet are shown read-only and never written.
- **Speech Transcription can record now and write the text later**. With Record only (the add-on Speech Transcription 1.1; File > Options > Speech;
  the standard on Android later) the microphone only records into a sound file beside the transcriptions, which uses little
  power; a Transcribe button in the recording's line (and Transcribe All) writes its text later, on this computer or
  another one. Optionally the recording is deleted once its text is there.
- **Saved more often while you type on**. The first short break once 5 seconds have passed saves (before: only a pause
  of the autosave delay, else every 30 seconds), and 30 seconds stay the latest.
- **Fixed: the spelling menu on words with an apostrophe**. A right-click on "Kayel's" (straight apostrophe) near its
  end gave the long menu without suggestions, and on "D'Nersun" the menu offered to add "Nersun". The menu now takes
  the word the underline marks, at any place of it.
- **Fixed: the corkboard's card size could get lost**. Only a drag with the mouse was saved; a change with the keys,
  the wheel or a click beside the handle went when the settings were read again (for example when a project opened).

## 0.63.0 alpha (2026-11-08)

A new AppImage (also as the full version with all add-ons) and a program update for the AppImages of the same runtime
(0.60.0 alpha and later). It brings together 0.60.5, 0.61.0, 0.61.1 and 0.62.0, which were not published on their
own (their sections in this file say more), and a few fixes:

- **Speech Transcription** (a new add-on, part of the full version): speech becomes text on this computer, with a
  model downloaded once under File > Options > Speech (0.61.0).
- **Tables and pictures**: Insert > Table and Format > Table with ready-made designs or your own, pictures beside the
  text with captions and descriptions, also in compile to PDF, Word, e-book and Markdown (0.62.0).
- **Settings per project**: File > Options > Settings for: This project, and a window at the first start for backups
  and settings (0.62.0).
- **Quote marks of a whole project converted** (File > Options > Corrections) and **Project > Delete Old Snapshots**
  (0.61.1).
- **Undo and Redo** on the main toolbar, and the crash of Split at Selection from the text's right-click menu fixed
  (0.61.0).
- **Large projects in Scrivener format** save much faster while you write (0.60.5).

- **German spelling knows words with umlauts and ß**: the German dictionaries (of LibreOffice and Ubuntu) are
  stored in ISO 8859-1, and the program handed every word to them in UTF-8, so "Straße", "Jänner" or "Wörterbuch"
  were always underlined. Words now go to each dictionary in its own encoding.
- **An update package with add-ons installs on a program that already has its version**: inside a bundle, a
  program update the program already contains is left out (and the bundle says so); the add-ons go in. Before,
  the whole bundle was refused.
- **Add-ons for another system are refused**: a package names the system its libraries were built for; a Windows
  add-on cannot be installed on Linux (and the other way round).

## 0.62.0 alpha (2026-11-08)

A program update for the AppImage 0.61.0 alpha.

- **Settings per project**: File > Options has **Settings for:** at the top, **All projects (the program)** or
  **This project**. What you change for "This project" is kept with the project (in *settings/options.ini* of its
  folder) and applies while it is open; everything it does not set comes from the program's settings. **Use Program
  Settings** removes a project's own settings again; the line below the choice says how many it has and lists them.
  A few settings belong to the program only: the recent projects, reopening the last project, the desktop's file
  dialogs, window places and layouts, crash report times, and the look for new projects (a project's look has been
  its own since 0.40.2).
- **Which settings come first** (File > Options > General > Startup, for all projects): a project's own settings
  first (the standard), or the program's settings always; then projects' own settings are not used (they stay in the
  projects for later), and every project also shows the look for new projects.
- **Project > Save Project Settings to File** has a new section, **Options of This Project**.
- **First start**: a small window asks two things before the first project: backups (on closing, how many, the
  folder) and which settings come first. Everything is filled in; OK keeps it.
- **Tables**: **Insert > Table…** (rows, columns and the design at once), and **Format > Table** (also in the
  right-click menu inside a table): insert rows above or below and columns left or right, delete rows, columns or
  the table, merge and split cells, a cell's own color, and **Table Properties…**. Tab goes to the next cell (in
  the last cell it adds a row), Shift+Tab back.
- **Table design**: five ready-made designs (Grid, Grid with a header row, Striped rows, Lines between the rows, No
  lines) or your own: lines (width, color, only between the rows), space inside and between cells, header rows
  (with a color; printed again on every page), a color for every other row, the width (a share of the text or as
  wide as the contents), column widths, the alignment, and the place: on its own lines, or left or right with the
  text flowing beside it.
- **Pictures** (**Format > Picture…** or right-click a picture): the width, the position (in the line, left or
  right with the text flowing around it, or centered on its own lines), a **caption** under the picture, and a
  **description** of what it shows. The description is not shown in the text; it goes along as the alt text of
  e-books, Word files and Markdown, and screen readers read it.
- Tables, pictures beside the text, captions and descriptions are kept in both storage formats (Markdown and RTF)
  and in Scrivener format (as RTF tables; Scrivener shows pictures beside the text as ordinary paragraphs). Tables
  from RTF files of other programs become tables.
- **Compile**: tables and figures in PDF (a long table goes on over pages with its header rows on each), Word (real
  tables; pictures beside the text in a borderless table with their caption, so Word and LibreOffice let the text
  flow around them), e-books (tables, figures with captions and alt text), and Markdown (pipe tables, alt text).
  Plugins for other output formats see tables and figures through the exporter interface 1.4 (plugins built for 1.3
  must be rebuilt; the Markdown exporter that comes with the program is).

## 0.61.1 alpha (2026-11-08)

A program update for the AppImage 0.61.0 alpha.

- **Convert quote marks** (File > Options > Corrections, under Smart quotes): **Convert to Typographic Quotes…**
  turns the straight " and ' already in the project into the marks of the chosen style (“…” ‘…’, „…“ ‚…‘, and the
  others), opening or closing by their neighbors, an apostrophe inside a word or before a number as ’;
  **Convert to Straight Quotes…** goes back. A window like Project Replace chooses where (titles, text, notes,
  synopses, custom metadata, comments and footnotes) and the scope (the whole project or the selected documents),
  counts first, and takes a snapshot of every text it changes. Formatting stays.
- **Project > Delete Old Snapshots…** (below Empty Trash): deletes every snapshot of the project, also of
  documents in the Trash, so the project gets smaller; the texts stay as they are. It asks first, with the number
  of snapshots and their size.
- **Fixed, Scrivener format**: a snapshot deleted in the program (in the inspector) stayed in the *.scriv*: Scrivener
  still showed it, and it came back whenever the program read the *.scriv* again. Snapshots deleted here now leave the *.scriv* with the next
  full save (switching to another program, File > Save, closing); a snapshot only Scrivener has stays.
- Speech Transcription, tested with real models for the first time (Small and Medium from Hugging Face): German
  speech is written in English; German words inside English sentences come out right when they are listed under
  Hint words (the manual says so now). The checksums of Small and Medium match the files on Hugging Face.

## 0.61.0 alpha (2026-11-08)

- **Speech Transcription** (a new add-on, "Speech Transcription" 1.0): speech becomes text on this computer only.
  A microphone button on the main toolbar starts and stops a recording; the arrow beside it chooses the
  microphone and opens the options. What you say is written into a new transcription file (named by date and
  time, in *Documents/Quillbinder Transcriptions*), shown in the new inspector tab **Transcriptions** (the first
  button of the inspector's row), where it can be edited, renamed, copied and deleted. A pause ends a piece; its
  text follows a few seconds later; a long pause starts a new paragraph. Recognition by whisper.cpp 1.9.5.
- **File > Options > Speech** (a section of its own): the model (Small, Medium (recommended), Large v3, Large v3
  Turbo, each with a note on download size, memory, speed and translation), downloaded once when you choose it
  from whisper.cpp's model files on Hugging Face, or from another address, or a file you downloaded yourself. Before
  a model is used it is checked (its checksum, the model's description in the file, a test transcription of a
  short recording); only then does it replace the model in use, which is deleted. An interrupted download goes on
  where it stopped. Further: the processor or a graphics card (Vulkan; offered when one with enough memory is
  found), processor threads, fast or careful, a speed test, the main language (the text) and a fallback language
  (also spoken: with English as the main language it is written in English), hint words, the microphone,
  sensitivity, the pauses for a piece and a paragraph, the folder, two advanced switches.
- **Undo and Redo** on the main toolbar: in the standard set after Move to Trash (a toolbar you arranged
  yourself keeps what it has).
- **Crash fixed: Split at Selection from the text's right-click menu** (reported on 2026-11-08 with 0.60.5): the
  split loads the new document into the editor, which replaced the editor while its right-click menu was still
  handling the click; the program then used memory that was already given back and crashed. The menu now stays
  until its click is handled. The same could happen with Split with Selection as Title and Open Link of that menu.
  Ctrl+K and the Documents menu were not affected.
- For add-ons: the **tool interface 1.1** lets a writing tool add a tab to the inspector, a button with a menu
  to the main toolbar (a toolbar arranged by the writer gets it once) and a section of its own to File > Options.
  It adds to 1.0 without changing it: the tools built for 1.0 keep working, and an update of such an add-on no
  longer needs a program update.

## 0.60.5 alpha (2026-11-07)

- **No more short stops while writing in a large project in Scrivener format**: the automatic save now writes
  only the texts, notes and synopses you changed into the *.scriv* (and the binder when it changed). Before, every
  automatic save went through the whole project: it read and checked every file on both sides, rewrote Scrivener's
  search index with every word and rewrote the binder file. With a test project of 500,000 words (1,000
  documents) an automatic save took about 250 to 350 ms on the test machine and now takes about 30 to 40 ms.
  Scrivener's search index, snapshots, pictures and the rest follow when you switch to another program, use
  File > Save, or close the project, as before.
- **Counts no longer rewrite the project file every few seconds**: new word counts while you type are written
  with the next full save, or a minute later at the latest (the texts themselves are saved as before, a few
  seconds after you stop). This helps large projects in either format.
- **Opening a dialog or panel saves quickly**: when another window of Quillbinder takes over (a dialog, a panel,
  the composition window), the quick save of the automatic save runs; the full save is kept for switching to
  another program and for closing.
- **Menus without animation**: Qt's own animations of menus, lists and tooltips stay off, whatever the desktop
  theme asks for. (A check with Qt 6.4 and the KDE settings found them off already; now they are off for
  certain.)
- **Spelling suggestions** are remembered for the session: a second right-click on the same misspelled word
  opens the menu at once (the first search of the dictionary took about 50 ms on the test machine).
- For checking speed: started with `QB_TIMING=1`, the program writes the times of each save step and of the
  right-click menu to its error output.

## 0.60.4 alpha (2026-11-07)

- **Spacing and indents in the format bar**: four new buttons after the list buttons set the space before and
  the space after the paragraph (0, 3, 6, 9, 12 or 18 pt, or any value), the indent of the first line, and the
  indent of the whole paragraph (in cm or inches, as the ruler). They act on the paragraph at the cursor or all
  selected paragraphs, and Edit > Undo takes the change back. A format bar you arranged yourself gets them once.
- Brings the changes of 0.60.3 (below) to everyone: it is the first public version with them.
- The README says that Quillbinder works under Kubuntu 26.04 LTS with Wayland (the sentence added on GitHub on
  2026-11-06 is now part of the source, so publishing keeps it).

## 0.60.3 alpha (2026-11-07)

- **The binder counts a folder in full**: resting the mouse on a folder (or a text with subdocuments) shows the
  words of the folder and everything inside it, as the editor's footer does, and the folder's own words when it
  has text of its own. Before, it showed only the folder's own text (often "0 words").
- **The folder total in the middle of the footer, with details**: on the corkboard and in the outliner the total
  sits in the middle of the footer; a click shows words, characters, characters without spaces, paragraphs and
  pages for the whole folder, as the count of a text does. The same for the total beside a folder shown as text.
- **Inspector Background**: the color "Lists and text fields" (File > Options > Appearance > General Interface)
  is now **Inspector Background** and colors only the inspector's lists and text fields (bookmarks, notes, the
  title, the metadata fields ...), the same in every project; the text there turns light or dark to stay
  readable. The inspector's right-click Appearance menu offers it as "Inspector Background (All Projects)". A
  color you chose for "Lists and text fields" is kept as the Inspector Background. The inspector's own color
  "Background" (Inspector & Notes) is now called **Inspector Strips**: the tab row, the headings and the
  Label/Status row.
- **Find the document you are writing in**: a double-click on the space beside the text (the paper beside the
  column or the area around it) selects that document in the binder, opens the folders above it, and lets its row
  blink twice in orange; the editor keeps what it shows. Navigate > Reveal in Binder (Ctrl+Shift+R) blinks too.
- **Italics from Scrivener in the right font**: Scrivener for Windows names the font of italic text by its face
  (for example "SitkaTextItalic"), which is no font family on Linux, so the text was shown in the desktop's
  fallback font (Noto Sans). Such names (also "Georgia-BoldItalic", "TimesNewRomanPS-ItalicMT", "Sitka Text
  Italic") are now shown in the family they stand for, in italic or bold as the name says; the text keeps the
  name, so Scrivener gets back what it wrote.
- **Toolbars and options in the color of the menus**: the fields on the toolbars (quick search, style, font,
  size, line spacing), the ruler, and the row of pages and the lists on the left of File > Options have the color
  of the window and the menus, no longer the color of lists.

## 0.60.2 alpha (2026-11-06)

- **Three ways to paste in the right-click menu** of the text: Paste, Paste and Match Style, and Paste with
  Formatting, one below the other, with their shortcuts (on a misspelled word under More Commands).

## 0.60.1 alpha (2026-11-06)

- **Paste with Formatting** (Edit menu, **Ctrl+Alt+Shift+V**): text from a word processor or a web page keeps
  its fonts, sizes, colors and the alignment, indents and spacing of its paragraphs, also in Markdown projects.
  Paste itself is unchanged.
- **Show Invisibles** (View > Text Editing, and a ¶ button on the toolbar): dots for spaces, arrows for tabs, a
  circle for a no-break space, a bent arrow for a line break and ¶ at the end of each paragraph, drawn on the
  screen only. If you changed the toolbar yourself, add the button under View > Toolbars > Customize Toolbars.
- **The total of a folder**: the footer of a folder (text, corkboard or outliner) and the inspector's metadata
  show the words of the folder and everything inside it (characters when the footer counts characters).
- **Styles take over the paragraphs**: a paragraph style chosen for a selection over several paragraphs styles
  all of them in full, and fonts, sizes, colors, letter spacing and capitals set by hand in them give way to the
  style; bold, italics, underlining, strikethrough, highlights and character styles stay. A selection that ends
  right at the start of a paragraph leaves that paragraph alone.

## 0.60.0 alpha (2026-10-31)

- **Audio and video in one package**: *media-all-formats.qbpkg* installs the add-ons Media Playback and Extra
  Video and Audio Formats in one step, with all the formats the two add-ons play (H.264, H.265, AAC and the other
  formats licensed under patents included). *media-playback.qbpkg* alone still plays the free formats, and the
  extra formats can still be switched off or removed on their own in Help > Add-on Manager.
- **The full version**: *Quillbinder-0.60.0-full-alpha-x86_64.AppImage* is the program with all add-ons and the
  libraries they need inside (the commonly used audio and video formats, themes, templates, the scriptwriting pack, the
  writing tools, the importers). They are installed at its first start; one download, nothing else to install.
- **One version for everyone**: 0.60.0 alpha brings the public 0.50.0 alpha and the changes of 0.40.1, 0.40.2
  and 0.40.3 together (listed below): fonts with several designs, the format buttons of a selection, a look per
  project, project settings files, titles from the first line, the style list, the alignment of the main text
  and more.
- **About** names FFmpeg, which the audio and video add-ons use, with its license (GNU LGPL 2.1 or later) and
  where its source code is.
- **Character and place sheets** of the fiction templates have new fields of their own (In one sentence, Part
  in the plot, Voice, Goal, Fear, Secret, Ties to other characters ...; for places: Where it is, By day and by
  night, Who comes here ...). Existing projects keep their sheets.

## 0.50.0 alpha (2026-10-25)

- **Download from the project page**: the AppImage, the program update and every add-on are
  published on the Releases page of the project's repository, built by GitHub
  from the public source code. Each release lists SHA-256 checksums of its files.
- **Source code of every library**: the release "Third-party source code" holds the source of each
  library the AppImage and the add-ons carry, exactly in the version used (Ubuntu's source packages,
  FFmpeg with the build scripts, the AppImage runtime). Help > Third-Party Licenses names the file for
  each library, and the add-ons' license notes do the same.
- **Media Playback 1.1** decodes free formats only (MP3, Ogg Vorbis, Opus, FLAC, WAV, WebM with VP8 or
  VP9, Theora ...). H.264, H.265, AAC, AC-3 and the other formats licensed under patents are in the
  new, separate add-on **Extra Video and Audio Formats**; while it is installed and switched on, Media
  Playback uses it. Without it, a file in such a format says which formats it uses and what to do.
- An AppStream description for software centers; the Add-on Manager names the contents of the new
  add-on.
## 0.40.3 alpha (2026-10-29)

- **Documents without a name are named by their first line**: a document called "Untitled" (or with no
  title) takes the first line of its text that has words as its title (at most 60 characters, cut at a
  word; inline annotations, inline footnotes and pictures left out). The title follows the first line
  until you rename the document by hand; a document without text is "Untitled" again. Existing
  "Untitled" documents with text get their name when the project opens. It is a real title: saved,
  compiled, written to Scrivener projects.
- **The format bar shows what you see**: Bold, Italic, Underline, Strikethrough, superscript and
  subscript are on when all of the selection looks so, also when a style makes it so (a heading's bold);
  Bold on a bold heading makes it not bold, and it stays so when saved, also in Markdown projects. Font,
  size, alignment, line spacing and style show the whole selection; when they differ within it, the
  field stays empty and no alignment button is on.
- **Styles panel**: **No Style** has **Redefine From Selection** (right-click, or the Redefine button):
  the formatting at the cursor becomes the project's main text style (font, size, line spacing, first
  line indent, space after paragraphs, alignment), and all text without a style in the project follows.
  The dialogs and questions the panel starts now open above the panel.
- **Alignment of the main text**: File > Options > Editing > Formatting and Project > Project Settings >
  Formatting have four buttons (left, centered, right, justified) instead of "Justify text".
- **Style list** of the format bar and of the right-click menus: **Customize Style List** (in the list,
  in Format > Style) chooses which entries show and in what order; with more than ten the list scrolls;
  New Style From Selection, Redefine Style From Selection, Styles Panel and Customize Style List stay
  below it. The choice belongs to the project and goes into project settings files.
- **Spelling**: on a misspelled word the right-click menu is short: the suggestions, Add, Ignore and
  **More Commands** with everything else, so the suggestions open next to the mouse.

## 0.40.2 alpha (2026-10-26)

- **Every project keeps its own look**: the theme, colors and fonts of the binder, editor, corkboard,
  outliner, inspector and composition mode, the text column width and the new border beside the text
  belong to the project. A change in one project, a new standard for new projects, or an update of the
  program no longer changes how an existing project looks. **File > Options > Appearance** shows and
  changes the look of **This project** or of **New projects**; menus and panels stay one look for the
  whole program. A project opened first by 0.40.2 keeps the look it had.
- **Border beside the text**: paper in the paper's color left and right of the text, 10 px for new
  projects (0 to 100 px, File > Options > Appearance > Main Editor), outside the text column, so lines
  break as before. Older projects keep theirs without a border until it is set.
- **Right-click menus** offer the colors, fonts and sizes of what is under the mouse (Appearance): the
  text and the paper beside it, the header bar, the binder, the corkboard, the outliner, the inspector
  and its notes, composition mode.
- **Project > Save Project Settings to File / Load Project Settings from File** (*.qbsettings*): labels,
  status, section types, custom metadata, keywords, formatting, styles, script format, targets, compile
  settings, page and print setup, the look, the object templates. When the project's settings differ
  from the file, a window asks per section: take the file's, keep the project's, or the Quillbinder
  default. What documents use is never lost; the settings as they were are kept to go back.
- **Style changes reach all text of the style**: font, size, bold, italics, color, letter spacing,
  capitals, alignment, indents, spacing, line spacing and tab stops of a changed style are taken over
  also by text of the style that had its own values (set by hand or from an import). A snapshot of each
  changed document is made first.
- Corrected: a click or a right-click in the editor made the text jump (near the top or bottom edge of
  the view; a right-click beside the text even jumped to the end of the document and lost the
  selection). The view now stays where it is; a click beside the text puts the cursor on the line beside
  the click.

## 0.40.1 alpha (2026-10-25)

- **Fonts with several designs** (the optical sizes of Sitka on Windows 11 and similar fonts) are listed
  as one font per design ("Sitka Small", "Sitka Text" ...). Bold and italic now stay within the chosen
  design; before, bold text could come out in another design and look smaller and narrower. The font
  files are not changed.
- Corrected: the Bold, Italic, Underline and Strikethrough buttons did not show the state of the
  selected text when it was selected from right to left (they showed the character in front of the
  selection). They are now on when all of the selection has the format; Bold on a partly bold selection
  makes all of it bold. The same in the text fields of objects and in the fonts window.

## 0.40.0 alpha (2026-10-25)

- **Welcome project**: the first start opens a short project that shows, one document each, what
  Quillbinder has beyond the usual: the icon bar, a zoom for every part of the window, mind maps (with an
  example board), object sheets (with linked example objects), the comments of a whole folder, Compare
  and Transfer, Scrivener projects, themes, updates and add-ons, and what protects your text.
  **Help > Welcome Project** opens it again or makes a fresh copy.
- **Help > Quick Start Guide**: where the important settings are, and what the program can do.
- **Help > Third-Party Licenses** (also a button of Help > About): every part of other projects the
  AppImage carries, with its full license text and where its source code is; the texts are also in the
  AppImage (`usr/share/doc/quillbinder/licenses`).
- **License**: Quillbinder is now under the Zero-Clause BSD license (0BSD).
- The view of several documents as one text is called **Combined Text**. Settings and theme files of
  older versions keep working.
- The interactive tutorial of 0.15 to 0.30 was removed.
- Corrected: Page Down and Page Up in the combined text skipped the documents between the first and
  the last one when the cursor landed between two documents (seen in 0.30.0 alpha).
- Corrected: a crash, now and then, when a project was closed ("corrupted double-linked list"), if a
  picture or PDF file of a project closed earlier had been shown in the same window.

## 0.30.0 alpha (2026-10-25)

- The AppImage with the program of 0.21.2; a version label ("alpha") in Help > About and the file name.

## 0.21.x (2026-10-22 to 2026-10-24)

- File > Options and the compile window reorganized, with options for the program's own features
  (Extras); Ctrl + mouse wheel zooms the part under the mouse everywhere; a zoom per part of the
  inspector; mind map colors, shapes, icons on notes and lines; places kept with the project; Scrivener
  headings, paragraph styles and project bookmarks on import; the standard formatting of new projects.

## 0.20.0 (2026-10-19)

- The Objects sheet: characters, locations, environments, points of interest, weather and categories of
  your own, with links; data-safety fixes (control characters, unreadable files, backups over 4 GiB,
  autosave while typing, the spare copy of the project file).

## 0.17.0 to 0.19.0 (2026-10-19)

- Document icons, the icon bar, Icon from Text, installing fonts, color buttons, the comments of a
  folder, mind maps; Compare and Transfer with Word and LibreOffice files; Mind Map Help; crash and
  freeze reports, Help > System Information.

## 0.14.0 to 0.16.0 (2026-10-17 to 2026-10-18)

- Projects in Scrivener 3 format; printing; the AppImage 0.16.0.

## 0.2.0 to 0.13.0 (2026-10-03 to 2026-10-16)

- Updates and add-ons as packages, fonts and paragraphs, styles, themes, menus, toolbars, shortcuts and
  layouts, page view and copyholders, drag and drop and Quick Reference, search and replace,
  scriptwriting, writing tools (Name Generator, Scratch Pad, Text Statistics), audio and video, import of
  old Word files and web pages.

## 0.1.0 (2026-09-26)

- Projects and templates, binder, editor, corkboard, outliner, inspector, snapshots, targets, composition
  mode, Markdown or RTF storage, compile to DOCX (PDF, ODT and EPUB through plugins), Scrivener import,
  backups.
