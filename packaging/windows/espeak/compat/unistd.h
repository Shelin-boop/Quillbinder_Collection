/* The few POSIX names that espeak-ng 1.51's library uses, for Microsoft's C compiler (Quillbinder,
   packaging/windows/espeak/CMakeLists.txt). Only the text-to-phonemes part is built: no audio, no sleeping thread. */
#ifndef QB_ESPEAK_COMPAT_UNISTD_H
#define QB_ESPEAK_COMPAT_UNISTD_H
#include <io.h>
#include <process.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#ifndef S_ISDIR
#define S_ISDIR(m) (((m) & _S_IFMT) == _S_IFDIR)
#endif
#ifndef S_ISREG
#define S_ISREG(m) (((m) & _S_IFMT) == _S_IFREG)
#endif
/* (speech.c includes <windows.h> on Windows before it uses these) */
#define usleep(us) Sleep((unsigned long)((us) / 1000))
#define sleep(s) Sleep((unsigned long)((s) * 1000))
/* GNU's strerror_r(errnum, buf, len), used as a statement in error.c; strerror_s takes (buf, len, errnum) */
#define strerror_r(e, b, l) strerror_s((b), (l), (e))
#endif
