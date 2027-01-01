A **NAS**, a small server with disks that runs all day, can keep your shared projects. **{{APP}} Server** runs on it as a Docker container. Your devices find the newest text there even when all the others are off, and it makes a backup every hour in which you wrote something.
**The NAS is the main server** of every project that you put on it. While it is off, one of your devices stands in for it. As soon as the NAS is there again, it gets the project back by itself.
**Encrypted projects** can go there as well. The server can read them only while its **locks** are open, and what opens them is not on the NAS. You choose from three kinds, and all that you choose have to be there:
- **your own devices**: any one of those that you tick, once after each start of the server. None of them has to stay on;
- **a key file** in a folder of another device in your home;
- **a token**: a small board (ESP32) on a USB charger. Pull it out, and ten minutes later the encrypted projects are locked.
A stolen NAS then shows nobody your texts.
**Try it:** open **Help > NAS Server and Encryption Guide**. It goes step by step through all of it, and its buttons copy the texts you need. You need no experience.
- The NAS needs an Intel or AMD processor and an app for Docker.
- Keep a copy of the backups in a second place. A NAS can break, too.
