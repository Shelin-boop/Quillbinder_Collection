/* strcasecmp and strncasecmp for Microsoft's C compiler (Quillbinder, packaging/windows/espeak/CMakeLists.txt) */
#ifndef QB_ESPEAK_COMPAT_STRINGS_H
#define QB_ESPEAK_COMPAT_STRINGS_H
#include <string.h>
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#endif
