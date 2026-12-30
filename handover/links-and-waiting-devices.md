kind: fixed
areas: behavior, protocol, ui
files: src/core/collab/net/Link.h, src/core/collab/net/TlsLink.cpp, src/core/collab/net/MemLink.cpp, src/core/collab/LocalLink.cpp, src/core/collab/HostSession.cpp, src/core/collab/HostSession.h, src/core/collab/KeyAccess.cpp, src/core/collab/KeyAccess.h, src/core/collab/Authority.cpp, src/core/collab/Service.cpp, src/core/collab/ServiceVault.cpp, src/core/crypto/ProjectKeys.cpp, src/core/crypto/ProjectKeys.h, src/core/crypto/KeyStore.cpp, src/ui/EncryptionPage.cpp
suites: ls1, v0113k, v0113s, v0100l, v0113c
state: finished

A device that was updated from 0.112.0 could crash at its first start while its key was being made and the system's key store took its time; a connection stays now until its work is done, and the key is made once. The hosting of a project does not change its place while two devices compare the six digits, and a device that waits for access takes new recovery words without connecting again. One text in File > Options > Encryption is shorter.
