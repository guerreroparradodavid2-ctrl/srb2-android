// byteptr.h - lectura/escritura de bytes en un buffer (paquetes, demos, partidas).
// Reescrito para compiladores modernos: sin "cast como lvalue", sin accesos desalineados
// (memcpy) y con tamanos fijos de 8/16/32 bits, tambien en maquinas de 64 bits.
#ifndef __BYTEPTR_H__
#define __BYTEPTR_H__
#include <string.h>

#define WRITEBYTE(p,b)      do { *(byte *)(p) = (byte)(b); (p) = (void *)((byte *)(p) + 1); } while (0)
#define WRITECHAR(p,b)      do { *(char *)(p) = (char)(b); (p) = (void *)((byte *)(p) + 1); } while (0)
#define WRITESHORT(p,b)     do { short _wv = (short)(b);            memcpy((void *)(p), &_wv, 2); (p) = (void *)((byte *)(p) + 2); } while (0)
#define WRITEUSHORT(p,b)    do { USHORT _wv = (USHORT)(b);          memcpy((void *)(p), &_wv, 2); (p) = (void *)((byte *)(p) + 2); } while (0)
#define WRITELONG(p,b)      do { int _wv = (int)(b);                memcpy((void *)(p), &_wv, 4); (p) = (void *)((byte *)(p) + 4); } while (0)
#define WRITEULONG(p,b)     do { ULONG _wv = (ULONG)(b);            memcpy((void *)(p), &_wv, 4); (p) = (void *)((byte *)(p) + 4); } while (0)
#define WRITEFIXED(p,b)     do { fixed_t _wv = (fixed_t)(b);        memcpy((void *)(p), &_wv, 4); (p) = (void *)((byte *)(p) + 4); } while (0)
#define WRITEANGLE(p,b)     do { angle_t _wv = (angle_t)(b);        memcpy((void *)(p), &_wv, 4); (p) = (void *)((byte *)(p) + 4); } while (0)
#define WRITESTRING(p,b)    { int tmp_i=0; do { WRITECHAR(p,b[tmp_i]); } while(b[tmp_i++]); }
#define WRITESTRINGN(p,b,n) { int tmp_i=0; do { WRITECHAR(p,b[tmp_i]); if(!b[tmp_i]) break;tmp_i++; } while(tmp_i<n); }

#define READBYTE(p)         ({ byte   _rv = *(byte *)(p); (p) = (void *)((byte *)(p) + 1); _rv; })
#define READCHAR(p)         ({ char   _rv = *(char *)(p); (p) = (void *)((byte *)(p) + 1); _rv; })
#define READSHORT(p)        ({ short  _rv; memcpy(&_rv, (void *)(p), 2); (p) = (void *)((byte *)(p) + 2); _rv; })
#define READUSHORT(p)       ({ USHORT _rv; memcpy(&_rv, (void *)(p), 2); (p) = (void *)((byte *)(p) + 2); _rv; })
#define READLONG(p)         ({ int    _rv; memcpy(&_rv, (void *)(p), 4); (p) = (void *)((byte *)(p) + 4); _rv; })
#define READULONG(p)        ({ ULONG  _rv; memcpy(&_rv, (void *)(p), 4); (p) = (void *)((byte *)(p) + 4); _rv; })
#define READFIXED(p)        ({ fixed_t _rv; memcpy(&_rv, (void *)(p), 4); (p) = (void *)((byte *)(p) + 4); _rv; })
#define READANGLE(p)        ({ angle_t _rv; memcpy(&_rv, (void *)(p), 4); (p) = (void *)((byte *)(p) + 4); _rv; })
#define READSTRING(p,s)     { int tmp_i=0; do { s[tmp_i]=READBYTE(p);  } while(s[tmp_i++]); }
#define SKIPSTRING(p)       while(READBYTE(p))

#endif
