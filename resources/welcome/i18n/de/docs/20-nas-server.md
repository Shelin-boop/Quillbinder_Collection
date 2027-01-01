Haben Sie ein **NAS**, einen kleinen Server mit Festplatten, der den ganzen Tag läuft? Dann kann es Ihre geteilten Projekte aufbewahren. **{{APP}} Server** läuft darauf als Docker-Container. Ihre Geräte finden dort den neuesten Text, auch wenn alle anderen ausgeschaltet sind, und er erstellt in jeder Stunde, in der Sie etwas geschrieben haben, eine Sicherung.
**Das NAS ist der Hauptserver** für jedes Projekt, das Sie darauf legen. Ist es aus, vertritt es eines Ihrer Geräte. Sobald das NAS wieder da ist, bekommt es das Projekt von selbst zurück.
Auch **verschlüsselte Projekte** können dorthin. Der Server kann sie nur lesen, solange seine **Schlösser** offen sind, und was sie öffnet, liegt nicht auf dem NAS. Sie wählen aus drei Arten, und alles, was Sie wählen, muss da sein:
- **Ihre eigenen Geräte**: irgendeines von denen, bei denen Sie den Haken setzen, einmal nach jedem Start des Servers. Keines muss eingeschaltet bleiben;
- **eine Schlüsseldatei** in einem Ordner eines anderen Geräts bei Ihnen zu Hause;
- **ein Token**: eine kleine Platine (ESP32) an einem USB-Ladegerät. Ziehen Sie sie heraus, dann sind die verschlüsselten Projekte zehn Minuten später zugesperrt.
Ein gestohlenes NAS zeigt dann niemandem Ihre Texte.
**Ausprobieren:** Öffnen Sie **Hilfe > Anleitung für NAS-Server und Verschlüsselung**. Sie geht Schritt für Schritt durch alles, und ihre Schaltflächen kopieren die nötigen Texte. Erfahrung brauchen Sie nicht.
- Das NAS braucht einen Prozessor von Intel oder AMD und eine App für Docker.
- Bewahren Sie eine Kopie der Sicherungen an einem zweiten Ort auf. Auch ein NAS kann kaputtgehen.
