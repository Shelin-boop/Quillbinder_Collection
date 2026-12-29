Do you own a **NAS**, a small server with disks that runs all day? Then it can keep your shared projects. **{{APP}} Server** runs on it as a Docker container. Your devices find the newest text there even when all the others are off, and it makes a backup every hour in which you wrote something.
**Encrypted projects** can go there as well. The server can read them only while its **locks** are open, and what opens them is not on the NAS. You choose from three kinds, and all that you choose have to be there:
- **your own devices**: any one of those that you tick, once after each start of the server. None of them has to stay on;
- **a key file** in a folder of another device in your home;
- **a token**: a small board (ESP32) on a USB charger. Pull it out, and ten minutes later the encrypted projects are locked.
A stolen NAS then shows nobody your texts.
**Try it:** open **Help > NAS Server and Encryption Guide**. It goes step by step through the Docker app, encryption, the locks, and the token, and it has buttons that copy the texts you need. You need no experience with any of it, and you can stop after each chapter.
- The NAS needs an Intel or AMD processor and an app for Docker.
- Keep a copy of the backups in a second place. A NAS can break, too.
