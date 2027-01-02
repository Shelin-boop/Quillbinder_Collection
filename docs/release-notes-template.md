<!-- INTERNAL TEMPLATE: do not publish until all listed functions are verified and placeholders replaced. -->
# Quillbinder for Windows — VERSION

**Your story. Your writing studio.** A free, open-source writing studio for novels and other long-form texts.

## [⬇ Download Quillbinder for Windows — full installer (.exe)](FULL_INSTALLER_URL)

Windows 11 · 64-bit · English / German · INSTALLER_SIZE

Download the single setup file, open it and follow the installation instructions. AI models and voices can be downloaded separately in the program if you want to use them. No account or mandatory online activation.

**Using a test build with the same version number?** Download and run the full installer above. The update checker only offers versions with a higher number.

**Do you share projects with Live Sync?** Update all your devices. An encrypted project with a key of its own needs 0.113 or newer on every device, and on your NAS server; all other projects work with 0.112 as before. A device with 0.110 or older is refused with a message, keeps what it has, and takes part again after its update.

**Do you have encrypted projects from an earlier version?** They open as before. **Change Over...** under **File > Options > Encryption** gives such a project a key and a recovery sheet of its own. A backup is made first, and the old version stays until you delete it.

[Deutsch](#deutsch) · [Quick Start Guide](https://github.com/Shelin-boop/Quillbinder_Collection/blob/windows/main/docs/quick-start.md)

## Everything for your book

### Plan your story

- **Organize your book:** Use the Binder to arrange chapters and scenes, with icons, labels, status, collections and control over what goes into the finished book.
- **See the big picture:** Switch between the Corkboard, Outliner and Combined Text, with filters to focus on what matters.
- **Build your story world:** Create mind maps for individual documents and object sheets for characters, places and things. Automatically map your Binder, link notes to documents and model story logic with AND, OR, XOR and NOT conditions.
- **Carry your world through a series:** Every book of a series can share its characters, places and things. Change a sheet in one book, and the others take it over. What is different in one book, such as a new scar, stands in a line of its own.
- **Explore your story arc:** Visualize tension across your manuscript with the Story Arc Analyzer's two analysis methods. Use the results as guidance, not as instructions for writing your story.
- **Keep every thread in hand:** Three tables show your whole book at a glance. Who Appears Where finds your characters and places in the text and marks who has been missing for long. The Plot Grid keeps every plot line beside your scenes. The Story Timeline puts the scenes in the order in which they happen and tells you when somebody is in two places at once.
- **Give your project structure:** Use keywords, custom metadata, section types and reusable document and project templates.

### Write and revise

- **Make the text your own:** Format text with styles, rulers, visible formatting marks, tables, pictures with captions and links. Documents are stored as Markdown or RTF.
- **Keep ideas at hand:** Add comments, footnotes, annotations, sticky notes and bookmarks. Use the Scratch Pad and Name Generator for ideas and references.
- **Work the way you like:** Use page view, zoom, typewriter scrolling, focus mode and full screen. Split the editor, add copyholders to see up to four documents, or open Quick Reference panels. Use the compact touch-friendly interface where applicable.
- **Find and improve your writing:** Check spelling while typing, search quickly or across your project, replace text, find formatting, and move between highlighted search hits.
- **Read your book as finished pages:** The Revision Pass shows your book as it would be printed. Mark passages with a pen, the mouse or a finger, and every mark becomes an item on a to-do list that takes you through the text.
- **Track progress and write scripts:** Set word targets, view text statistics, keep snapshots and use scriptwriting layouts for film, stage and comics. Play audio and video references in the Binder.

### Bring your book to life

- **Create a finished manuscript:** Compile your work to Word, PDF, EPUB, ODT or Markdown, using compile formats to control the result. Export and print your work.
- **Bring existing work with you:** Import modern and older Word documents, LibreOffice files, Markdown and web pages. Import Scrivener 3 projects or work directly in Scrivener format.
- **Work with your editor:** Use Compare and Transfer to review a returned manuscript and choose which revisions to bring into your own work.

### Protect your work

- **Save and recover:** Autosave, snapshots and backups when closing a project help protect your work. The newest 25 backups are kept, and the last one of each day for 30 days. A project shared with Live Sync is also backed up every hour when something was changed. Check and Clean Up compares your project with its snapshots and backups and lists every passage that stands only in an old copy. If you want, it keeps these passages in the project and puts old backups and unused files aside. You can undo that for 30 days.
- **Keep private writing private:** Choose standard OpenPGP encryption (AES-256) for Quillbinder-format projects and backups. Every project that you encrypt gets a key of its own. Your devices keep it and hand it on when you allow one more device. The project also gets a recovery sheet of its own: six words on paper that open the project and its backups, even when all your devices are gone. The program can make a decrypted copy of a project or backup for you. With the six words this also works without Quillbinder, using compatible OpenPGP tools such as GnuPG, which comes with Gpg4win. When such a tool asks for a password, type the six words.
- **Stay in control:** Work offline without mandatory accounts or online activation. Enable internet functions only when you want them.

### Optional AI, on your own computer

- **Listen to your manuscript:** Read Aloud offers Qwen3-TTS, Pocket TTS and Phonon, voice settings and presets, with sentence loudness normalization.
- **Speak or write by hand:** Record speech and transcribe it afterwards. Use handwriting recognition in the editor, inspector or both; it can learn your handwriting.
- **Get language assistance:** Translation Helper supports translations and spelling and grammar checks in supported text languages.
- **Control resources:** Download AI models separately when wanted. Set memory limits, unload unused models and use energy-saving mode and battery warnings. The core writing studio works without AI.

### Write together, or on your own devices

- **Your own sync service:** Keep projects in a folder synchronized by your own service, such as OneDrive, Dropbox, Nextcloud or Syncthing. Quillbinder detects conflicting changes, warns about open projects and preserves conflicting versions where possible; it does not transfer these folder files itself. Close the project and let the sync service finish before switching devices. A project that you share with Live Sync can lie in such a folder, too.
- **Live Sync:** For live collaboration, Quillbinder also supports its own direct, encrypted device-to-device synchronization. Pair devices on the local network; internet invitations require a connection server such as quillbinder.net or your own server. The server helps devices find each other; project data travels directly between devices. A direct connection must be possible. Without a connection every device can go on writing: when the devices meet again, the changes are brought together, and you are asked when the same thing was changed on two of them. The fonts of a project can travel along.
- **Collaborate without losing track:** Use document editing locks, Ask to Edit and Co-Op for live writing together. Host failover and recovery drafts help if a device disconnects.
- **Host it yourself:** An installation script is available for running your own sync server. Quillbinder Server, a Docker container for a NAS with an Intel or AMD processor, can host your shared projects all day and make their backups. It is the main host of every project that you put on it: when it was off, it gets the project back by itself. Encrypted projects can go there, too: they stay encrypted on the server, which can read them only while the locks you chose are open: your own devices, a key file on another device of your home network, or a token, a small ESP32 board that you set up yourself. A guide in the program leads you through it step by step.

### Make Quillbinder yours

- **Personalize the workspace:** English and German interface, themes, profiles, layouts, custom and movable horizontal or vertical toolbars, keyboard shortcuts and per-device toolbar positions. Compile formats and themes are localized.
- **Learn as you go:** Get started with the Welcome project, which has a page for every function and a small story to try it on, the Quick Start Guide and the user manual. Use the Add-on Manager, update checks with separate security updates, crash reports and Windows uninstaller.

## Deutsch

**Deine Geschichte. Dein Schreibstudio.** Kostenloses, quelloffenes Schreibstudio für Romane und andere lange Texte.

## [⬇ Quillbinder für Windows herunterladen — Vollversion (.exe)](FULL_INSTALLER_URL)

Windows 11 · 64 Bit · Deutsch / Englisch · INSTALLER_SIZE

Lade die Setup-Datei herunter, öffne sie und folge den Installationsanweisungen. KI-Modelle und Stimmen kannst du bei Bedarf separat im Programm herunterladen. Kein Konto und keine verpflichtende Online-Aktivierung.

**Nutzt du eine Testversion mit derselben Versionsnummer?** Lade die oben verlinkte Vollversion herunter und starte die Installation. Die Update-Suche bietet nur Versionen mit einer höheren Nummer an.

**Teilst du Projekte mit Live Sync?** Aktualisiere alle deine Geräte. Ein verschlüsseltes Projekt mit eigenem Schlüssel braucht 0.113 oder neuer auf jedem Gerät und auf deinem NAS-Server; alle anderen Projekte gehen mit 0.112 wie bisher. Ein Gerät mit 0.110 oder älter wird mit einer Meldung abgewiesen, behält, was es hat, und nimmt nach dem Aktualisieren wieder teil.

**Hast du verschlüsselte Projekte aus einer früheren Version?** Sie öffnen sich wie bisher. **Umstellen...** unter **Datei > Einstellungen > Verschlüsselung** gibt einem solchen Projekt einen eigenen Schlüssel und ein eigenes Wiederherstellungsblatt. Vorher wird eine Sicherung gemacht, und die alte Fassung bleibt, bis du sie löschst.

### Plane deine Geschichte

- **Organisiere dein Buch:** Ordne Kapitel und Szenen im Binder, mit Symbolen, Markierungen, Status, Sammlungen und Auswahl der Inhalte für das fertige Buch.
- **Behalte den Überblick:** Wechsle zwischen Pinnwand, Gliederung und kombiniertem Text. Filter helfen dir, dich auf das Wesentliche zu konzentrieren.
- **Entwickle deine Geschichtenwelt:** Erstelle Mindmaps für einzelne Dokumente und Objektblätter für Figuren, Orte und Dinge. Bilde den Binder automatisch ab, verknüpfe Notizen mit Dokumenten und modelliere Handlungslogik mit UND, ODER, XOR und NICHT.
- **Nimm deine Welt durch eine Buchreihe mit:** Die Bücher einer Reihe können sich Figuren, Orte und Dinge teilen. Ändere ein Blatt in einem Buch, und die anderen übernehmen es. Was nur in einem Buch anders ist, etwa eine neue Narbe, steht in einer eigenen Zeile.
- **Untersuche den Spannungsbogen:** Visualisiere die Spannung deines Manuskripts mit den zwei Analysemethoden des Story Arc Analyzer. Nutze die Ergebnisse als Orientierung, nicht als Vorgabe für deine Geschichte.
- **Behalte alle Fäden in der Hand:** Drei Tabellen zeigen dein ganzes Buch auf einen Blick. „Wer kommt wo vor“ findet deine Figuren und Orte im Text und markiert, wer lange fehlt. Das Handlungsraster hält jeden Handlungsstrang neben deinen Szenen fest. Die Zeitleiste der Geschichte ordnet die Szenen so, wie sie geschehen, und sagt dir, wenn jemand an zwei Orten zugleich ist.
- **Gib deinem Projekt Struktur:** Nutze Stichwörter, eigene Metadaten, Abschnittstypen und wiederverwendbare Dokument- und Projektvorlagen.

### Schreiben und überarbeiten

- **Gestalte deinen Text:** Formatiere Texte mit Stilen, Linealen, sichtbaren Formatierungszeichen, Tabellen, Bildern mit Beschriftungen und Links. Dokumente werden als Markdown oder RTF gespeichert.
- **Halte Ideen fest:** Ergänze Kommentare, Fußnoten, Anmerkungen, Haftnotizen und Lesezeichen. Nutze Notizblock und Namensgenerator für Ideen und Referenzen.
- **Arbeite auf deine Weise:** Nutze Seitenansicht, Zoom, Schreibmaschinenmodus, Fokusmodus und Vollbild. Teile den Editor, zeige mit zusätzlichen Ansichten bis zu vier Dokumente an oder öffne Schnellreferenzen. Nutze bei Bedarf die kompakte, touchfreundliche Oberfläche.
- **Finde und verbessere deinen Text:** Prüfe die Rechtschreibung beim Schreiben, suche schnell oder im gesamten Projekt, ersetze Text, suche nach Formatierungen und wechsle zwischen hervorgehobenen Treffern.
- **Lies dein Buch als fertige Seiten:** Der Korrekturdurchgang zeigt dein Buch so, wie es gedruckt aussähe. Markiere Stellen mit Stift, Maus oder Finger: Jede Markierung wird zu einer Aufgabe in einer Liste, die dich durch den Text führt.
- **Verfolge deinen Fortschritt und schreibe Skripte:** Setze Wortziele, sieh Textstatistiken ein, speichere Momentaufnahmen und nutze Skriptformate für Film, Bühne und Comics. Spiele Audio- und Videoreferenzen im Binder ab.

### Mach ein Buch daraus

- **Erstelle ein fertiges Manuskript:** Kompiliere dein Werk als Word-, PDF-, EPUB-, ODT- oder Markdown-Datei. Bestimme das Ergebnis mit Ausgabeformaten. Exportiere und drucke dein Werk.
- **Übernimm vorhandene Texte:** Importiere moderne und ältere Word-Dokumente, LibreOffice-Dateien, Markdown und Webseiten. Importiere Scrivener-3-Projekte oder arbeite direkt im Scrivener-Format.
- **Arbeite mit deinem Lektorat:** Vergleiche ein zurückgesendetes Manuskript mit deinem Projekt und entscheide mit Compare and Transfer, welche Änderungen du übernehmen möchtest.

### Schütze dein Werk

- **Speichern und wiederherstellen:** Automatisches Speichern, Momentaufnahmen und Sicherungen beim Schließen eines Projekts helfen, dein Werk zu schützen. Die neuesten 25 Sicherungen bleiben erhalten, dazu 30 Tage lang die letzte jedes Tages. Ein mit Live Sync geteiltes Projekt wird außerdem stündlich gesichert, wenn sich etwas geändert hat. „Prüfen und aufräumen“ vergleicht dein Projekt mit seinen Momentaufnahmen und Sicherungen und zeigt jede Textstelle, die nur noch in einer alten Kopie steht. Auf Wunsch nimmt es diese Textstellen in das Projekt auf und legt alte Sicherungen und unbenutzte Dateien beiseite. Das lässt sich 30 Tage lang rückgängig machen.
- **Halte private Texte privat:** Verschlüssele Quillbinder-Projekte und Sicherungen auf Wunsch mit dem OpenPGP-Standard (AES-256). Jedes Projekt, das du verschlüsselst, bekommt einen eigenen Schlüssel. Deine Geräte bewahren ihn auf und geben ihn weiter, wenn du ein weiteres Gerät zulässt. Das Projekt bekommt auch ein eigenes Wiederherstellungsblatt: sechs Wörter auf Papier, die das Projekt und seine Sicherungen öffnen, auch wenn alle deine Geräte weg sind. Das Programm kann dir eine entschlüsselte Kopie eines Projekts oder einer Sicherung machen. Mit den sechs Wörtern geht das auch ohne Quillbinder, mit kompatiblen OpenPGP-Werkzeugen wie GnuPG, das bei Gpg4win dabei ist. Fragt ein solches Werkzeug nach einem Passwort, tippe die sechs Wörter ein.
- **Behalte die Kontrolle:** Arbeite offline ohne verpflichtende Konten oder Online-Aktivierung. Aktiviere Internetfunktionen nur, wenn du sie nutzen möchtest.

### Optionale KI auf deinem eigenen Rechner

- **Höre dein Manuskript:** Die Vorlesefunktion bietet Qwen3-TTS, Pocket TTS und Phonon, Stimmeinstellungen und Vorlagen sowie einen Lautstärkeausgleich zwischen Sätzen.
- **Sprich oder schreibe von Hand:** Nimm Sprache auf und transkribiere sie anschließend. Nutze Handschrifterkennung im Editor, Inspektor oder in beiden; sie kann deine Handschrift lernen.
- **Erhalte Sprachunterstützung:** Die Übersetzungshilfe unterstützt Übersetzungen sowie Rechtschreib- und Grammatikprüfungen in den unterstützten Textsprachen.
- **Kontrolliere den Ressourcenverbrauch:** Lade KI-Modelle bei Bedarf separat herunter. Begrenze den Speicherverbrauch, entlade ungenutzte Modelle und nutze Energiesparmodus und Akkuwarnungen. Das Schreibstudio funktioniert auch ohne KI.

### Schreibe gemeinsam oder auf deinen eigenen Geräten

- **Dein eigener Sync-Dienst:** Speichere Projekte in einem Ordner, den dein eigener Dienst synchronisiert, etwa OneDrive, Dropbox, Nextcloud oder Syncthing. Quillbinder erkennt Konflikte, warnt vor geöffneten Projekten und bewahrt Konfliktversionen nach Möglichkeit auf; die Ordnersynchronisierung übernimmt der externe Dienst. Schließe das Projekt und warte auf dessen vollständige Synchronisierung, bevor du das Gerät wechselst. Auch ein Projekt, das du mit Live Sync teilst, kann in einem solchen Ordner liegen.
- **Live Sync:** Für die Live-Zusammenarbeit unterstützt Quillbinder außerdem eine eigene direkte, verschlüsselte Synchronisierung zwischen Geräten. Kopple Geräte im lokalen Netzwerk; Einladungen über das Internet benötigen einen Verbindungsserver wie quillbinder.net oder einen eigenen Server. Der Server hilft den Geräten, einander zu finden; Projektdaten werden direkt zwischen den Geräten übertragen. Eine direkte Verbindung muss möglich sein. Ohne Verbindung kannst du auf jedem Gerät weiterschreiben: Treffen sich die Geräte wieder, werden die Änderungen zusammengeführt, und du wirst gefragt, wenn dasselbe auf zwei Geräten geändert wurde. Die Schriftarten eines Projekts können mitreisen.
- **Zusammenarbeiten ohne den Überblick zu verlieren:** Nutze Dokumentsperren, Bearbeitungsanfragen und Co-Op zum gemeinsamen Schreiben. Host-Übernahme und Wiederherstellungsentwürfe helfen bei Verbindungsabbrüchen.
- **Betreibe deinen eigenen Server:** Ein Installationsskript steht für den Betrieb eines eigenen Sync-Servers zur Verfügung. Quillbinder Server, ein Docker-Container für ein NAS mit Intel- oder AMD-Prozessor, kann deine geteilten Projekte den ganzen Tag hosten und sichern. Er ist der Haupt-Host jedes Projekts, das du auf ihn legst: War er aus, bekommt er das Projekt von selbst zurück. Auch verschlüsselte Projekte können dorthin: Sie bleiben auf dem Server verschlüsselt, und er kann sie nur lesen, solange die Schlösser offen sind, die du gewählt hast: deine eigenen Geräte, eine Schlüsseldatei auf einem anderen Gerät in deinem Heimnetz oder ein Token, eine kleine ESP32-Platine, die du selbst einrichtest. Eine Anleitung im Programm führt dich Schritt für Schritt hindurch.

### Mach Quillbinder zu deinem Schreibstudio

- **Gestalte deinen Arbeitsplatz:** Englische und deutsche Oberfläche, Designs, Profile, Layouts, eigene verschiebbare horizontale oder vertikale Werkzeugleisten, Tastenkürzel und gerätespezifische Positionen. Ausgabeformate und Designs sind lokalisiert.
- **Lerne beim Schreiben:** Starte mit dem Willkommensprojekt, das zu jeder Funktion eine Seite und eine kleine Geschichte zum Ausprobieren hat, mit der Kurzanleitung und dem Handbuch. Nutze Add-on-Verwaltung, Update-Prüfung mit separaten Sicherheitsupdates, Absturzberichte und Windows-Deinstallation.

---

[Signed checksums / Signierte Prüfsummen](CHECKSUM_URL) · [Source / Quellcode](https://github.com/Shelin-boop/Quillbinder_Collection) · [Report a problem / Problem melden](https://github.com/Shelin-boop/Quillbinder_Collection/issues/new?template=bug-report.yml)

Keep backups of your manuscripts. / Bewahre Sicherungskopien deiner Manuskripte auf.
