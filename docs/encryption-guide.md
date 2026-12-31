# Encryption of Projects

Encryption locks your texts, so that nobody who gets hold of your laptop, your tablet, or a backup can read them. This page explains in plain words how that works, and how you get your texts out again: with {{APP}}, and, if it has to be, without it.

| You want... | Read |
|:---|:---|
| a copy of an encrypted project that everybody can read | chapter 1 |
| to know what encryption does, and what it does not do | chapter 2 |
| to encrypt a project | chapter 3 |
| to know what to do when a device or the paper is lost | chapter 4 |
| to open your texts without {{APP}} | chapter 5 |

## 1. Decrypt a project

[Decrypt a Project...](qb-do:decrypt)

This makes a copy of an encrypted project, or of an encrypted backup, that everybody can read. The project itself stays encrypted, and nothing in it changes.

1. **The project.** Choose its folder, or a backup of it. {{APP}} searches through the files by itself. A backup that came to a tablet from another device mostly lies in the folder *Download*. You can also choose a folder that holds several projects or backups, and then pick one from the list.
2. **What opens it.** On a device that has access to the project, there is nothing to type. On any other device, {{APP}} asks for the **six words** of the project's recovery sheet. For a project that was encrypted before version 0.113, it asks for your key file and its passphrase instead.
3. **Where the copy goes.** Choose any folder outside of the project. The copy is a new folder there, with "(decrypted)" in its name.

At the end you can open the copy at once. It is an ordinary project: {{APP}} opens it on every device, without any key. If a file is damaged and cannot be decrypted, the program names it, and all the others are in the copy.

**Whoever finds the copy can read it.** Delete it when you do not need it any more, and do not put it into a folder that a cloud service copies.

To end the encryption of a project for good, you do not need a copy: open the project, remove the tick at **Encrypted project** under **File > Options > Encryption**, and press **OK**. That works while the project is not shared by Live Sync.

## 2. What encryption does

**It locks every file of the project,** each on its own: texts, notes, pictures, and the names of your chapters. The backups are locked as well. Without a key they are only noise, for thieves and for the makers of {{APP}} alike.

**Every project has a key of its own.** Whoever can open one of your projects cannot open the others by it. You never see this key and never have to copy it: your devices keep it, each in its own system's safe place for passwords, and hand it on when you allow one more device.

**Every project has a recovery sheet of its own:** a sheet of paper with a number and six words. The six words open the project and its backups on any device, even when all your devices are gone.

**What it does not do**

- It does not protect a project from somebody who sits at your device while {{APP}} can open it. Lock your screen, and protect your device with a password.
- The names of the project's folder and of its files are not locked. Do not write a secret into the name of a project.
- What you print, compile, or export is not encrypted.
- A device that had access has perhaps read or copied the text already. Taking its access away protects only what you write from then on.

## 3. Encrypt a project

1. Open the project, then **File > Options > Encryption**. Tick **Encrypted project**, and press **OK**.
2. The recovery sheet appears. Write the number and the six words on paper by hand. (On a computer it can also be printed.) They are shown only this once, and {{APP}} keeps them nowhere.
3. Press **I Have the Words on Paper** and type the two words that are asked for. Only then is the project encrypted.

**Keep the paper where you keep other important papers,** not beside the tablet or the computer, and do not photograph it. If you like, keep a second one somewhere else. **There is no back door:** when all your devices and the sheet are lost, the text is lost as well.

**Your other devices:** choose **Join a Project...** there, in the menu of the button **Live Sync**. A device that has access asks you whether you allow it. **Devices...** on the page **Encryption** shows who has access, and takes it away again.

**Projects from before version 0.113** open as before, with your one key for everything. **Change Over...** on the same page gives such a project a key and a sheet of its own. A backup and the old version stay until you have seen that everything is there.

## 4. When something is lost

| What happened | What you do |
|:---|:---|
| A device is broken | Nothing is lost while another device has access. On the new device, choose **Join a Project...** and allow it on the other one. |
| A device was stolen | On one of your other devices: **File > Options > Encryption > Devices...**, choose the stolen one, press **Remove...** and confirm it. |
| All devices are gone, but you have a backup and the paper | Install {{APP}} on any tablet or computer, choose **File > Back Up > Restore From Backup...**, press **Another Backup File...**, and type the six words. |
| The paper is gone, or somebody has seen it | On a device that has access: **File > Options > Encryption > New Recovery Words...** gives the project a new sheet. The old words open none of the backups that you make from then on, but they still open the older ones. |
| You are not sure that the paper is right | **Test the Words...** on the same page says so. Nothing changes by it. |
| The paper and all devices are gone | Nobody can open the project any more. We cannot do it either. |

Try your sheet once a year, for example by making a decrypted copy of a backup (chapter 1) and deleting it again.

## 5. Without {{APP}}

You do not depend on this program. The files are locked in the format OpenPGP, which many programs know and which has been public for decades. If {{APP}} should not exist any more one day, somebody who knows computers can open your project with your six words. Show them this chapter, or the file README.txt that lies in every encrypted backup and says the same.

You need a computer with the program GnuPG: copy the backup, or the project's folder, from the tablet to it first. On Windows it comes with **Gpg4win** (gpg4win.org). On most Linux systems it is there already. Commands are typed or pasted into the window **PowerShell** on Windows, and into a terminal on Linux.

**The password is the six words.** GnuPG and Kleopatra ask for a "password" or a "passphrase", in a window that looks the same for every kind of password. Type the six words of the recovery sheet there: all in one line, in small letters, with one space between them, like this: *word word word word word word*.

### 5.1 A backup

1. Unpack the ZIP file of the backup. It holds three files: README.txt, recovery-key-locked.asc, and backup.zip.gpg.
2. `gpg --import recovery-key-locked.asc` (here it asks for the password: the six words); in Kleopatra: *File > Import...*
3. `gpg --output backup.zip --decrypt backup.zip.gpg`; in Kleopatra: *File > Decrypt/Verify...*
4. Unpack backup.zip. It holds the project's folder. The files in it are locked, too, each on its own; the next part opens them all at once.

### 5.2 A whole project

These commands decrypt all files of a project into a new folder. Change the two folders at the beginning, then paste everything into the window at once. They ask for the password, the six words again, unless you have typed them already.

**On Windows** ([Copy the Commands for Windows](qb-copy:windows)):

```
{{WINDOWS}}
```

**On Linux** ([Copy the Commands for Linux](qb-copy:linux)):

```
{{LINUX}}
```

A project from before version 0.113 has no folder "keys". Before you run the commands, import the file my-key-secret.asc from your folder *Quillbinder Keys*, with `gpg --import`, and type the passphrase of your key where a passphrase is asked for.

### 5.3 Which file holds which text

In the new folder, open **contents-by-title.txt** with a text editor. It lists the documents of the project in their order, and says in which file each one is. The texts themselves are in the folder **content**, in files called text.md: ordinary text with a few signs for headings, bold, and italics, which every text editor opens.
