# Verschlüsselung von Projekten

Verschlüsselung schließt Ihre Texte ab, damit niemand sie lesen kann, dem Ihr Laptop, Ihr Tablet oder eine Sicherung in die Hände fällt. Diese Seite erklärt in einfachen Worten, wie das geht und wie Sie wieder an Ihre Texte kommen: mit {{APP}} und, wenn es sein muss, auch ohne.

| Sie möchten ... | Lesen Sie |
|:---|:---|
| eine Kopie eines verschlüsselten Projekts, die jeder lesen kann | Kapitel 1 |
| wissen, was Verschlüsselung leistet und was nicht | Kapitel 2 |
| ein Projekt verschlüsseln | Kapitel 3 |
| wissen, was zu tun ist, wenn ein Gerät oder das Blatt verloren geht | Kapitel 4 |
| Ihre Texte ohne {{APP}} öffnen | Kapitel 5 |

## 1. Ein Projekt entschlüsseln

[Ein Projekt entschlüsseln...](qb-do:decrypt)

Damit entsteht eine Kopie eines verschlüsselten Projekts oder einer verschlüsselten Sicherung, die jeder lesen kann. Das Projekt selbst bleibt verschlüsselt, und nichts darin ändert sich.

1. **Das Projekt.** Wählen Sie seinen Ordner oder eine Sicherung davon. {{APP}} sucht sich selbst durch die Dateien. Eine Sicherung, die von einem anderen Gerät auf ein Tablet gekommen ist, liegt meist im Ordner *Download*. Sie können auch einen Ordner wählen, in dem mehrere Projekte oder Sicherungen liegen, und dann eines aus der Liste nehmen.
2. **Was es öffnet.** Auf einem Gerät mit Zugang zum Projekt ist nichts einzugeben. Auf jedem anderen Gerät fragt {{APP}} nach den **sechs Wörtern** vom Wiederherstellungsblatt des Projekts. Bei einem Projekt, das vor Version 0.113 verschlüsselt wurde, fragt es stattdessen nach Ihrer Schlüsseldatei und deren Passphrase.
3. **Wohin die Kopie kommt.** Wählen Sie irgendeinen Ordner außerhalb des Projekts. Die Kopie ist dort ein neuer Ordner mit „(entschlüsselt)“ im Namen.

Am Ende können Sie die Kopie gleich öffnen. Sie ist ein gewöhnliches Projekt: {{APP}} öffnet sie auf jedem Gerät und ohne Schlüssel. Ist eine Datei beschädigt und lässt sich nicht entschlüsseln, nennt das Programm sie, und alle anderen sind in der Kopie.

**Wer die Kopie findet, kann sie lesen.** Löschen Sie sie, wenn Sie sie nicht mehr brauchen, und legen Sie sie nicht in einen Ordner, den ein Cloud-Dienst kopiert.

Um die Verschlüsselung eines Projekts ganz zu beenden, brauchen Sie keine Kopie: Öffnen Sie das Projekt, nehmen Sie unter **Datei > Einstellungen > Verschlüsselung** das Häkchen bei **Verschlüsseltes Projekt** weg, und drücken Sie **OK**. Das geht, solange das Projekt nicht über Live Sync geteilt ist.

## 2. Was Verschlüsselung leistet

**Sie schließt jede Datei des Projekts ab,** jede für sich: Texte, Notizen, Bilder und die Namen Ihrer Kapitel. Auch die Sicherungen sind abgeschlossen. Ohne Schlüssel sind sie nur Rauschen, für Diebe genauso wie für die Hersteller von {{APP}}.

**Jedes Projekt hat einen eigenen Schlüssel.** Wer eines Ihrer Projekte öffnen kann, kann damit die anderen nicht öffnen. Sie sehen diesen Schlüssel nie und müssen ihn nie kopieren: Ihre Geräte bewahren ihn auf, jedes an dem sicheren Ort seines Systems für Passwörter, und geben ihn weiter, wenn Sie einem weiteren Gerät den Zugang erlauben.

**Jedes Projekt hat ein eigenes Wiederherstellungsblatt:** ein Blatt Papier mit einer Nummer und sechs Wörtern. Die sechs Wörter öffnen das Projekt und seine Sicherungen auf jedem Gerät, auch wenn alle Ihre Geräte weg sind.

**Was sie nicht leistet**

- Sie schützt ein Projekt nicht vor jemandem, der an Ihrem Gerät sitzt, während {{APP}} es öffnen kann. Sperren Sie den Bildschirm, und schützen Sie Ihr Gerät mit einem Passwort.
- Die Namen des Projektordners und seiner Dateien sind nicht abgeschlossen. Schreiben Sie kein Geheimnis in den Namen eines Projekts.
- Was Sie drucken, zusammenstellen oder exportieren, ist nicht verschlüsselt.
- Ein Gerät, das Zugang hatte, hat den Text vielleicht schon gelesen oder kopiert. Wenn Sie ihm den Zugang nehmen, schützt das nur, was Sie von da an schreiben.

## 3. Ein Projekt verschlüsseln

1. Öffnen Sie das Projekt und dann **Datei > Einstellungen > Verschlüsselung**. Setzen Sie das Häkchen bei **Verschlüsseltes Projekt**, und drücken Sie **OK**.
2. Das Wiederherstellungsblatt erscheint. Schreiben Sie die Nummer und die sechs Wörter von Hand auf Papier. (Auf einem Computer lässt es sich auch drucken.) Sie werden nur dieses eine Mal gezeigt, und {{APP}} speichert sie nirgends.
3. Drücken Sie **Ich habe die Wörter auf Papier**, und geben Sie die beiden Wörter ein, nach denen gefragt wird. Erst dann wird das Projekt verschlüsselt.

**Bewahren Sie das Papier dort auf, wo Sie andere wichtige Papiere aufbewahren,** nicht neben dem Tablet oder dem Computer, und fotografieren Sie es nicht. Wenn Sie möchten, legen Sie ein zweites an einen anderen Ort. **Es gibt keine Hintertür:** Sind alle Ihre Geräte und das Blatt verloren, ist auch der Text verloren.

**Ihre anderen Geräte:** Wählen Sie dort **Einem Projekt beitreten...** im Menü der Schaltfläche **Live Sync**. Ein Gerät mit Zugang fragt Sie, ob Sie es erlauben. **Geräte...** auf der Seite **Verschlüsselung** zeigt, wer Zugang hat, und nimmt ihn wieder weg.

**Projekte aus der Zeit vor Version 0.113** öffnen sich wie bisher, mit Ihrem einen Schlüssel für alles. **Umstellen...** auf derselben Seite gibt einem solchen Projekt einen eigenen Schlüssel und ein eigenes Blatt. Eine Sicherung und die alte Fassung bleiben, bis Sie gesehen haben, dass alles da ist.

## 4. Wenn etwas verloren geht

| Was passiert ist | Was Sie tun |
|:---|:---|
| Ein Gerät ist kaputt | Nichts ist verloren, solange ein anderes Gerät Zugang hat. Wählen Sie auf dem neuen Gerät **Einem Projekt beitreten...**, und erlauben Sie es auf dem anderen. |
| Ein Gerät wurde gestohlen | Auf einem Ihrer anderen Geräte: **Datei > Einstellungen > Verschlüsselung > Geräte...**, das gestohlene wählen, **Entfernen...** drücken und bestätigen. |
| Alle Geräte sind weg, aber Sie haben eine Sicherung und das Blatt | Installieren Sie {{APP}} auf irgendeinem Tablet oder Computer, wählen Sie **Datei > Sichern > Aus Sicherung wiederherstellen...**, drücken Sie **Andere Sicherungsdatei...**, und geben Sie die sechs Wörter ein. |
| Das Blatt ist weg, oder jemand hat es gesehen | Auf einem Gerät mit Zugang: **Datei > Einstellungen > Verschlüsselung > Neue Wiederherstellungswörter...** gibt dem Projekt ein neues Blatt. Die alten Wörter öffnen keine der Sicherungen, die Sie von da an machen, die älteren aber weiterhin. |
| Sie sind nicht sicher, ob das Blatt stimmt | **Wörter prüfen...** auf derselben Seite sagt es Ihnen. Nichts ändert sich dadurch. |
| Das Blatt und alle Geräte sind weg | Niemand kann das Projekt mehr öffnen. Auch wir können es nicht. |

Probieren Sie Ihr Blatt einmal im Jahr aus, zum Beispiel, indem Sie eine entschlüsselte Kopie einer Sicherung machen (Kapitel 1) und sie wieder löschen.

## 5. Ohne {{APP}}

Sie sind nicht von diesem Programm abhängig. Die Dateien sind im Format OpenPGP abgeschlossen, das viele Programme kennen und das seit Jahrzehnten öffentlich ist. Sollte es {{APP}} eines Tages nicht mehr geben, kann jemand, der sich mit Computern auskennt, Ihr Projekt mit Ihren sechs Wörtern öffnen. Zeigen Sie ihm dieses Kapitel oder die Datei README.txt, die in jeder verschlüsselten Sicherung liegt und dasselbe sagt.

Dafür braucht es einen Computer mit dem Programm GnuPG: Kopieren Sie die Sicherung oder den Ordner des Projekts zuerst vom Tablet dorthin. Unter Windows kommt es mit **Gpg4win** (gpg4win.org). Auf den meisten Linux-Systemen ist es schon da. Befehle werden unter Windows in das Fenster **PowerShell** getippt oder eingefügt, unter Linux in ein Terminal.

**Das Passwort sind die sechs Wörter.** GnuPG und Kleopatra fragen nach einem „Passwort“ oder einer „Passphrase“, in einem Fenster, das für jede Art von Passwort gleich aussieht. Geben Sie dort die sechs Wörter des Wiederherstellungsblatts ein: alle in einer Zeile, kleingeschrieben und mit je einem Leerzeichen dazwischen, also so: *wort wort wort wort wort wort*.

### 5.1 Eine Sicherung

1. Entpacken Sie die ZIP-Datei der Sicherung. Sie enthält drei Dateien: README.txt, recovery-key-locked.asc und backup.zip.gpg.
2. `gpg --import recovery-key-locked.asc` (hier fragt es nach dem Passwort: den sechs Wörtern); in Kleopatra: *Datei > Importieren...*
3. `gpg --output backup.zip --decrypt backup.zip.gpg`; in Kleopatra: *Datei > Entschlüsseln/Überprüfen...*
4. Entpacken Sie backup.zip. Darin ist der Ordner des Projekts. Auch seine Dateien sind abgeschlossen, jede für sich; der nächste Abschnitt öffnet sie alle auf einmal.

### 5.2 Ein ganzes Projekt

Diese Befehle entschlüsseln alle Dateien eines Projekts in einen neuen Ordner. Ändern Sie die beiden Ordner am Anfang, und fügen Sie dann alles auf einmal in das Fenster ein. Die Befehle fragen nach dem Passwort, also wieder nach den sechs Wörtern, falls Sie sie nicht schon eingegeben haben.

**Unter Windows** ([Die Befehle für Windows kopieren](qb-copy:windows)):

```
{{WINDOWS}}
```

**Unter Linux** ([Die Befehle für Linux kopieren](qb-copy:linux)):

```
{{LINUX}}
```

Ein Projekt aus der Zeit vor Version 0.113 hat keinen Ordner „keys“. Importieren Sie dann vor diesen Befehlen die Datei my-key-secret.asc aus Ihrem Ordner *Quillbinder Keys* mit `gpg --import`, und geben Sie die Passphrase Ihres Schlüssels ein, wo nach einer Passphrase gefragt wird.

### 5.3 Welche Datei welchen Text enthält

Öffnen Sie im neuen Ordner **contents-by-title.txt** mit einem Texteditor. Die Liste nennt die Dokumente des Projekts in ihrer Reihenfolge und sagt, in welcher Datei jedes steht. Die Texte selbst sind im Ordner **content**, in Dateien namens text.md: gewöhnlicher Text mit ein paar Zeichen für Überschriften, Fett und Kursiv, den jeder Texteditor öffnet.
