# NAS Server and Encryption Guide

This guide goes step by step from an empty NAS to encrypted projects that only you can open. It is written for people who have never used Docker or a small board with a chip before. Nobody needs all of it: every chapter stands on its own, and you can stop after any of them. (The background of each part is in the user manual, sections 15 and 21.)

| You want... | Read |
|:---|:---|
| your projects on your NAS, with their backups | chapters 1 to 3 |
| to bring a server you already have up to date | chapter 4 |
| your projects locked, so that only your devices open them | chapter 5 |
| encrypted projects on the NAS as well | chapters 5 and 6 |
| a small board that opens the lock of the NAS while it is plugged in | chapter 7 |
| to know what to do when something is lost | chapter 9 |

## 1. Before you start

**What you need**

- **For the server:** a NAS with an Intel or AMD processor (x86-64) that can run Docker containers, for example a UGREEN DXP2800 or larger. A NAS with an ARM processor (UGREEN's DH models, for example) cannot run it.
- **On every device:** {{APP}} with the same first two version numbers as the server (this guide belongs to {{VERSION}}). A project that was encrypted with 0.113 opens only in 0.113 or newer, so bring all devices up to date that use it.
- **For encryption:** a sheet of paper and a pen, or a printer.
- **For the token,** if you want one: a board with the chip ESP32-C3, a USB cable that carries data, a USB charger, and a computer for half an hour.

**Five words that come up often**

- **Docker** is an app on the NAS that runs other programs, each closed off from the rest of the NAS. Such a running program is a **container**.
- An **image** is the program before it runs: the file or the download from which the NAS makes the container.
- The **compose text** is a short text that tells Docker which image to take, which folders to use, and how to start it. You paste it once.
- A **lock** is something outside of the NAS that has to be there before the server can read your encrypted projects.
- The **token** is one of these locks: a board as small as a thumbnail, on a USB charger in your home.

**The names of the menus on the NAS** are those that UGREEN describes for its system UGOS Pro in December 2026. Your version may name something differently. On another NAS the steps are the same, in that system's own Docker app.

**On a tablet:** the buttons that copy work inside the tablet, for example for the compose text when you open the page of the NAS in the tablet's browser. The token's program is needed on a computer: open this guide in {{APP}} there, or choose **Save the Token's Program...** on the tablet and send yourself the file.

## 2. The server on your NAS

### 2.1 Install the Docker app

Open the page of your NAS in a browser and log in. Open **App Center**, look for **Docker**, and install it.

### 2.2 Make two folders

Open **Files** on the NAS. In the shared folder `docker`, make a folder `quillbinder`, and in it two more folders: `data` and `backups`. The first one is for the server and your projects, the second one for the backups.

The backups are what grows. If the folder `docker` is on a small drive, make the folder for the backups on the large disks instead, in any shared folder there. To see the path of a folder, right-click it in **Files**, choose **Properties**, and there **Copy Storage Path Location**. The path looks like `/volume2/quillbinder/backups`.

### 2.3 Fill in the compose text

[Copy the Compose Text](qb-copy:compose) puts the whole text on the clipboard. [Save the Compose Text...](qb-save:compose) writes it into a file, for example to take it to another computer. (It is the same text as `compose.yaml` on the download page.)

Paste it into a text editor and look at the four places that are marked (1) to (4). Everything else can stay as it is.

1. **The two folders.** Change only the part in front of the colon, and only if your folders are somewhere else:

    `- /volume1/docker/quillbinder/data:/data`

    `- /volume1/docker/quillbinder/backups:/backups`

2. **The password** of the server's page, between the quotation marks. It needs at least 8 characters, and none of the characters `$`, `"`, and `\`. The line then looks like this, with your own password: `QUILLBINDER_PASSWORD: "..."`
3. **The name** that your devices show for the server. You can leave it empty.
4. **Your time zone,** for example `Europe/Berlin`.

The spaces at the beginning of the lines have a meaning in this text. Do not remove any, and do not put any in.

### 2.4 Start the server

1. Open the **Docker** app on the NAS, choose **Project**, and press **Create**.
2. Type `quillbinder` as the name of the project.
3. Paste your whole text into the large field for the compose text.
4. Press **Deploy**. The NAS now fetches the server from GitHub by itself (about 80 MB) and starts it. That takes a minute or two.
5. Choose **Container**. The container `quillbinder-server` should be shown as running.

If the NAS says that it cannot fetch the image, or if your NAS has no access to the internet, go on with 2.5. If not, skip it.

### 2.5 If the NAS cannot fetch the image

You can bring the image to the NAS as a file.

1. On your computer, open the [download page of {{APP}}](https://shelin-boop.github.io/Quillbinder_Collection/). Under **Servers**, download the file `Quillbinder-<version>-Linux-NAS-Server.tar.gz`. Do not unpack it.
2. **Copy this file into a folder on the NAS,** for example into the folder `quillbinder` that you made. This step is easily missed: the Docker app can only choose files that are on the NAS, not files on your computer.
3. In the Docker app, choose **Image**, and there the button for importing (it may be named differently in your version, for example "Import", "Add", or "Local"). Choose the file on the NAS. The import takes a moment; after it the list shows `ghcr.io/shelin-boop/quillbinder-server`.
4. Go back to 2.4 and press **Deploy**. The NAS now takes the image that is there. The file may be deleted afterward.

### 2.6 Open the server's page

In a browser on any device in your home network, open `http://<address of the NAS>:50575`, for example `http://192.168.1.20:50575`. The address is the one with which you open the page of your NAS; it is also in the NAS's **Control Panel** under **Network**.

Log in with the password from the compose text. If you set none, the server has made one: in the Docker app, choose **Container**, then `quillbinder-server`, then **Log**.

The page is in English or German, as your browser is set. Use it in your home network only: it is not encrypted. Never open its port 50575 to the internet in your router.

## 3. Your devices and your projects

### 3.1 Let a device in

Do this once for each computer and each tablet.

1. On the device, open {{APP}} and choose **File > Options > Live Sync**. Tick **Turn on Live Sync**.
2. On the server's page, press **Let a Device In**. You now have two minutes.
3. On the device, press **Pair a Device...**. After a few seconds the list shows the server by its address, for example *192.168.1.20* (its name appears only after this step). Choose it, and press **Pair With Selected Device**.
4. If it does not appear, press **Connect by Address...** and type the address that the server's page shows.
5. The page and the device both show six digits. If they are the same, press **They Match** on the page and **Codes Match** on the device. If they differ, press **They Do Not Match**, and try once more.

A device that is let in can open and change every project on the server that is not encrypted. Of an encrypted one it sees only the title, until one of your devices lets it into the project (5.3). Let in your own devices only.

### 3.2 Put a project on the server

1. Open the project on the device where it is now.
2. Press the button **Live Sync** at the bottom of the binder, and choose **Put on the Server...**.
3. Choose the server, and wait, or close the window and go on writing: it continues by itself.

From then on, the server hosts the project. You go on writing as before, and none of your other devices has to be switched on for that. Projects in Scrivener format cannot be put on a server; save them as a {{APP}} project first.

The server is the main host of every project on it. While it is switched off, or being updated, one of your devices stands in. A few seconds after the server is there again, it gets the project back by itself, in the next short pause in your typing; you need not close anything, and no other device has to be on. When the device that stood in was switched off or is asleep, the server takes over after two minutes. To let another device host a project for good, choose **Transfer Hosting...** on the server's page.

### 3.3 Open the project on another device

On the other device, press the button **Live Sync**, choose **Join a Project...**, choose the project in the list, and press **Join**. {{APP}} makes a complete copy on this device. After that you open it there like any other project. You can write without a connection, too; what you wrote is sent when the device reaches the server again.

Never open or change a project in the folder `data` on the NAS, not even over a shared folder. That folder is the server's own.

### 3.4 The backups, and a second place for them

The server makes a backup every hour in which something was changed, and keeps the last 25 of each project and one of each day for 30 days. They are ZIP files in the folder `backups`. To go back to one, copy it from the NAS to your computer and use **File > Back Up > Restore From Backup...** there.

**The projects and these backups are on the same NAS.** A fire, a thief, or a broken NAS takes both. Copy the folder `backups` to another place from time to time, for example to a USB drive that you unplug afterward.

## 4. Updating the server

Your folders, your devices, and your projects stay as they are. Nothing has to be converted.

1. Bring {{APP}} up to date on your devices. The server and the devices should have the same first two version numbers.
2. In the Docker app, choose **Project**, open the compose text of `quillbinder`, and change the number at the end of the line `image:`, for example from `0.112` to `0.113`.
3. **From 0.111 to 0.112:** also take over the two new lines `ulimits:` and `memlock: -1`, with the same spaces in front of them as in the new text ([Copy the Compose Text](qb-copy:compose)). They stand between `stop_grace_period` and `volumes`. With them the NAS never writes the server's keys from its memory to a disk. Without them everything works as well; the server's page then shows a note.
4. Press **Deploy** again.
5. **If the NAS cannot fetch the new image,** bring it there as a file first, as in 2.5.

Corrections within the same two numbers (0.113.1, for example) need no change of the text: the UGREEN Docker app offers them under **Project**.

## 5. Encryption on your devices

An encrypted project opens only on the devices that you let in. Somebody who has your laptop's disk, your backup, or your NAS sees only locked files. Every project has a key of its own, and your devices keep and pass on these keys by themselves: there is no passphrase to type and no USB stick to carry. For the day when all devices are gone, every project has a **recovery sheet** with six words. **There is no back door: when all your devices and the sheet are lost, the text is lost.** (**Help > Encryption of Projects** explains more, and has the button that decrypts a project.)

### 5.1 Encrypt a project

1. Open the project, and look at the button **Live Sync**: the project must not be shared at this moment, and {{APP}} refuses the next step while it is. If it is on the server already, read 5.5 first.
2. Open **File > Options > Encryption**, tick **Encrypted project**, and press **OK**. The first time, {{APP}} may ask where this device should keep its keys; the first answer is right for most people.
3. The **recovery sheet** appears, with a number and six words. Write everything on paper by hand (a PC can print the sheet as well, a tablet cannot). The words are shown only this once and are saved nowhere.
4. Press **I Have the Words on Paper**, and type the two words that are asked for. Now {{APP}} encrypts every file. With many pictures or sounds that takes a while.

From now on its backups are encrypted, too. If you want only the backups encrypted, tick **Encrypted backups** instead. The backups that you made earlier stay readable for everyone; delete them by hand if they should not be.

### 5.2 Keep the sheet safe

Each project has a sheet of its own; the number on it tells you which one belongs to which project (**File > Options > Encryption** has the list). Keep the paper where you keep other important papers, not beside the computer and not on the NAS, and do not photograph it. Whoever has the sheet **and** a copy of the project or a backup can read the project.

**Test the Words...** on the same page tells you whether the words on your paper are right.

### 5.3 Let your other devices into the project

1. On the other device, press the button **Live Sync**, choose **Join a Project...**, choose the project, and press **Join**.
2. A device that opens the project already asks you whether the other one may open it. Say that it is **one of my own devices**, and press **Allow**.
3. If the two devices have never been paired with each other, both show six digits first. Press **Codes Match** on both only if they are the same.

The new device opens this project from now on, and no other one. None of your devices is at hand? Choose **Type the Six Words...** on the new one, and type the words of the project's sheet.

### 5.4 Somebody else in your project

It is the same as in 5.3, but say that it is **somebody else's device**. It can then let in nobody else, unless you tick **It may let in others**.

**File > Options > Encryption > Devices...** shows who can open the project. **Remove...** takes the access away; what that device has read or copied before stays on it.

### 5.5 A project that is on the server already

It has to come off the server first, because the copies there and on your other devices were made without encryption.

1. Switch on all devices that have the project, and open it on each of them. Wait until the button **Live Sync** says **Everything sent** or **Up to date** everywhere.
2. On the server's page, press **Transfer Hosting...** for this project, and choose the device on which you want to encrypt it.
3. On this device, press the button **Live Sync**, choose **Hosted Projects...**, and set the server to **None** under **Access**. A little later, the project is gone from the server's page.
4. Choose **Stop Sharing** in the menu of the same button. Your other devices keep their copies as projects of their own. (A device that was not connected at this moment does not know about it: choose **Leave** there.)
5. Encrypt the project as in 5.1.
6. Set up the locks of the server (chapter 6), and put the project on the server again (6.4).
7. On your other devices, join the project again (5.3).

**The old copies are not encrypted, and nothing deletes them for you.** When you see that the new, encrypted project is complete on every device, delete the old ones by hand: the old project on each of your other devices, and on the NAS the old backups of this project in the folder `backups` and its old copy in `data/projects`. Stop the container for the last one. The folders there have long numbers as names; the project with its title is inside.

### 5.6 A project from before 0.113

It opens as before, with your one key and its passphrase, and you can leave it like that. To give it a key and a sheet of its own, open it on the device that has your key, choose **File > Options > Encryption**, and press **Change Over...**. That works while the project is on the server, too. All its devices have to be on for it, with {{APP}} 0.113 or newer.

{{APP}} puts a complete copy of the old version aside first, and makes a backup. Afterward it shows how many documents and words there were before and are now. Look at a few of your texts, and then press **Delete the Old Version...** on the same page; the server's page has the same button for its own copy.

**Keep the USB stick and the paper with your old recovery passphrase** for as long as you keep backups from before the change: only the old keys open them.

## 6. The locks of the server

### 6.1 Which locks to choose

The server has to read a project in order to host it, so it is let into your encrypted projects like a device, with a key of its own. It keeps that key locked up, and it can open the lock only while something is there that is **not on the NAS**. You choose what that is:

| Lock | What has to be there | Good to know |
|:---|:---|:---|
| **Your own devices** | Any one of the devices that you tick on the server's page, once after every start of the server | Nothing to buy, and none of your devices has to stay on. After a power cut the server waits until you start {{APP}} on one of them, and that can be the tablet. |
| **A key file on another device** | A small file in a folder of another device: a router with a USB stick, a second NAS, a PC that is always on | The server looks once a minute. When the file is gone for ten minutes, the encrypted projects are closed. |
| **A token (ESP32)** | A small board on a USB charger, anywhere in your home network | As the key file, and nobody has to know that it exists. You make it yourself (chapter 7). |

**If you choose more than one, all of them have to be there.** That is safer, but each one more is also one more thing that can be missing. With several tokens one of them is enough; the others are spare ones.

Which one? **Your own devices** alone is a good beginning. If the server should open by itself after a power cut, take the token or the key file instead. If you want both, "something at home" and "me", take the token and your own devices.

The locks protect a NAS that is switched off, stolen, or copied. They do not protect against somebody who gets into the running NAS while the locks are open.

### 6.2 If you want a key file

1. Choose a device in your home network that is **not** this NAS, and make a shared folder on it. If the device can have users, make one for this folder only, with the right to read and nothing more: the name and the password for it lie readable on the NAS.
2. On the server's page, press **Set Up Locks...** and tick **A key file on another device**. Press **Download a New Key File**.
3. Put the file into the shared folder, unchanged. Keep a second copy in a safe place, away from the NAS.
4. Under **Address of the file**, type where it is, for example `\\192.168.1.1\folder\quillbinder-key.txt` for a shared folder of Windows, a NAS, or a router, or `http://192.168.1.1/quillbinder-key.txt`. Type the user name and the password if the folder needs them.

### 6.3 Set up the locks

1. Start {{APP}} on each device that should work with your encrypted projects. It has to be let in (3.1).
2. On the server's page, under **Encrypted Projects**, press **Set Up Locks...**.
3. Tick the locks you want. **Your own devices** is ticked at first; take the tick away if you do not want this lock.
4. For the key file, see 6.2. For the token, see chapter 7: it has to be paired on this page, with **Look for a Token**.
5. Under **Your devices**, tick **every device** that may open the locks: the PC, the laptop, and the tablet. Each one does it with its own key. If a device cannot be ticked yet, the page says why; mostly it helps to look at the page **File > Options > Live Sync** on that device and to press **Start Now** there if you see this button.
6. Press **Set Up the Locks**. The server looks at the key file and asks the token once, and then says that the locks are set up and open.

**A device without a tick** cannot open the locks. It can still write in an encrypted project when one of your devices has let it in there (5.3). You can change the ticks at any time with **Change the Locks...** (6.8).

**Projects that were encrypted before 0.113,** and that you have not changed over (5.6), are for the ticked devices alone. When you change the ticks, the server encrypts them once more.

### 6.4 Put an encrypted project on the server

This is the same as in 3.2: open the project, press the button **Live Sync**, and choose **Put on the Server...**. The server gets the key of this one project, and nothing has to be encrypted anew. The project stays encrypted on your devices and on the NAS. (With a project from before 0.113, {{APP}} first encrypts every file for the server's key as well, which takes a while with many pictures, sounds, or videos.)

On the other devices, choose **Join a Project...**. The first time, one of your devices that already open the project asks you whether you allow it (5.3). In the lists of devices, the server now appears a second time, with "(encrypted)" behind its name. That is right.

### 6.5 What happens while the locks are closed

The server cannot read the encrypted projects then, and leaves them alone. You can go on writing on your devices, and they keep each other up to date. When the locks are open again, the server catches up by itself. Its page says which lock is missing. Projects that are not encrypted are not touched by any of this.

### 6.6 On the road, with the PC switched off

None of your devices has to stay on for the others. You can switch the PC off, take the tablet with you, and write there:

- **With a VPN to your home** (many routers offer one, and so do most NAS systems), the tablet reaches the server as if it were at home. If the locks have closed in the meantime, for example after a power cut, the tablet asks you, and you tap **Allow**.
- **Without a VPN**, the tablet writes in its own copy. What you wrote goes to the server as soon as you are at home again.

Never open the ports of the server in your router. A VPN is the way in from outside.

### 6.7 If you set up the locks with 0.112.0

Those locks know one key only. They work as before after the update. So that your other devices can open them, too, press **Change the Locks...** once, tick the devices, and press **Change the Locks**.

### 6.8 Change the locks

1. On the server's page, press **Change the Locks...**. The locks have to be open for it.
2. Change what you want, and press **Change the Locks** at the end of that page.
3. The page now waits for a yes. Go to one of the devices that the locks allow **so far**: {{APP}} asks there. Read which devices are new, and press **Allow** if you have just done this yourself.

The yes is there since 0.115.0. Before, the password of the page was enough: somebody who knew it could let in a device of their own and open the locks with it. If a question comes up that you did not cause, press **Don't Allow**, and set another password for the page (2.3).

{{APP}} has to run on the device that you ask, with Live Sync switched on, and it has to be 0.115 or newer. The page says so when a version is too old.

## 7. The token: a small board as a lock

### 7.1 What to buy

A board with the chip **ESP32-C3**. The program is set for the small boards that are sold as "ESP32-C3 Super Mini"; they cost a few euros, often three in a pack. That is a good number: one is in use, and one is a spare. The board needs a USB cable that carries data (some cables only charge) and a USB charger. It only knows Wi-Fi with 2.4 GHz, which nearly every router offers beside the faster one. A guest Wi-Fi does not work.

### 7.2 Put the program on the board

You do this once for each board, on a computer with Windows or Linux. Nothing has to be written or changed in the program.

1. Download the **Arduino IDE** from [arduino.cc](https://www.arduino.cc/en/software) and install it. It is free.
2. In the Arduino IDE, choose **Tools > Board > Boards Manager...**, and search for *esp32*. Install **esp32 by Espressif Systems**, version 3.3 or newer. This is a large download and takes some minutes.
3. If the list only shows an older version, choose **File > Preferences**, put this address into the field **Additional Boards Manager URLs**, and search again: `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
4. [Copy the Token's Program](qb-copy:sketch) here. In the Arduino IDE, choose **File > New Sketch**, delete everything in it, and paste. ([Save the Token's Program...](qb-save:sketch) writes it into a file instead: `quillbinder-token.ino`.)
5. Connect the board to the computer. Under **Tools**, choose the board **ESP32C3 Dev Module** (**Board > esp32**), then **USB CDC On Boot: Enabled**, and under **Port** the port that appears when you plug in the board.
6. Press **Upload** (the arrow at the top left). At the end, the lower part of the window says that everything was written.

**If the upload does not begin:** pull the cable out, hold the button **BOOT** on the board while you plug it in again, let go, and press **Upload** once more. Press the button **RST** when it is done.

**If Linux says that the port cannot be opened:** type `sudo usermod -a -G dialout $USER` in a terminal, and restart the computer.

### 7.3 Bring the board into your Wi-Fi

Without a Wi-Fi of its owner, the board opens a small Wi-Fi of its own, with a page on which you choose yours. Its light is on then, with a short gap every second.

1. On your phone or your computer, open the list of Wi-Fi networks and choose **Quillbinder Token** followed by the name of the board, for example *Quillbinder Token 3F-A2*. The password is `quillbinder`.
2. A page opens by itself after a few seconds. If it does not, open `http://192.168.4.1` in a browser. Your phone may say that this Wi-Fi has no internet; stay in it, and switch mobile data off for that moment if the page does not come.
3. Choose the Wi-Fi of the home network that your NAS is in, type its password, and press **Connect**. If it is not in the list, move the board closer to the router and press **Look Again**, or type its name.
4. Within half a minute the page says whether the board got in. If it did not, check the password and try again. If the page goes away meanwhile, look at the light: slowly on and off means that it has worked.
5. The board's own Wi-Fi is switched off half a minute later, nobody can open the page any more, and your phone goes back to your Wi-Fi. The light now goes slowly on and off: the board waits for its server.

Now put the board on a USB charger, at a place where nobody looks for it, and **not beside the NAS:** a thief who takes both has both.

### 7.4 Pair it with the server

1. On the server's page, press **Set Up Locks...** (later: **Change the Locks...**), and tick **A token (ESP32)**.
2. Press **Look for a Token**.
3. Within two minutes, press the button **BOOT** on the board, **briefly**. Its light blinks quickly.
4. After a few seconds, the page shows the token with its name, and the light stays on for five seconds.
5. Press **Set Up the Locks** (later: **Change the Locks**). Only then does it count.

If the token is not found, type its address into the field below; your router shows it in its list of devices. Then look once more.

**A spare token:** press **Look for a Spare Token** on the same page, and do the same with the second board. Put it into a drawer. When the first one breaks, plug in the second one, and the lock opens.

### 7.5 What the light says

| Light | What it means |
|:---|:---|
| on, with a short gap every second | The board's own Wi-Fi is open, and waits for you (7.3). |
| two short flashes every second | It cannot get into your Wi-Fi: is the router on, is it too far away, was the password changed? |
| slowly on and off | It is in your Wi-Fi and is not paired with a server yet (7.4). |
| blinks quickly | You pressed BOOT; a server can pair with it for two minutes. |
| on for five seconds | It has just been paired. |
| off, with a short flash once a minute | All is well: the server is asking, and the token answers. |

### 7.6 The button BOOT

| Press | What happens |
|:---|:---|
| briefly | It can be paired for two minutes. |
| five seconds, until the light goes on; then let go | The board's own Wi-Fi opens again for ten minutes (7.3), for example after you bought a new router. The token stays paired, and it keeps the old Wi-Fi until another one has worked. |
| ten seconds, until the light goes out again | The token becomes new. It forgets the Wi-Fi, its server, and its secret number. No server can open its lock with it after that. |

Your Wi-Fi's password is stored on the board. Somebody who has the board and the right tools can read it. Hold **BOOT** for ten seconds before you give a board away. The password `quillbinder` is the same for every token, and it counts only in the minutes in which you set one up.

## 8. Try it before you rely on it

Take a project that you made for this, not your novel.

1. **Is it on the server?** Write a sentence on one device, and look for it on the other one.
2. **Does the lock close?** Pull out the token, or take the key file away. After ten to eleven minutes, the server's page says that the encrypted projects are closed. You can go on writing on your device.
3. **Does it open again?** Plug the token in again, or put the file back. Within one or two minutes, the page says that they are open.
4. **What happens after a power cut?** Restart the container in the Docker app (**Container**, `quillbinder-server`, restart). With the token or the key file, the server opens by itself; with **Your own devices**, one of the devices that you ticked has to run {{APP}} for a moment. Try it with the tablet alone, with the PC switched off.
5. **Can you get your text back?** Copy a backup from the NAS to your computer, restore it, and open it. For an encrypted one, try it on a device that has no access to the project: {{APP}} then asks for the six words of its sheet.
6. **Does the paper work?** Take the sheet, open **File > Options > Encryption**, choose the project in the list, press **Test the Words...**, and type the six words. It is better to find a mistake now.

## 9. When something is lost

| What is gone | What to do |
|:---|:---|
| The token broke, and you have a spare | Plug in the spare one. Then buy a new spare. |
| The only token, or the key file for good | On the server's page, press **Emergency Opening...** and **Ask My Devices**. On one of the devices that you ticked, press **Allow**. The server is open until it starts the next time. Set up new locks in that time, with **Change the Locks...**. |
| The token was stolen | On the server's page, open **Change the Locks...**, press **Take Off the List** for it, and press **Change the Locks**. Change the password of your Wi-Fi as well. |
| The NAS was stolen | Delete the key file, hold **BOOT** on every token for ten seconds, and remove the server on each device (**File > Options > Live Sync**, choose it, **Remove**). Your devices have complete copies, and you can go on writing. Projects that were **not** encrypted can be read by the thief. |
| The NAS broke | Nothing of your text is lost: your devices have complete copies and go on without the server. If the two folders can still be read, copy them to the new NAS and start the server there with the same compose text. If not, set up a new server (chapter 2), remove the old one on each device, let the devices in, and put the projects on it again. |
| One of your devices was stolen | On the server's page, press **Remove...** for this device. Then open **Change the Locks...**, and press **Change the Locks** at the end of that page: its key opens no lock there any more. On one of your other devices, take its access to each encrypted project away (**File > Options > Encryption > Devices...**, **Remove...**), and remove it under **File > Options > Live Sync**. |
| Every device that the locks allow | On the server's page, open **No Allowed Device Is Left...**, and press **Set the Projects Aside**. Nothing is deleted. Then set up new locks with the devices that you have now. On each of them, remove the server (**File > Options > Live Sync**, **Remove**), pair it again, and put your encrypted projects on it once more. A project that is on none of them comes back out of its newest backup, with the six words of its sheet. |
| The recovery sheet of a project, or somebody has seen it | On a device that opens the project: **File > Options > Encryption > New Recovery Words...**, and write the new sheet. The old words open none of the backups made from then on. |
| All your devices | The six words open every backup, on any computer: **File > Back Up > Restore From Backup...**, **Another Backup File...**. |
| All your devices and the sheet | Nobody can open the encrypted text any more. This is why the paper matters. |

Press **Allow** for an Emergency Opening, or for other locks, only if you have just asked for it yourself.

## 10. When something does not work

**The server's page does not open.**

- Is the container running (Docker app, **Container**)? If it stops again and again, its **Log** says why.
- Does the address begin with `http://` (not `https://`) and end with `:50575`?
- Is your device in the same network, and not in the guest Wi-Fi?

**The container does not start.** The usual reasons: a folder in the compose text does not exist or is misspelled; the spaces at the beginning of a line were changed; the password is shorter than 8 characters or contains `$`, `"`, or `\`.

**The server does not appear in the list of Pair a Device.** Use **Connect by Address...** and type the address of the NAS. If the NAS has a firewall, it has to let these ports in from your home network:

| Port | For |
|:---|:---|
| 50573, TCP | the projects |
| 50577, TCP | the encrypted projects |
| 5353, UDP | finding the server |
| 50575, TCP | the server's page |
| 50578, UDP | the answers of the token |

**"Put on the Server..." is gray.** Live Sync has to be on, a server has to be paired with this device, and the project must not be hosted by another device.

**The encrypted projects stay closed.** The page says under **Encrypted Projects** which lock is missing. For **Your own devices**, it names the devices: start {{APP}} on any one of them, in your home network, and press **Start Now** on the page **File > Options > Live Sync** if you see this button.

**The locks are not changed.** The page waits for a yes on one of the devices that the locks allow so far (6.8), and it says of each one what it does. If a device asks nothing within a minute, press **Start Now** there on the page **File > Options > Live Sync**, if you see this button. If none of these devices is left, see chapter 9.

**A joined project does not open any more.** {{APP}} offers **Join a Project...** then. Choose the project in the list, press **Leave...**, and join it once more.

**A device does not list the encrypted projects.** Look at the server's page first: they are listed only while the locks are open. {{APP}} on the device has to be 0.113 or newer. A project from before 0.113 that you have not changed over needs a tick for the device (6.3).

**A device waits to be let into an encrypted project.** Start {{APP}} on a device that opens the project already: the question comes up there. If you closed it, you find it in the menu of the button **Live Sync**, under **Access to Projects...**. If no such device is at hand, choose **Type the Six Words...** on the new one.

**The key file is not found.** Open the same address on a computer, with the same user name. If you can see the file there, look at the message on the server's page: it says whether the device does not answer, the password is wrong, or the file is not there.

**The token is not found.** Look at its light (7.5). If it goes slowly on and off, it is in the Wi-Fi: type its address on the page. Some routers keep Wi-Fi and cable devices apart; the token has to be reachable from the NAS.

**A device says that the versions do not fit.** Bring the server and all devices to the same first two numbers (chapter 4).

## 11. What was tried, and what was not

By 2026-12-29, this was tried on a real UGREEN NAS with a real board: starting the server, the token's own page for the Wi-Fi (7.3), pairing the token, putting an encrypted project on the server, its closing ten minutes after the token was pulled out, and its opening after the token was plugged in again. Not tried on real devices yet: spare tokens, and a restart of the server while the token is there; they were tried in a test setup only. The same is true of the new keys of 0.113 (chapter 5) and of the tablet alone with the server (6.6). Other makes of NAS and other boards were not tried at all.
