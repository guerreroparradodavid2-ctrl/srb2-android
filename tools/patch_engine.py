#!/usr/bin/env python3
"""Parches minimos al motor para compilarlo con un compilador moderno y en 64 bits.
Se aplica despues de prep_engine.py. Cada parche exige que el texto original exista."""
import sys, os
d = sys.argv[1]

def edit(name, old, new, count=1):
    p = os.path.join(d, name)
    s = open(p, encoding='latin-1').read()
    if s.count(old) < 1:
        sys.exit('PARCHE NO ENCAJA en %s: %r' % (name, old[:60]))
    s = s.replace(old, new) if count == 0 else s.replace(old, new, count)
    open(p, 'w', encoding='latin-1', newline='\n').write(s)

# --- tipos de 32 bits (en 64 bits "long" mide 8) ---
edit('doomtype.h', 'typedef unsigned long ULONG;', 'typedef unsigned int ULONG;')
edit('w_wad.h', 'typedef long   lumpnum_t;', 'typedef int    lumpnum_t;')
edit('info.h', '  long          frame;', '  int           frame;')
edit('info.h', '  long          tics;', '  int           tics;')
edit('i_net.h', '    long                id;', '    int                 id;')

# --- macros de lectura/escritura de bytes (el "cast como lvalue" ya no existe en gcc moderno) ---
open(os.path.join(d, 'byteptr.h'), 'w', newline='\n').write(r'''// byteptr.h - lectura/escritura de bytes en un buffer (paquetes, demos, partidas).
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
''')

# --- declaraciones static que chocan con las extern de los .h ---
edit('command.c', 'static consvar_t  *consvar_vars;', 'consvar_t  *consvar_vars;')
edit('d_clisrv.c', 'static ULONG         maketic;', 'ULONG                maketic;')

# --- velocidad del jugador: en el codigo fuente faltan x1,x2,y1,y2 ---
edit('p_user.c',
     'player->speed = (sqrt((abs(x1)*abs(x2)) + (abs(y1)*abs(y2)))); // Player\'s Speed Tails 08-22-2000',
     '{ int rx_ = player->rmomx >> FRACBITS, ry_ = player->rmomy >> FRACBITS;\n'
     '\t  unsigned int sq_ = (unsigned int)(rx_*rx_ + ry_*ry_), r_ = 0, b_ = 1u << 30;\n'
     '\t  while (b_ > sq_) b_ >>= 2;                       /* raiz entera, sin coma flotante */\n'
     '\t  while (b_) { if (sq_ >= r_ + b_) { sq_ -= r_ + b_; r_ = (r_ >> 1) + b_; } else r_ >>= 1; b_ >>= 2; }\n'
     '\t  player->speed = (int)r_; } // Player\'s Speed (distancia de la linea) Tails 08-22-2000')
# --- fpos_t no es un entero en glibc/bionic (solo se usa en la transferencia de ficheros por red) ---
edit('d_netfil.c', '            fpos_t size64=0;\n#endif', '            long size64=0;\n#endif')
edit('d_netfil.c', '        size=fgetpos(transfer[i].currentfile,&size64);', '        size64=ftell(transfer[i].currentfile); size=(size64<0)?-1:0;')
# --- el gestor de memoria (zona) guardaba punteros en enteros de 32 bits ---
edit('z_zone.c', '    ULONG alignmask=(1<<alignbits)-1;\n#define ALIGN(a) (((ULONG)a+alignmask) & ~alignmask)',
                 '    uintptr_t alignmask=(1<<alignbits)-1;\n#define ALIGN(a) (((uintptr_t)(a)+alignmask) & ~alignmask)')
edit('z_zone.c', '    int   basedata;', '    uintptr_t basedata;')
edit('z_zone.c', '        basedata = ALIGN((ULONG)base + sizeof(memblock_t));\n    } while (base->user ||\n             ((ULONG)base)+base->size<basedata+size-sizeof(memblock_t));',
                 '        basedata = ALIGN((uintptr_t)base + sizeof(memblock_t));\n    } while (base->user ||\n             ((uintptr_t)base)+base->size<basedata+size-sizeof(memblock_t));')
edit('z_zone.c', '(int)block->user, block->tag', '(int)(intptr_t)block->user, block->tag')
edit('z_zone.c', '((int)(*(block->user))!=((int)block)+(int)sizeof(memblock_t))', '((intptr_t)(*(block->user))!=((intptr_t)block)+(intptr_t)sizeof(memblock_t))', 0)
edit('z_zone.c', '(unsigned)block->user < 0x100', '(uintptr_t)block->user < 0x100')
s_ = open(os.path.join(d, 'z_zone.c'), encoding='latin-1').read()
if '#include <stdint.h>' not in s_:
    open(os.path.join(d, 'z_zone.c'), 'w', encoding='latin-1', newline='\n').write('#include <stdint.h>\n' + s_)

# --- el menu de controles pasaba un puntero como int ---
edit('m_menu.c', '            if(routine) routine((int)ev);', '            if(routine) ((void (*)(event_t *))routine)(ev);')
# --- punteros devueltos como int (solo se usan como "esta ocupado") ---
edit('p_spec.c', 'return (int)sec->floordata;', 'return sec->floordata != 0;')
edit('p_spec.c', 'return (int)sec->ceilingdata;', 'return sec->ceilingdata != 0;')
edit('p_spec.c', 'return (int)sec->lightingdata;', 'return sec->lightingdata != 0;')
# --- los personajes (.plr) son opcionales: si faltan, el juego usa los sprites de srb2.srb ---
edit('d_main.c', '\tD_AddFile("sonic.plr");\n\tD_AddFile("tails.plr");\n\tD_AddFile("knux.plr");',
                 '\tif (!access("sonic.plr", R_OK)) D_AddFile("sonic.plr");\n\tif (!access("tails.plr", R_OK)) D_AddFile("tails.plr");\n\tif (!access("knux.plr", R_OK)) D_AddFile("knux.plr");')
# --- el gestor de memoria: con punteros de 64 bits los bloques deben ir alineados a 8 bytes ---
edit('z_zone.c', '    size = (size + 3) & ~3;', '    size = (size + 7) & ~7;')
# --- estructura que se lee tal cual del WAD: el puntero obsoleto ocupaba 4 bytes ---
edit('r_data.h', '    void                **columndirectory;      // OBSOLETE', '    int                 columndirectory;        // OBSOLETE (4 bytes en el WAD)')
# --- el codigo de 1999 usa memcpy con zonas que se solapan; hoy hay que usar memmove ---
edit('doomtype.h', '#define __DOOMTYPE__\n', '#define __DOOMTYPE__\n#include <string.h>\n#undef memcpy\n#define memcpy(d,s,n) memmove((d),(s),(n))\n')
# --- tablas de punteros dimensionadas con "4 bytes por puntero" (en 64 bits son 8) ---
edit('r_data.c', '    textures         = Z_Malloc (numtextures*4*5, PU_STATIC, 0);',
                 '    textures         = Z_Malloc (numtextures*(3*sizeof(void*)+2*sizeof(int)), PU_STATIC, 0);')
edit('r_data.c', '    texturecolumnofs = (void*)((int*)textures + numtextures);',
                 '    texturecolumnofs = (void*)((byte*)textures + numtextures*sizeof(void*));')
edit('r_data.c', '    texturecache     = (void*)((int*)textures + numtextures*2);',
                 '    texturecache     = (void*)((byte*)textures + numtextures*2*sizeof(void*));')
edit('r_data.c', '    texturewidthmask = (void*)((int*)textures + numtextures*3);',
                 '    texturewidthmask = (void*)((byte*)textures + numtextures*3*sizeof(void*));')
edit('r_data.c', '    textureheight    = (void*)((int*)textures + numtextures*4);',
                 '    textureheight    = (void*)((byte*)texturewidthmask + numtextures*sizeof(int));')
edit('p_setup.c', 'linebuffer = Z_Malloc (total*4, PU_LEVEL, 0);', 'linebuffer = Z_Malloc (total*sizeof(line_t*), PU_LEVEL, 0);')
# --- Android (bionic) no tiene <linux/ipx.h>: definicion minima de sockaddr_ipx ---
edit('i_tcp.c', '    # ifdef __GLIBC__\n        #include <netipx/ipx.h>\n    #else\n        #include <linux/ipx.h>\n    #endif // glibc',
     '    # ifdef __GLIBC__\n        #include <netipx/ipx.h>\n    #elif defined(__ANDROID__)\n        /* bionic no trae IPX (el kernel moderno tampoco): definicion minima, la red IPX no se usa en Android */\n        struct sockaddr_ipx {\n            unsigned short sipx_family;\n            unsigned short sipx_port;\n            unsigned int   sipx_network;\n            unsigned char  sipx_node[6];\n            unsigned char  sipx_type;\n            unsigned char  sipx_zero;\n        };\n        #ifndef AF_IPX\n        #define AF_IPX 4\n        #endif\n        #ifndef PF_IPX\n        #define PF_IPX AF_IPX\n        #endif\n    #else\n        #include <linux/ipx.h>\n    #endif // glibc')
# --- fotograma de sprite fuera de rango (S_PLAY_FALL2 usa el 32 y la skin tiene 32) ---
edit('r_things.h', 'extern fixed_t          pspritescale;\n',
     'extern fixed_t          pspritescale;\n\n// Limita un fotograma al numero de fotogramas que tiene el sprite (evita leer fuera del arreglo)\nint R_ClampSpriteFrame (spritedef_t* sprdef, int frame);\n')
edit('r_things.c', '//\n// R_ProjectSprite\n',
     '// El estado S_PLAY_FALL2 usa el fotograma 32 pero la skin de Sonic solo tiene 32 (0-31):\n// sin este limite se leia memoria ajena y el juego se caia al empezar a caer (p. ej. tras un muelle).\nint R_ClampSpriteFrame (spritedef_t* sprdef, int frame)\n{\n    frame &= FF_FRAMEMASK;\n    if (frame >= sprdef->numframes)\n        frame = sprdef->numframes - 1;\n    return frame < 0 ? 0 : frame;\n}\n\n//\n// R_ProjectSprite\n')
edit('r_things.c', '    sprframe = &sprdef->spriteframes[ thing->frame & FF_FRAMEMASK];\n',
     '    if (sprdef->numframes < 1)\n        return;\n    sprframe = &sprdef->spriteframes[ R_ClampSpriteFrame(sprdef, thing->frame) ];\n')
edit('r_things.c', '    sprframe = &sprdef->spriteframes[ psp->state->frame & FF_FRAMEMASK ];\n',
     '    sprframe = &sprdef->spriteframes[ R_ClampSpriteFrame(sprdef, psp->state->frame) ];\n')
edit('f_finale.c', '    sprframe = &sprdef->spriteframes[ caststate->frame & FF_FRAMEMASK];\n',
     '    sprframe = &sprdef->spriteframes[ R_ClampSpriteFrame(sprdef, caststate->frame) ];\n')
edit('m_menu.c', '    sprframe  = &sprdef->spriteframes[ multi_state->frame & FF_FRAMEMASK];\n',
     '    sprframe  = &sprdef->spriteframes[ R_ClampSpriteFrame(sprdef, multi_state->frame) ];\n')
# --- una cosa del mapa sin tipo conocido leia mobjinfo[NUMMOBJTYPES] (fuera del arreglo): se ignora, como hacia Doom Legacy ---
edit('p_mobj.c', "    if (i==NUMMOBJTYPES && (!i == 84 || !i == 44)) // Tails 08-05-2001\n",
     "    if (i==NUMMOBJTYPES) // el parche de Tails (!i == 84) nunca se cumplia: se leia mobjinfo[NUMMOBJTYPES], fuera del arreglo\n")
# --- indices fuera de tabla (benignos en 1999, pero indefinidos): seno con angulo sin signo y lastlook=-1 ---
edit('r_main.c', '    sinea = finesine[anglea>>ANGLETOFINESHIFT];\n    sineb = finesine[angleb>>ANGLETOFINESHIFT];\n',
     '    sinea = finesine[((unsigned)anglea)>>ANGLETOFINESHIFT];\n    sineb = finesine[((unsigned)angleb)>>ANGLETOFINESHIFT];\n')
edit('p_enemy.c', '    c = 0;\n    stop = (actor->lastlook-1)&PLAYERSMASK;\n\n    for ( ; ; actor->lastlook = (actor->lastlook+1)&PLAYERSMASK )\n    {\n        if (!playeringame[actor->lastlook])\n            continue;\n\n        if (c++ == 2',
     '    c = 0;\n    actor->lastlook &= PLAYERSMASK;     // lastlook=-1 (aun sin usar) leia playeringame[-1]\n    stop = (actor->lastlook-1)&PLAYERSMASK;\n\n    for ( ; ; actor->lastlook = (actor->lastlook+1)&PLAYERSMASK )\n    {\n        if (!playeringame[actor->lastlook])\n            continue;\n\n        if (c++ == 2')
print('parches aplicados')
