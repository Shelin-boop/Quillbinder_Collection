**Encryption** locks a project and its backups so that only your key opens them: for a laptop that can be stolen, or a backup folder in a cloud. It is off until you make keys.
**Try it:** open **File > Options > Encryption** and press **Create Keys...**. A short wizard suggests a passphrase of six words, makes your key and a recovery key, and writes both into a folder, best on a USB stick. Then tick **Encrypted project** or **Encrypted backups**. This project is a good place to practice.
- **Keep the key folder and the passphrases safe.** When both keys or both passphrases are lost, the text is lost. There is no back door.
- **On your other devices**, press **Import Keys...** and choose the same folder. Do not make new keys there.
- An encrypted project can be shared with **Live Sync** and stays encrypted on every device. Encrypt it before you share it.
- You are not locked into {{APP}}: Kleopatra, Gpg4win, and GnuPG open your encrypted backups with your key.
- The program remembers the passphrase in your system's key store or behind a {{APP}} **PIN**, whichever you choose.
- An open project is not protected from someone who sits at your computer.
**Help > NAS Server and Encryption Guide** goes through all of it step by step.
