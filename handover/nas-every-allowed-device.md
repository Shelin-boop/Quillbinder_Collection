kind: changed
areas: ui, behavior, file-format
files: nas-server/src/*, nas-server/resources/page.js, src/core/collab/Service.h, src/core/collab/Service.cpp, src/core/collab/Authority.h, src/core/collab/Authority.cpp, src/core/crypto/ProjectCrypto.h, src/core/crypto/ProjectCrypto.cpp
suites: v0112n, v0112t
state: finished

On the server's page you tick every device that may work with your encrypted projects; each of them opens the lock "Your own devices" and reads the projects with its own key, and none has to stay on. Before, the locks knew one key only. Locks from 0.112.0 go on as they are until you change them, and devices with 0.112.0 work with the new server.
