/* The byte-order names that espeak-ng 1.51 uses, for Microsoft's C compiler on x64 (Quillbinder,
   packaging/windows/espeak/CMakeLists.txt): little-endian, so the little-endian conversions are no-ops. */
#ifndef QB_ESPEAK_COMPAT_ENDIAN_H
#define QB_ESPEAK_COMPAT_ENDIAN_H
#include <stdlib.h>
#define LITTLE_ENDIAN 1234
#define BIG_ENDIAN 4321
#define BYTE_ORDER LITTLE_ENDIAN
#define le16toh(x) ((unsigned short)(x))
#define le32toh(x) ((unsigned int)(x))
#define le64toh(x) ((unsigned long long)(x))
#define htole16(x) ((unsigned short)(x))
#define htole32(x) ((unsigned int)(x))
#define htole64(x) ((unsigned long long)(x))
#define be16toh(x) _byteswap_ushort((unsigned short)(x))
#define be32toh(x) _byteswap_ulong((unsigned long)(x))
#define be64toh(x) _byteswap_uint64((unsigned long long)(x))
#define htobe16(x) _byteswap_ushort((unsigned short)(x))
#define htobe32(x) _byteswap_ulong((unsigned long)(x))
#define htobe64(x) _byteswap_uint64((unsigned long long)(x))
#endif
