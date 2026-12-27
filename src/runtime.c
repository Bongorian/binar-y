// Compiler-generated struct assignments on ARM926 may call these helpers.
#include <stddef.h>

void *memcpy(void *restrict dst, const void *restrict src, size_t n) {
    unsigned char *d=dst;
    const unsigned char *s=src;
    // The audio path stages aligned Voice and FxState structs. Keep the
    // byte path for packed data and tails. Word access needs ARM alignment.
    typedef unsigned Word __attribute__((may_alias));
    if (!(((size_t)d | (size_t)s) & 3u)) {
        while (n>=4) {
            *(Word *)d=*(const Word *)s;
            d+=4; s+=4; n-=4;
        }
    }
    while (n--) *d++=*s++;
    return dst;
}
void *memset(void *dst, int c, size_t n) {
    unsigned char *d=dst;
    while (n--) *d++=(unsigned char)c;
    return dst;
}
