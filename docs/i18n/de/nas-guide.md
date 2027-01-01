# Anleitung für NAS-Server und Verschlüsselung

Diese Anleitung führt Schritt für Schritt von einem leeren NAS bis zu verschlüsselten Projekten, die nur Sie öffnen können. Sie ist für Menschen geschrieben, die noch nie mit Docker oder einer kleinen Platine zu tun hatten. Niemand braucht alles davon: Jedes Kapitel steht für sich, und Sie können nach jedem aufhören. (Die Hintergründe stehen im Benutzerhandbuch, in den Abschnitten 15 und 21.)

| Sie möchten ... | Lesen Sie |
|:---|:---|
| Ihre Projekte auf Ihrem NAS, mit ihren Sicherungen | Kapitel 1 bis 3 |
| einen Server, den Sie schon haben, auf den neuesten Stand bringen | Kapitel 4 |
| Ihre Projekte so abschließen, dass nur Ihre Geräte sie öffnen | Kapitel 5 |
| auch verschlüsselte Projekte auf dem NAS | Kapitel 5 und 6 |
| eine kleine Platine, die das Schloss des NAS öffnet, solange sie eingesteckt ist | Kapitel 7 |
| wissen, was zu tun ist, wenn etwas verloren geht | Kapitel 9 |

## 1. Bevor Sie anfangen

**Was Sie brauchen**

- **Für den Server:** ein NAS mit einem Prozessor von Intel oder AMD (x86-64), das Docker-Container ausführen kann, zum Beispiel ein UGREEN DXP2800 oder größer. Auf einem NAS mit einem ARM-Prozessor (zum Beispiel den DH-Modellen von UGREEN) läuft der Server nicht.
- **Auf jedem Gerät:** {{APP}} mit denselben ersten beiden Versionszahlen wie der Server (diese Anleitung gehört zu {{VERSION}}). Ein Projekt, das mit 0.113 verschlüsselt wurde, öffnet sich nur in 0.113 oder neuer; bringen Sie also alle Geräte, die es benutzen, auf den neuesten Stand.
- **Für die Verschlüsselung:** ein Blatt Papier und einen Stift, oder einen Drucker.
- **Für das Token,** falls Sie eines möchten: eine Platine mit dem Chip ESP32-C3, ein USB-Kabel, das Daten überträgt, ein USB-Ladegerät und für eine halbe Stunde einen Computer.

**Fünf Wörter, die oft vorkommen**

- **Docker** ist eine App auf dem NAS, die andere Programme ausführt, jedes vom Rest des NAS abgeschlossen. Ein solches laufendes Programm heißt **Container**.
- Ein **Image** ist das Programm, bevor es läuft: die Datei oder der Download, aus dem das NAS den Container macht.
- Der **Compose-Text** ist ein kurzer Text, der Docker sagt, welches Image es nehmen, welche Ordner es benutzen und wie es starten soll. Sie fügen ihn einmal ein.
- Ein **Schloss** ist etwas außerhalb des NAS, das da sein muss, bevor der Server Ihre verschlüsselten Projekte lesen kann.
- Das **Token** ist eines dieser Schlösser: eine Platine, so groß wie ein Daumennagel, an einem USB-Ladegerät in Ihrer Wohnung.

**Die Namen der Menüs auf dem NAS** sind die, die UGREEN im Dezember 2026 für sein System UGOS Pro beschreibt. In Ihrer Version kann etwas anders heißen. Auf einem anderen NAS sind die Schritte dieselben, in der eigenen Docker-App jenes Systems.

**Auf einem Tablet:** Die Schaltflächen zum Kopieren gelten innerhalb des Tablets, zum Beispiel für den Compose-Text, wenn Sie die Seite des NAS im Browser des Tablets öffnen. Das Programm des Tokens brauchen Sie an einem Computer: Öffnen Sie diese Anleitung dort in {{APP}}, oder wählen Sie auf dem Tablet **Programm des Tokens speichern...** und schicken Sie sich die Datei.

## 2. Der Server auf Ihrem NAS

### 2.1 Die Docker-App installieren

Öffnen Sie die Seite Ihres NAS in einem Browser und melden Sie sich an. Öffnen Sie das **App-Center**, suchen Sie **Docker** und installieren Sie es.

### 2.2 Zwei Ordner anlegen

Öffnen Sie auf dem NAS **Dateien**. Legen Sie im freigegebenen Ordner `docker` einen Ordner `quillbinder` an und darin zwei weitere Ordner: `data` und `backups`. Der erste ist für den Server und Ihre Projekte, der zweite für die Sicherungen.

Was wächst, sind die Sicherungen. Liegt der Ordner `docker` auf einem kleinen Laufwerk, dann legen Sie den Ordner für die Sicherungen stattdessen auf den großen Festplatten an, in einem beliebigen freigegebenen Ordner dort. Den Pfad eines Ordners sehen Sie so: Rechtsklick auf den Ordner in **Dateien**, dann **Eigenschaften**, und dort den Speicherpfad kopieren. Der Pfad sieht aus wie `/volume2/quillbinder/backups`.

### 2.3 Den Compose-Text ausfüllen

[Compose-Text kopieren](qb-copy:compose) legt den ganzen Text in die Zwischenablage. [Compose-Text speichern...](qb-save:compose) schreibt ihn in eine Datei, zum Beispiel, um ihn auf einen anderen Computer mitzunehmen. (Es ist derselbe Text wie `compose-de.yaml` auf der Download-Seite.)

Fügen Sie ihn in einen Texteditor ein und sehen Sie sich die vier Stellen an, die mit (1) bis (4) markiert sind. Alles andere kann bleiben, wie es ist.

1. **Die beiden Ordner.** Ändern Sie nur den Teil vor dem Doppelpunkt, und nur, wenn Ihre Ordner woanders liegen:

    `- /volume1/docker/quillbinder/data:/data`

    `- /volume1/docker/quillbinder/backups:/backups`

2. **Das Passwort** für die Seite des Servers, zwischen den Anführungszeichen. Es braucht mindestens 8 Zeichen und darf keines der Zeichen `$`, `"` und `\` enthalten. Die Zeile sieht dann so aus, mit Ihrem eigenen Passwort: `QUILLBINDER_PASSWORD: "..."`
3. **Der Name,** den Ihre Geräte für den Server zeigen. Er kann leer bleiben.
4. **Ihre Zeitzone,** zum Beispiel `Europe/Berlin`.

Die Leerzeichen am Anfang der Zeilen haben in diesem Text eine Bedeutung. Löschen Sie keine, und fügen Sie keine ein.

### 2.4 Den Server starten

1. Öffnen Sie auf dem NAS die App **Docker**, wählen Sie **Projekt** und drücken Sie auf **Erstellen**.
2. Geben Sie `quillbinder` als Namen des Projekts ein.
3. Fügen Sie Ihren ganzen Text in das große Feld für den Compose-Text ein.
4. Drücken Sie auf **Bereitstellen**. Das NAS holt sich den Server jetzt selbst von GitHub (etwa 80 MB) und startet ihn. Das dauert ein, zwei Minuten.
5. Wählen Sie **Container**. Der Container `quillbinder-server` sollte als laufend angezeigt werden.

Wenn das NAS meldet, dass es das Image nicht holen kann, oder wenn Ihr NAS keinen Zugang zum Internet hat, geht es mit 2.5 weiter. Sonst überspringen Sie 2.5.

### 2.5 Wenn das NAS das Image nicht holen kann

Sie können das Image als Datei auf das NAS bringen.

1. Öffnen Sie auf Ihrem Computer die [Download-Seite von {{APP}}](https://shelin-boop.github.io/Quillbinder_Collection/). Laden Sie dort unter **Servers** die Datei `Quillbinder-<Version>-Linux-NAS-Server.tar.gz` herunter. Entpacken Sie sie nicht.
2. **Kopieren Sie diese Datei in einen Ordner auf dem NAS,** zum Beispiel in den Ordner `quillbinder`, den Sie angelegt haben. Diesen Schritt übersieht man leicht: Die Docker-App kann nur Dateien auswählen, die auf dem NAS liegen, keine Dateien auf Ihrem Computer.
3. Wählen Sie in der Docker-App **Image** und dort die Schaltfläche zum Importieren (sie kann in Ihrer Version anders heißen, zum Beispiel „Importieren“, „Hinzufügen“ oder „Lokal“). Wählen Sie die Datei auf dem NAS. Der Import dauert einen Moment; danach steht `ghcr.io/shelin-boop/quillbinder-server` in der Liste.
4. Gehen Sie zurück zu 2.4 und drücken Sie auf **Bereitstellen**. Das NAS nimmt jetzt das Image, das schon da ist. Die Datei kann danach gelöscht werden.

### 2.6 Die Seite des Servers öffnen

Öffnen Sie in einem Browser auf einem beliebigen Gerät in Ihrem Heimnetz `http://<Adresse des NAS>:50575`, zum Beispiel `http://192.168.1.20:50575`. Es ist die Adresse, mit der Sie die Seite Ihres NAS öffnen; sie steht auch in der **Systemsteuerung** des NAS unter **Netzwerk**.

Melden Sie sich mit dem Passwort aus dem Compose-Text an. Wenn Sie keines festgelegt haben, hat der Server eines gemacht: Wählen Sie in der Docker-App **Container**, dann `quillbinder-server`, dann **Protokoll**.

Die Seite ist deutsch oder englisch, je nachdem, wie Ihr Browser eingestellt ist. Verwenden Sie sie nur in Ihrem Heimnetz: Sie ist nicht verschlüsselt. Geben Sie ihren Port 50575 in Ihrem Router niemals ins Internet frei.

## 3. Ihre Geräte und Ihre Projekte

### 3.1 Ein Gerät einlassen

Tun Sie das einmal für jeden Computer und jedes Tablet.

1. Öffnen Sie auf dem Gerät {{APP}} und wählen Sie **Datei > Einstellungen > Live Sync**. Setzen Sie den Haken bei **Live Sync einschalten**.
2. Drücken Sie auf der Seite des Servers auf **Gerät einlassen**. Sie haben jetzt zwei Minuten.
3. Drücken Sie auf dem Gerät auf **Gerät koppeln...**. Nach ein paar Sekunden zeigt die Liste den Server mit seiner Adresse, zum Beispiel *192.168.1.20* (sein Name erscheint erst nach diesem Schritt). Wählen Sie ihn aus und drücken Sie auf **Mit ausgewähltem Gerät koppeln**.
4. Erscheint er nicht, dann drücken Sie auf **Per Adresse verbinden...** und geben Sie die Adresse ein, die auf der Seite des Servers steht.
5. Die Seite und das Gerät zeigen beide sechs Ziffern. Sind sie gleich, drücken Sie auf der Seite auf **Sie stimmen überein** und auf dem Gerät auf **Codes stimmen überein**. Unterscheiden sie sich, drücken Sie auf **Sie stimmen nicht überein** und versuchen Sie es noch einmal.

Ein eingelassenes Gerät kann jedes Projekt auf dem Server öffnen und ändern, das nicht verschlüsselt ist. Von einem verschlüsselten sieht es nur den Titel, bis eines Ihrer Geräte es in das Projekt einlässt (5.3). Lassen Sie nur Ihre eigenen Geräte ein.

### 3.2 Ein Projekt auf den Server legen

1. Öffnen Sie das Projekt auf dem Gerät, auf dem es jetzt ist.
2. Drücken Sie unten im Binder auf die Schaltfläche **Live Sync** und wählen Sie **Auf den Server legen...**.
3. Wählen Sie den Server und warten Sie, oder schließen Sie das Fenster und schreiben Sie weiter: Es geht von selbst weiter.

Von da an hostet der Server das Projekt. Sie schreiben weiter wie bisher, und dafür muss keines Ihrer anderen Geräte eingeschaltet sein. Projekte im Format von Scrivener können nicht auf einen Server gelegt werden; speichern Sie sie zuerst als Projekt von {{APP}}.

Der Server ist der Haupt-Host jedes Projekts, das auf ihm liegt. Solange er ausgeschaltet ist oder aktualisiert wird, springt eines Ihrer Geräte ein. Wenige Sekunden nachdem der Server wieder da ist, bekommt er das Projekt von selbst zurück, in der nächsten kurzen Schreibpause; Sie müssen nichts schließen, und kein anderes Gerät muss eingeschaltet sein. Wurde das eingesprungene Gerät ausgeschaltet oder ist es im Ruhezustand, übernimmt der Server nach zwei Minuten. Soll ein anderes Gerät ein Projekt auf Dauer hosten, wählen Sie **Hosting übertragen...** auf der Seite des Servers.

### 3.3 Das Projekt auf einem anderen Gerät öffnen

Drücken Sie auf dem anderen Gerät auf die Schaltfläche **Live Sync**, wählen Sie **Einem Projekt beitreten...**, wählen Sie das Projekt in der Liste und drücken Sie auf **Beitreten**. {{APP}} macht eine vollständige Kopie auf diesem Gerät. Danach öffnen Sie es dort wie jedes andere Projekt. Sie können auch ohne Verbindung schreiben; was Sie geschrieben haben, wird übertragen, sobald das Gerät den Server wieder erreicht.

Öffnen oder ändern Sie nie ein Projekt im Ordner `data` auf dem NAS, auch nicht über einen freigegebenen Ordner. Dieser Ordner gehört dem Server.

### 3.4 Die Sicherungen, und ein zweiter Ort für sie

Der Server erstellt in jeder Stunde, in der etwas geändert wurde, eine Sicherung und behält die letzten 25 jedes Projekts und 30 Tage lang eine von jedem Tag. Es sind ZIP-Dateien im Ordner `backups`. Um zu einer zurückzukehren, kopieren Sie sie vom NAS auf Ihren Computer und nehmen Sie dort **Datei > Sichern > Aus Sicherung wiederherstellen...**.

**Die Projekte und diese Sicherungen sind auf demselben NAS.** Ein Brand, ein Dieb oder ein defektes NAS nimmt Ihnen beides. Kopieren Sie den Ordner `backups` von Zeit zu Zeit an einen anderen Ort, zum Beispiel auf ein USB-Laufwerk, das Sie danach abziehen.

## 4. Den Server aktualisieren

Ihre Ordner, Ihre Geräte und Ihre Projekte bleiben, wie sie sind. Es muss nichts umgewandelt werden.

1. Bringen Sie {{APP}} auf Ihren Geräten auf den neuesten Stand. Der Server und die Geräte sollen dieselben ersten beiden Versionszahlen haben.
2. Wählen Sie in der Docker-App **Projekt**, öffnen Sie den Compose-Text von `quillbinder` und ändern Sie die Zahl am Ende der Zeile `image:`, zum Beispiel von `0.112` auf `0.113`.
3. **Von 0.111 auf 0.112:** Übernehmen Sie auch die beiden neuen Zeilen `ulimits:` und `memlock: -1`, mit denselben Leerzeichen davor wie im neuen Text ([Compose-Text kopieren](qb-copy:compose)). Sie stehen zwischen `stop_grace_period` und `volumes`. Mit ihnen lagert das NAS die Schlüssel des Servers nie aus dem Arbeitsspeicher auf eine Festplatte aus. Ohne sie geht auch alles; die Seite des Servers zeigt dann einen Hinweis.
4. Drücken Sie noch einmal auf **Bereitstellen**.
5. **Kann das NAS das neue Image nicht holen,** dann bringen Sie es zuerst als Datei dorthin, wie in 2.5.

Korrekturen unter denselben beiden Zahlen (zum Beispiel 0.113.1) brauchen keine Änderung des Textes: Die Docker-App von UGREEN bietet sie unter **Projekt** an.

## 5. Verschlüsselung auf Ihren Geräten

Ein verschlüsseltes Projekt öffnet sich nur auf den Geräten, die Sie einlassen. Wer die Festplatte Ihres Laptops, Ihre Sicherung oder Ihr NAS hat, sieht nur verschlossene Dateien. Jedes Projekt hat einen eigenen Schlüssel, und Ihre Geräte bewahren diese Schlüssel auf und geben sie weiter, ganz von selbst: Sie müssen keine Passphrase eingeben und keinen USB-Stick herumtragen. Für den Tag, an dem alle Geräte weg sind, hat jedes Projekt ein **Wiederherstellungsblatt** mit sechs Wörtern. **Es gibt keine Hintertür: Sind alle Ihre Geräte und das Blatt verloren, ist der Text verloren.** (**Hilfe > Verschlüsselung von Projekten** erklärt mehr und hat die Schaltfläche, die ein Projekt entschlüsselt.)

### 5.1 Ein Projekt verschlüsseln

1. Öffnen Sie das Projekt und sehen Sie auf die Schaltfläche **Live Sync**: Das Projekt darf in diesem Moment nicht geteilt sein, sonst lehnt {{APP}} den nächsten Schritt ab. Liegt es schon auf dem Server, dann lesen Sie zuerst 5.5.
2. Öffnen Sie **Datei > Einstellungen > Verschlüsselung**, setzen Sie den Haken bei **Verschlüsseltes Projekt**, und drücken Sie auf **OK**. Beim ersten Mal fragt {{APP}} vielleicht, wo dieses Gerät seine Schlüssel aufbewahren soll; die erste Antwort ist für die meisten die richtige.
3. Das **Wiederherstellungsblatt** erscheint, mit einer Nummer und sechs Wörtern. Schreiben Sie alles von Hand auf Papier (ein PC kann das Blatt auch drucken, ein Tablet nicht). Die Wörter werden nur dieses eine Mal gezeigt und nirgends gespeichert.
4. Drücken Sie auf **Ich habe die Wörter auf Papier**, und geben Sie die zwei Wörter ein, nach denen gefragt wird. Jetzt verschlüsselt {{APP}} jede Datei. Mit vielen Bildern oder Tonaufnahmen dauert das eine Weile.

Von jetzt an sind auch seine Sicherungen verschlüsselt. Wenn Sie nur die Sicherungen verschlüsseln möchten, schalten Sie stattdessen **Verschlüsselte Sicherungen** ein. Die Sicherungen, die Sie früher erstellt haben, bleiben für jeden lesbar; löschen Sie sie von Hand, wenn das nicht sein soll.

### 5.2 Das Blatt sicher aufbewahren

Jedes Projekt hat sein eigenes Blatt; die Nummer darauf sagt Ihnen, welches zu welchem Projekt gehört (**Datei > Einstellungen > Verschlüsselung** hat die Liste). Bewahren Sie das Papier dort auf, wo Ihre anderen wichtigen Papiere sind, nicht neben dem Computer und nicht auf dem NAS, und fotografieren Sie es nicht. Wer das Blatt **und** eine Kopie des Projekts oder eine Sicherung hat, kann das Projekt lesen.

**Wörter prüfen...** auf derselben Seite sagt Ihnen, ob die Wörter auf Ihrem Papier stimmen.

### 5.3 Ihre anderen Geräte in das Projekt einlassen

1. Drücken Sie auf dem anderen Gerät auf die Schaltfläche **Live Sync**, wählen Sie **Einem Projekt beitreten...**, wählen Sie das Projekt, und drücken Sie auf **Beitreten**.
2. Ein Gerät, das das Projekt schon öffnet, fragt Sie, ob das andere es öffnen darf. Sagen Sie, dass es **eines meiner eigenen Geräte** ist, und drücken Sie auf **Erlauben**.
3. Waren die beiden Geräte noch nie miteinander gekoppelt, zeigen zuerst beide sechs Ziffern. Drücken Sie nur dann auf beiden auf **Codes stimmen überein**, wenn sie gleich sind.

Das neue Gerät öffnet von jetzt an dieses Projekt und kein anderes. Es ist keines Ihrer Geräte zur Hand? Wählen Sie auf dem neuen **Die sechs Wörter eingeben...**, und geben Sie die Wörter vom Blatt des Projekts ein.

### 5.4 Jemand anderes in Ihrem Projekt

Es geht wie in 5.3, aber sagen Sie, dass es **das Gerät von jemand anderem** ist. Es kann dann niemanden sonst einlassen, außer Sie setzen den Haken bei **Es darf andere einlassen**.

**Datei > Einstellungen > Verschlüsselung > Geräte...** zeigt, wer das Projekt öffnen kann. **Entfernen...** nimmt den Zugang wieder; was jenes Gerät vorher gelesen oder kopiert hat, bleibt auf ihm.

### 5.5 Ein Projekt, das schon auf dem Server liegt

Es muss zuerst vom Server herunter, denn die Kopien dort und auf Ihren anderen Geräten sind ohne Verschlüsselung entstanden.

1. Schalten Sie alle Geräte ein, die das Projekt haben, und öffnen Sie es auf jedem. Warten Sie, bis die Schaltfläche **Live Sync** überall **Alles übertragen** oder **Auf dem neuesten Stand** sagt.
2. Drücken Sie auf der Seite des Servers bei diesem Projekt auf **Hosting übertragen...** und wählen Sie das Gerät, auf dem Sie es verschlüsseln möchten.
3. Drücken Sie auf diesem Gerät auf die Schaltfläche **Live Sync**, wählen Sie **Gehostete Projekte...** und setzen Sie den Server unter **Zugriff** auf **Kein Zugriff**. Etwas später ist das Projekt von der Seite des Servers verschwunden.
4. Wählen Sie im Menü derselben Schaltfläche **Teilen beenden**. Ihre anderen Geräte behalten ihre Kopien als eigene Projekte. (Ein Gerät, das in diesem Moment nicht verbunden war, weiß davon nichts: Wählen Sie dort **Verlassen**.)
5. Verschlüsseln Sie das Projekt wie in 5.1.
6. Richten Sie die Schlösser des Servers ein (Kapitel 6), und legen Sie das Projekt wieder auf den Server (6.4).
7. Treten Sie dem Projekt auf Ihren anderen Geräten noch einmal bei (5.3).

**Die alten Kopien sind nicht verschlüsselt, und nichts löscht sie für Sie.** Wenn Sie sehen, dass das neue, verschlüsselte Projekt auf jedem Gerät vollständig ist, löschen Sie die alten von Hand: das alte Projekt auf jedem Ihrer anderen Geräte und auf dem NAS die alten Sicherungen dieses Projekts im Ordner `backups` und seine alte Kopie in `data/projects`. Halten Sie für die letzte den Container an. Die Ordner dort haben lange Nummern als Namen; das Projekt mit seinem Titel liegt darin.

### 5.6 Ein Projekt aus der Zeit vor 0.113

Es öffnet sich wie bisher, mit Ihrem einen Schlüssel und seiner Passphrase, und Sie können es so lassen. Damit es einen eigenen Schlüssel und ein eigenes Blatt bekommt, öffnen Sie es auf dem Gerät, das Ihren Schlüssel hat, wählen Sie **Datei > Einstellungen > Verschlüsselung**, und drücken Sie auf **Umstellen...**. Das geht auch, während das Projekt auf dem Server liegt. Alle seine Geräte müssen dafür eingeschaltet sein, mit {{APP}} 0.113 oder neuer.

{{APP}} legt zuerst eine vollständige Kopie der alten Fassung beiseite und macht eine Sicherung. Danach zeigt es, wie viele Dokumente und Wörter es vorher waren und jetzt sind. Sehen Sie sich ein paar Ihrer Texte an, und drücken Sie dann auf derselben Seite auf **Alte Fassung löschen...**; die Seite des Servers hat dieselbe Schaltfläche für ihre eigene Kopie.

**Behalten Sie den USB-Stick und das Papier mit Ihrer alten Wiederherstellungs-Passphrase,** solange Sie Sicherungen aus der Zeit vor der Umstellung behalten: Nur die alten Schlüssel öffnen sie.

## 6. Die Schlösser des Servers

### 6.1 Welche Schlösser Sie wählen

Der Server muss ein Projekt lesen, um es zu hosten; er wird deshalb in Ihre verschlüsselten Projekte eingelassen wie ein Gerät, mit einem eigenen Schlüssel. Er hält diesen Schlüssel unter Verschluss und kann das Schloss nur öffnen, solange etwas da ist, das **nicht auf dem NAS** liegt. Sie wählen, was das ist:

| Schloss | Was da sein muss | Gut zu wissen |
|:---|:---|:---|
| **Ihre eigenen Geräte** | Irgendeines der Geräte, bei denen Sie auf der Seite des Servers den Haken setzen, einmal nach jedem Start des Servers | Sie müssen nichts kaufen, und keines Ihrer Geräte muss eingeschaltet bleiben. Nach einem Stromausfall wartet der Server, bis Sie auf einem von ihnen {{APP}} starten, und das kann das Tablet sein. |
| **Eine Schlüsseldatei auf einem anderen Gerät** | Eine kleine Datei in einem Ordner eines anderen Geräts: ein Router mit USB-Stick, ein zweites NAS, ein PC, der immer läuft | Der Server sieht einmal in der Minute nach. Fehlt die Datei zehn Minuten lang, werden die verschlüsselten Projekte geschlossen. |
| **Ein Token (ESP32)** | Eine kleine Platine an einem USB-Ladegerät, irgendwo in Ihrem Heimnetz | Wie die Schlüsseldatei, und niemand muss wissen, dass es das Token gibt. Sie machen es selbst (Kapitel 7). |

**Wenn Sie mehrere wählen, müssen alle da sein.** Das ist sicherer, aber mit jedem Schloss kommt auch etwas dazu, das fehlen kann. Bei mehreren Token genügt eines; die anderen sind Ersatz.

Welches nehmen? **Ihre eigenen Geräte** allein sind ein guter Anfang. Soll der Server nach einem Stromausfall von selbst öffnen, nehmen Sie stattdessen das Token oder die Schlüsseldatei. Möchten Sie beides, „etwas in der Wohnung“ und „mich selbst“, nehmen Sie das Token und Ihre eigenen Geräte.

Die Schlösser schützen ein NAS, das ausgeschaltet ist, gestohlen oder kopiert wurde. Sie schützen nicht vor jemandem, der in das laufende NAS eindringt, während die Schlösser offen sind.

### 6.2 Wenn Sie eine Schlüsseldatei möchten

1. Suchen Sie ein Gerät in Ihrem Heimnetz aus, das **nicht** dieses NAS ist, und legen Sie dort einen freigegebenen Ordner an. Kann das Gerät Benutzer haben, dann legen Sie einen nur für diesen Ordner an, der lesen darf und sonst nichts: Der Name und das Passwort dafür liegen lesbar auf dem NAS.
2. Drücken Sie auf der Seite des Servers auf **Schlösser einrichten...** und setzen Sie den Haken bei **Eine Schlüsseldatei auf einem anderen Gerät**. Drücken Sie auf **Neue Schlüsseldatei herunterladen**.
3. Legen Sie die Datei unverändert in den freigegebenen Ordner. Bewahren Sie eine zweite Kopie an einem sicheren Ort auf, nicht beim NAS.
4. Geben Sie unter **Adresse der Datei** ein, wo sie liegt, zum Beispiel `\\192.168.1.1\Ordner\quillbinder-key.txt` für einen freigegebenen Ordner von Windows, einem NAS oder einem Router, oder `http://192.168.1.1/quillbinder-key.txt`. Geben Sie den Benutzernamen und das Passwort ein, wenn der Ordner sie verlangt.

### 6.3 Die Schlösser einrichten

1. Starten Sie {{APP}} auf jedem Gerät, das mit Ihren verschlüsselten Projekten arbeiten soll. Es muss eingelassen sein (3.1).
2. Drücken Sie auf der Seite des Servers unter **Verschlüsselte Projekte** auf **Schlösser einrichten...**.
3. Setzen Sie die Haken bei den Schlössern, die Sie möchten. Bei **Ihre eigenen Geräte** ist er am Anfang schon gesetzt; nehmen Sie ihn weg, wenn Sie dieses Schloss nicht möchten.
4. Für die Schlüsseldatei siehe 6.2. Für das Token siehe Kapitel 7: Es muss auf dieser Seite gekoppelt werden, mit **Token suchen**.
5. Setzen Sie unter **Ihre Geräte** den Haken bei **jedem Gerät**, das die Schlösser öffnen darf: beim PC, beim Laptop und beim Tablet. Jedes tut es mit seinem eigenen Schlüssel. Lässt sich der Haken bei einem Gerät noch nicht setzen, dann sagt die Seite, warum; meistens hilft es, auf diesem Gerät auf die Seite **Datei > Einstellungen > Live Sync** zu sehen und dort auf **Jetzt starten** zu drücken, wenn Sie diese Schaltfläche sehen.
6. Drücken Sie auf **Schlösser einrichten**. Der Server sieht nach der Schlüsseldatei und fragt das Token einmal; dann meldet er, dass die Schlösser eingerichtet und offen sind.

**Ein Gerät ohne Haken** kann die Schlösser nicht öffnen. In einem verschlüsselten Projekt kann es trotzdem schreiben, wenn eines Ihrer Geräte es dort eingelassen hat (5.3). Mit **Schlösser ändern...** können Sie die Haken jederzeit ändern (6.8).

**Projekte, die vor 0.113 verschlüsselt wurden** und die Sie nicht umgestellt haben (5.6), sind allein für die Geräte mit Haken. Ändern Sie die Haken, verschlüsselt der Server sie noch einmal.

### 6.4 Ein verschlüsseltes Projekt auf den Server legen

Das geht wie in 3.2: Öffnen Sie das Projekt, drücken Sie auf die Schaltfläche **Live Sync** und wählen Sie **Auf den Server legen...**. Der Server bekommt den Schlüssel dieses einen Projekts, und nichts muss neu verschlüsselt werden. Das Projekt bleibt auf Ihren Geräten und auf dem NAS verschlüsselt. (Bei einem Projekt aus der Zeit vor 0.113 verschlüsselt {{APP}} zuerst jede Datei auch für den Schlüssel des Servers; mit vielen Bildern, Tonaufnahmen oder Videos dauert das eine Weile.)

Wählen Sie auf den anderen Geräten **Einem Projekt beitreten...**. Beim ersten Mal fragt Sie eines Ihrer Geräte, die das Projekt schon öffnen, ob Sie es erlauben (5.3). In den Gerätelisten erscheint der Server jetzt ein zweites Mal, mit „(verschlüsselt)“ oder „(encrypted)“ hinter seinem Namen. Das ist richtig so.

### 6.5 Was geschieht, solange die Schlösser zu sind

Der Server kann die verschlüsselten Projekte dann nicht lesen und lässt sie in Ruhe. Sie können auf Ihren Geräten weiterschreiben, und die Geräte halten sich gegenseitig auf dem neuesten Stand. Sind die Schlösser wieder offen, holt der Server alles von selbst nach. Seine Seite sagt, welches Schloss fehlt. Unverschlüsselte Projekte sind von all dem nicht betroffen.

### 6.6 Unterwegs, und der PC ist aus

Keines Ihrer Geräte muss für die anderen eingeschaltet bleiben. Sie können den PC ausschalten, das Tablet mitnehmen und dort schreiben:

- **Mit einem VPN nach Hause** (viele Router bieten eines an, die meisten NAS-Systeme auch) erreicht das Tablet den Server, als wäre es zu Hause. Sind die Schlösser inzwischen zugegangen, zum Beispiel nach einem Stromausfall, dann fragt das Tablet Sie, und Sie tippen auf **Erlauben**.
- **Ohne VPN** schreibt das Tablet in seine eigene Kopie. Was Sie geschrieben haben, geht zum Server, sobald Sie wieder zu Hause sind.

Geben Sie die Ports des Servers in Ihrem Router niemals frei. Der Weg von außen ist ein VPN.

### 6.7 Wenn Sie die Schlösser mit 0.112.0 eingerichtet haben

Diese Schlösser kennen nur einen Schlüssel. Nach der Aktualisierung gehen sie wie bisher. Damit auch Ihre anderen Geräte sie öffnen können, drücken Sie einmal auf **Schlösser ändern...**, setzen Sie die Haken bei den Geräten, und drücken Sie auf **Schlösser ändern**.

### 6.8 Die Schlösser ändern

1. Drücken Sie auf der Seite des Servers auf **Schlösser ändern...**. Die Schlösser müssen dafür offen sein.
2. Ändern Sie, was Sie möchten, und drücken Sie am Ende jener Seite auf **Schlösser ändern**.
3. Die Seite wartet jetzt auf ein Ja. Gehen Sie an eines der Geräte, die die Schlösser **bisher** erlauben: {{APP}} fragt dort. Lesen Sie, welche Geräte neu sind, und drücken Sie auf **Erlauben**, wenn Sie das gerade selbst getan haben.

Dieses Ja gibt es seit 0.115.0. Vorher genügte das Passwort der Seite: Wer es kannte, konnte ein eigenes Gerät einlassen und damit die Schlösser öffnen. Kommt eine Frage, die Sie nicht ausgelöst haben, dann drücken Sie auf **Nicht erlauben** und legen ein anderes Passwort für die Seite fest (2.3).

{{APP}} muss auf dem Gerät laufen, das fragt, mit eingeschaltetem Live Sync, und es muss 0.115 oder neuer sein. Die Seite sagt es, wenn eine Version zu alt ist.

## 7. Das Token: eine kleine Platine als Schloss

### 7.1 Was Sie kaufen

Eine Platine mit dem Chip **ESP32-C3**. Das Programm ist für die kleinen Platinen eingestellt, die als „ESP32-C3 Super Mini“ verkauft werden; sie kosten wenige Euro, oft sind drei in einer Packung. Das ist eine gute Zahl: Eine ist in Gebrauch, und eine ist Ersatz. Die Platine braucht ein USB-Kabel, das Daten überträgt (manche Kabel laden nur), und ein USB-Ladegerät. Sie kennt nur WLAN mit 2,4 GHz, das fast jeder Router neben dem schnelleren anbietet. Ein Gast-WLAN geht nicht.

### 7.2 Das Programm auf die Platine bringen

Das tun Sie einmal für jede Platine, an einem Computer. Im Programm muss nichts geschrieben oder geändert werden.

1. Laden Sie die **Arduino IDE** von [arduino.cc](https://www.arduino.cc/en/software) herunter und installieren Sie sie. Sie ist kostenlos. (Die Namen der Menüs stehen hier auf Deutsch, dahinter auf Englisch.)
2. Wählen Sie in der Arduino IDE **Werkzeuge > Board > Boardverwalter...** (**Tools > Board > Boards Manager...**) und suchen Sie nach *esp32*. Installieren Sie **esp32 von Espressif Systems**, Version 3.3 oder neuer. Das ist ein großer Download und dauert einige Minuten.
3. Zeigt die Liste nur eine ältere Version, dann wählen Sie **Datei > Einstellungen** (**File > Preferences**), tragen Sie diese Adresse in das Feld **Zusätzliche Boardverwalter-URLs** (**Additional Boards Manager URLs**) ein, und suchen Sie noch einmal: `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
4. [Programm des Tokens kopieren](qb-copy:sketch): Drücken Sie hier darauf. Wählen Sie in der Arduino IDE **Datei > Neuer Sketch** (**File > New Sketch**), löschen Sie alles, was darin steht, und fügen Sie das Programm ein. ([Programm des Tokens speichern...](qb-save:sketch) schreibt es stattdessen in eine Datei: `quillbinder-token.ino`.)
5. Verbinden Sie die Platine mit dem Computer. Wählen Sie unter **Werkzeuge** (**Tools**) das Board **ESP32C3 Dev Module** (**Board > esp32**), dann **USB CDC On Boot: Enabled** und unter **Port** den Port, der erscheint, wenn Sie die Platine einstecken.
6. Drücken Sie auf **Hochladen** (**Upload**, der Pfeil oben links). Am Ende meldet der untere Teil des Fensters, dass alles geschrieben wurde.

**Wenn das Hochladen nicht beginnt:** Ziehen Sie das Kabel heraus, halten Sie die Taste **BOOT** an der Platine gedrückt, während Sie es wieder einstecken, lassen Sie los, und drücken Sie noch einmal auf **Hochladen**. Drücken Sie danach die Taste **RST**.

**Wenn Linux meldet, dass der Port nicht geöffnet werden kann:** Geben Sie in einem Terminal `sudo usermod -a -G dialout $USER` ein, und starten Sie den Computer neu.

### 7.3 Die Platine in Ihr WLAN bringen

Solange die Platine kein WLAN von Ihnen kennt, öffnet sie ein kleines eigenes, mit einer Seite, auf der Sie Ihres auswählen. Ihr Licht ist dann an, mit einer kurzen Lücke in jeder Sekunde.

1. Öffnen Sie auf Ihrem Telefon oder Ihrem Computer die Liste der WLANs, und wählen Sie **Quillbinder Token** mit dem Namen der Platine dahinter, zum Beispiel *Quillbinder Token 3F-A2*. Das Passwort ist `quillbinder`.
2. Nach ein paar Sekunden öffnet sich von selbst eine Seite. Tut sie das nicht, dann öffnen Sie `http://192.168.4.1` in einem Browser. Ihr Telefon sagt vielleicht, dass dieses WLAN kein Internet hat; bleiben Sie darin, und schalten Sie für diesen Moment die mobilen Daten aus, wenn die Seite nicht kommt.
3. Wählen Sie das WLAN des Heimnetzes, in dem auch Ihr NAS ist, geben Sie sein Passwort ein und drücken Sie auf **Verbinden**. Steht es nicht in der Liste, dann bringen Sie die Platine näher an den Router und drücken Sie auf **Noch einmal suchen**, oder geben Sie seinen Namen ein.
4. Innerhalb einer halben Minute sagt die Seite, ob die Platine hineingekommen ist. Ist sie es nicht, prüfen Sie das Passwort und versuchen Sie es noch einmal. Verschwindet die Seite dabei, sehen Sie auf das Licht: Langsam an und aus heißt, dass es geklappt hat.
5. Das eigene WLAN der Platine wird eine halbe Minute später abgeschaltet, niemand kann die Seite mehr öffnen, und Ihr Telefon geht in Ihr WLAN zurück. Das Licht geht jetzt langsam an und aus: Die Platine wartet auf ihren Server.

Stecken Sie die Platine jetzt an ein USB-Ladegerät, an einem Ort, an dem niemand sie sucht, und **nicht neben das NAS:** Ein Dieb, der beides mitnimmt, hat beides.

### 7.4 Mit dem Server koppeln

1. Drücken Sie auf der Seite des Servers auf **Schlösser einrichten...** (später: **Schlösser ändern...**), und setzen Sie den Haken bei **Ein Token (ESP32)**.
2. Drücken Sie auf **Token suchen**.
3. Drücken Sie innerhalb von zwei Minuten **kurz** die Taste **BOOT** an der Platine. Ihr Licht blinkt schnell.
4. Nach ein paar Sekunden zeigt die Seite das Token mit seinem Namen, und das Licht leuchtet fünf Sekunden lang.
5. Drücken Sie auf **Schlösser einrichten** (später: **Schlösser ändern**). Erst dann gilt es.

Wird das Token nicht gefunden, dann geben Sie seine Adresse in das Feld darunter ein; Ihr Router zeigt sie in seiner Liste der Geräte. Suchen Sie dann noch einmal.

**Ein Ersatz-Token:** Drücken Sie auf derselben Seite auf **Ersatz-Token suchen**, und tun Sie dasselbe mit der zweiten Platine. Legen Sie sie in eine Schublade. Geht die erste kaputt, stecken Sie die zweite ein, und das Schloss öffnet sich.

### 7.5 Was das Licht sagt

| Licht | Was es bedeutet |
|:---|:---|
| an, mit einer kurzen Lücke in jeder Sekunde | Das eigene WLAN der Platine ist offen und wartet auf Sie (7.3). |
| zwei kurze Blitze in jeder Sekunde | Sie kommt nicht in Ihr WLAN: Ist der Router an, ist sie zu weit weg, wurde das Passwort geändert? |
| langsam an und aus | Sie ist in Ihrem WLAN und noch mit keinem Server gekoppelt (7.4). |
| blinkt schnell | Sie haben BOOT gedrückt; ein Server kann zwei Minuten lang mit ihr koppeln. |
| fünf Sekunden lang an | Sie wurde gerade gekoppelt. |
| aus, mit einem kurzen Blitz einmal in der Minute | Alles ist gut: Der Server fragt, und das Token antwortet. |

### 7.6 Die Taste BOOT

| Drücken | Was geschieht |
|:---|:---|
| kurz | Es kann zwei Minuten lang gekoppelt werden. |
| fünf Sekunden, bis das Licht angeht; dann loslassen | Das eigene WLAN der Platine öffnet sich wieder für zehn Minuten (7.3), zum Beispiel, wenn Sie einen neuen Router haben. Das Token bleibt gekoppelt und behält das alte WLAN, bis es mit einem anderen geklappt hat. |
| zehn Sekunden, bis das Licht wieder ausgeht | Das Token wird neu. Es vergisst das WLAN, seinen Server und seine geheime Zahl. Danach kann kein Server mehr sein Schloss damit öffnen. |

Das Passwort Ihres WLANs ist auf der Platine gespeichert. Wer die Platine und das richtige Werkzeug hat, kann es lesen. Halten Sie **BOOT** zehn Sekunden lang gedrückt, bevor Sie eine Platine weggeben. Das Passwort `quillbinder` ist bei jedem Token dasselbe und gilt nur in den Minuten, in denen Sie eines einrichten.

## 8. Ausprobieren, bevor Sie sich darauf verlassen

Nehmen Sie ein Projekt, das Sie dafür angelegt haben, nicht Ihren Roman.

1. **Ist es auf dem Server?** Schreiben Sie auf einem Gerät einen Satz, und sehen Sie auf dem anderen nach.
2. **Schließt das Schloss?** Ziehen Sie das Token heraus, oder nehmen Sie die Schlüsseldatei weg. Nach zehn bis elf Minuten sagt die Seite des Servers, dass die verschlüsselten Projekte geschlossen sind. Auf Ihrem Gerät können Sie weiterschreiben.
3. **Öffnet es sich wieder?** Stecken Sie das Token wieder ein, oder legen Sie die Datei zurück. Nach ein, zwei Minuten sagt die Seite, dass sie offen sind.
4. **Was geschieht nach einem Stromausfall?** Starten Sie den Container in der Docker-App neu (**Container**, `quillbinder-server`, neu starten). Mit dem Token oder der Schlüsseldatei öffnet der Server von selbst; mit **Ihre eigenen Geräte** muss auf einem der Geräte mit Haken einen Moment lang {{APP}} laufen. Probieren Sie es mit dem Tablet allein, bei ausgeschaltetem PC.
5. **Bekommen Sie Ihren Text zurück?** Kopieren Sie eine Sicherung vom NAS auf Ihren Computer, stellen Sie sie wieder her, und öffnen Sie sie. Probieren Sie es bei einer verschlüsselten auf einem Gerät, das keinen Zugang zum Projekt hat: {{APP}} fragt dann nach den sechs Wörtern seines Blattes.
6. **Stimmt das Papier?** Nehmen Sie das Blatt, öffnen Sie **Datei > Einstellungen > Verschlüsselung**, wählen Sie das Projekt in der Liste, drücken Sie auf **Wörter prüfen...**, und geben Sie die sechs Wörter ein. Einen Fehler findet man besser jetzt.

## 9. Wenn etwas verloren geht

| Was weg ist | Was Sie tun |
|:---|:---|
| Das Token ist kaputt, und Sie haben Ersatz | Stecken Sie das Ersatz-Token ein. Kaufen Sie dann einen neuen Ersatz. |
| Das einzige Token oder die Schlüsseldatei, endgültig | Drücken Sie auf der Seite des Servers auf **Notöffnung...** und dann auf **Meine Geräte fragen**. Drücken Sie auf einem der Geräte, bei denen Sie den Haken gesetzt haben, auf **Erlauben**. Der Server ist offen, bis er das nächste Mal startet. Richten Sie in dieser Zeit mit **Schlösser ändern...** neue Schlösser ein. |
| Das Token wurde gestohlen | Öffnen Sie auf der Seite des Servers **Schlösser ändern...**, drücken Sie bei ihm auf **Von der Liste nehmen** und dann auf **Schlösser ändern**. Ändern Sie auch das Passwort Ihres WLANs. |
| Das NAS wurde gestohlen | Löschen Sie die Schlüsseldatei, halten Sie an jedem Token **BOOT** zehn Sekunden lang gedrückt, und entfernen Sie den Server auf jedem Gerät (**Datei > Einstellungen > Live Sync**, auswählen, **Entfernen**). Ihre Geräte haben vollständige Kopien, und Sie können weiterschreiben. Projekte, die **nicht** verschlüsselt waren, kann der Dieb lesen. |
| Das NAS ist kaputt | Von Ihrem Text ist nichts verloren: Ihre Geräte haben vollständige Kopien und machen ohne den Server weiter. Lassen sich die beiden Ordner noch lesen, dann kopieren Sie sie auf das neue NAS und starten Sie den Server dort mit demselben Compose-Text. Wenn nicht, richten Sie einen neuen Server ein (Kapitel 2), entfernen Sie den alten auf jedem Gerät, lassen Sie die Geräte ein, und legen Sie die Projekte noch einmal auf den Server. |
| Eines Ihrer Geräte wurde gestohlen | Drücken Sie auf der Seite des Servers bei diesem Gerät auf **Entfernen...**. Öffnen Sie dann **Schlösser ändern...**, und drücken Sie am Ende jener Seite auf **Schlösser ändern**: Sein Schlüssel öffnet dort kein Schloss mehr. Nehmen Sie ihm auf einem Ihrer anderen Geräte den Zugang zu jedem verschlüsselten Projekt (**Datei > Einstellungen > Verschlüsselung > Geräte...**, **Entfernen...**), und entfernen Sie es unter **Datei > Einstellungen > Live Sync**. |
| Jedes Gerät, das die Schlösser erlauben | Öffnen Sie auf der Seite des Servers **Kein erlaubtes Gerät ist mehr da...**, und drücken Sie auf **Projekte beiseitelegen**. Nichts wird gelöscht. Richten Sie danach neue Schlösser mit den Geräten ein, die Sie jetzt haben. Entfernen Sie auf jedem davon den Server (**Datei > Einstellungen > Live Sync**, **Entfernen**), koppeln Sie ihn neu, und legen Sie Ihre verschlüsselten Projekte noch einmal auf ihn. Ein Projekt, das auf keinem davon ist, kommt aus seiner neuesten Sicherung zurück, mit den sechs Wörtern seines Blatts. |
| Das Wiederherstellungsblatt eines Projekts, oder jemand hat es gesehen | Auf einem Gerät, das das Projekt öffnet: **Datei > Einstellungen > Verschlüsselung > Neue Wiederherstellungswörter...**, und schreiben Sie das neue Blatt. Die alten Wörter öffnen keine der Sicherungen, die von da an gemacht werden. |
| Alle Ihre Geräte | Die sechs Wörter öffnen jede Sicherung, auf jedem Computer: **Datei > Sichern > Aus Sicherung wiederherstellen...**, **Andere Sicherungsdatei...**. |
| Alle Ihre Geräte und das Blatt | Den verschlüsselten Text kann niemand mehr öffnen. Deshalb ist das Papier so wichtig. |

Drücken Sie bei einer Notöffnung oder bei anderen Schlössern nur dann auf **Erlauben**, wenn Sie das gerade selbst verlangt haben.

## 10. Wenn etwas nicht geht

**Die Seite des Servers öffnet sich nicht.**

- Läuft der Container (Docker-App, **Container**)? Hält er immer wieder an, dann steht der Grund in seinem **Protokoll**.
- Beginnt die Adresse mit `http://` (nicht `https://`), und endet sie mit `:50575`?
- Ist Ihr Gerät im selben Netz und nicht im Gast-WLAN?

**Der Container startet nicht.** Die üblichen Gründe: Ein Ordner im Compose-Text ist nicht da oder falsch geschrieben; die Leerzeichen am Anfang einer Zeile wurden geändert; das Passwort ist kürzer als 8 Zeichen oder enthält `$`, `"` oder `\`.

**Der Server erscheint bei „Gerät koppeln“ nicht in der Liste.** Nehmen Sie **Per Adresse verbinden...** und geben Sie die Adresse des NAS ein. Hat das NAS eine Firewall, dann muss sie diese Ports aus Ihrem Heimnetz hereinlassen:

| Port | Wofür |
|:---|:---|
| 50573, TCP | die Projekte |
| 50577, TCP | die verschlüsselten Projekte |
| 5353, UDP | den Server finden |
| 50575, TCP | die Seite des Servers |
| 50578, UDP | die Antworten des Tokens |

**„Auf den Server legen...“ ist grau.** Live Sync muss eingeschaltet sein, ein Server muss mit diesem Gerät gekoppelt sein, und das Projekt darf nicht von einem anderen Gerät gehostet werden.

**Die verschlüsselten Projekte bleiben zu.** Die Seite sagt unter **Verschlüsselte Projekte**, welches Schloss fehlt. Bei **Ihre eigenen Geräte** nennt sie die Geräte: Starten Sie {{APP}} auf irgendeinem von ihnen, in Ihrem Heimnetz, und drücken Sie auf der Seite **Datei > Einstellungen > Live Sync** auf **Jetzt starten**, wenn Sie diese Schaltfläche sehen.

**Die Schlösser werden nicht geändert.** Die Seite wartet auf ein Ja auf einem der Geräte, die die Schlösser bisher erlauben (6.8), und sie sagt bei jedem, was es tut. Fragt ein Gerät binnen einer Minute nichts, dann drücken Sie dort auf der Seite **Datei > Einstellungen > Live Sync** auf **Jetzt starten**, wenn Sie diese Schaltfläche sehen. Ist keines dieser Geräte mehr da, siehe Kapitel 9.

**Ein beigetretenes Projekt lässt sich nicht mehr öffnen.** {{APP}} bietet dann **Einem Projekt beitreten...** an. Wählen Sie das Projekt in der Liste, drücken Sie auf **Verlassen...**, und treten Sie ihm noch einmal bei.

**Ein Gerät zeigt die verschlüsselten Projekte nicht an.** Sehen Sie zuerst auf die Seite des Servers: Sie werden nur angezeigt, solange die Schlösser offen sind. {{APP}} muss auf dem Gerät 0.113 oder neuer sein. Ein Projekt aus der Zeit vor 0.113, das Sie nicht umgestellt haben, braucht einen Haken für das Gerät (6.3).

**Ein Gerät wartet darauf, in ein verschlüsseltes Projekt eingelassen zu werden.** Starten Sie {{APP}} auf einem Gerät, das das Projekt schon öffnet: Dort erscheint die Frage. Haben Sie sie geschlossen, finden Sie sie im Menü der Schaltfläche **Live Sync** unter **Zugang zu Projekten...**. Ist kein solches Gerät zur Hand, wählen Sie auf dem neuen **Die sechs Wörter eingeben...**.

**Die Schlüsseldatei wird nicht gefunden.** Öffnen Sie dieselbe Adresse an einem Computer, mit demselben Benutzernamen. Sehen Sie die Datei dort, dann lesen Sie die Meldung auf der Seite des Servers: Sie sagt, ob das Gerät nicht antwortet, das Passwort falsch ist oder die Datei nicht da ist.

**Das Token wird nicht gefunden.** Sehen Sie auf sein Licht (7.5). Geht es langsam an und aus, ist es im WLAN: Geben Sie seine Adresse auf der Seite ein. Manche Router trennen Geräte im WLAN von denen am Kabel; das NAS muss das Token erreichen können.

**Ein Gerät sagt, dass die Versionen nicht zusammenpassen.** Bringen Sie den Server und alle Geräte auf dieselben ersten beiden Zahlen (Kapitel 4).

## 11. Was ausprobiert wurde, und was nicht

Bis zum 2026-12-29 wurde an einem echten NAS von UGREEN mit einer echten Platine ausprobiert: den Server starten, die eigene Seite des Tokens für das WLAN (7.3), das Token koppeln, ein verschlüsseltes Projekt auf den Server legen, das Schließen zehn Minuten nach dem Herausziehen des Tokens und das Öffnen nach dem Wiedereinstecken. An echten Geräten noch nicht ausprobiert: Ersatz-Token und ein Neustart des Servers, während das Token da ist; das wurde nur in einem Testaufbau ausprobiert. Dasselbe gilt für die neuen Schlüssel von 0.113 (Kapitel 5) und für das Tablet allein mit dem Server (6.6). Andere NAS und andere Platinen wurden gar nicht ausprobiert.
