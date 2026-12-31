kind: fixed
areas: behavior
files: src/core/crypto/OpenPgp.cpp, src/core/crypto/OpenPgp.h, src/core/collab/Reseal.cpp
suites: v0114e, v0114b, v0990e, v0112n
state: finished

An encrypted file of more than 32 kB whose size inside the encryption was an exact multiple of 32768 bytes was refused as damaged although it was intact, in every version since 0.99.0. The library is patched and reads it, and the program writes no file of that size any more, so earlier versions read every new one.
