#!/usr/bin/env python3
"""cook_be.py - convierte Srb2.srb (little endian, como en el PC) en un WAD "big endian".

Solo sirve para PROBAR el orden de bytes del motor sin tener una N64: se compila el motor del PC con
-D__BIG_ENDIAN__ (SHORT()/LONG() cambian el orden de los bytes, como en la consola) y se le da este WAD invertido.
Si el motor pinta exactamente los mismos fotogramas que con el WAD normal, todo lo que lee del WAD lo hace bien.

Se invierten los campos de varios bytes de: cabecera y directorio del WAD, lumps de mapa (THINGS, LINEDEFS, SIDEDEFS,
VERTEXES, SEGS, SSECTORS, NODES, SECTORS, BLOCKMAP), TEXTURE1/TEXTURE2, PNAMES, las imagenes de la consola (pic_t) y todas las imagenes (patch_t).
El resto (sonidos, musica, paletas, flats, texto) no lleva campos de varios bytes que lea el motor con SHORT()/LONG().

uso: cook_be.py Srb2.srb Srb2_be.srb
"""
import struct
import sys


def swap_shorts(d, off, n):
    for i in range(n):
        a = off + 2 * i
        d[a], d[a + 1] = d[a + 1], d[a]


def swap_ints(d, off, n):
    for i in range(n):
        a = off + 4 * i
        d[a:a + 4] = d[a:a + 4][::-1]


def is_patch(d):
    """True si el lump es un patch_t valido (imagen de Doom): cabecera, indice de columnas y columnas bien formadas."""
    n = len(d)
    if n < 12:
        return False
    w, h, lo, to = struct.unpack_from('<hhhh', d, 0)
    if not (1 <= w <= 2048 and 1 <= h <= 2048):
        return False
    base = 8 + 4 * w
    if base >= n:
        return False
    offs = struct.unpack_from('<%di' % w, d, 8)
    for o in offs:
        if o < base or o >= n:
            return False
        p = o
        while True:
            if p >= n:
                return False
            if d[p] == 0xFF:
                break
            if p + 3 >= n:
                return False
            p += 4 + d[p + 1]
    return True


def cook(name, d):
    d = bytearray(d)
    n = len(d)
    if name == 'THINGS':
        swap_shorts(d, 0, n // 10 * 5)
    elif name == 'LINEDEFS':
        swap_shorts(d, 0, n // 14 * 7)
    elif name == 'SIDEDEFS':
        for i in range(n // 30):
            swap_shorts(d, i * 30, 2)
            swap_shorts(d, i * 30 + 28, 1)
    elif name == 'VERTEXES':
        swap_shorts(d, 0, n // 4 * 2)
    elif name == 'SEGS':
        swap_shorts(d, 0, n // 12 * 6)
    elif name == 'SSECTORS':
        swap_shorts(d, 0, n // 4 * 2)
    elif name == 'NODES':
        swap_shorts(d, 0, n // 28 * 14)
    elif name == 'SECTORS':
        for i in range(n // 26):
            swap_shorts(d, i * 26, 2)
            swap_shorts(d, i * 26 + 20, 3)
    elif name == 'BLOCKMAP':
        swap_shorts(d, 0, n // 2)
    elif name == 'PNAMES':
        swap_ints(d, 0, 1)
    elif name in ('CONSBACK', 'CBLEFT', 'CBRIGHT'):      # pic_t: width (short), reserved0, mode, height (short), datos
        swap_shorts(d, 0, 1)
        swap_shorts(d, 4, 1)
    elif name in ('TEXTURE1', 'TEXTURE2'):
        num = struct.unpack_from('<i', d, 0)[0]
        offs = list(struct.unpack_from('<%di' % num, d, 4))
        for o in offs:                       # maptexture_t: name[8], masked(int), width, height, columndirectory(int), patchcount, patches[]
            swap_ints(d, o + 8, 1)
            swap_shorts(d, o + 12, 2)
            swap_ints(d, o + 16, 1)
            pc = struct.unpack_from('<h', d, o + 20)[0]
            swap_shorts(d, o + 20, 1)
            for j in range(pc):              # mappatch_t: originx, originy, patch, stepdir, colormap (5 shorts)
                swap_shorts(d, o + 22 + 10 * j, 5)
        swap_ints(d, 0, 1 + num)
    elif is_patch(d):
        w = struct.unpack_from('<h', d, 0)[0]
        swap_shorts(d, 0, 4)
        swap_ints(d, 8, w)
    else:
        return bytes(d), False
    return bytes(d), True


def main():
    src, dst = sys.argv[1], sys.argv[2]
    wad = bytearray(open(src, 'rb').read())
    magic, numlumps, infoofs = struct.unpack_from('<4sii', wad, 0)
    assert magic in (b'IWAD', b'PWAD'), magic
    out = bytearray(wad)
    stats = {}
    for i in range(numlumps):
        pos, size, nm = struct.unpack_from('<ii8s', wad, infoofs + 16 * i)
        name = nm.split(b'\0')[0].decode('latin-1').upper()
        if size > 0:
            data, changed = cook(name, wad[pos:pos + size])
            out[pos:pos + size] = data
            if changed:
                kind = name if name in ('THINGS', 'LINEDEFS', 'SIDEDEFS', 'VERTEXES', 'SEGS', 'SSECTORS', 'NODES',
                                         'SECTORS', 'BLOCKMAP', 'PNAMES', 'TEXTURE1', 'TEXTURE2', 'CONSBACK', 'CBLEFT', 'CBRIGHT') else 'patch'
                stats[kind] = stats.get(kind, 0) + 1
        # entrada del directorio: filepos y size en big endian
        out[infoofs + 16 * i:infoofs + 16 * i + 4] = struct.pack('>i', pos)
        out[infoofs + 16 * i + 4:infoofs + 16 * i + 8] = struct.pack('>i', size)
    out[0:12] = struct.pack('>4sii', magic, numlumps, infoofs)
    open(dst, 'wb').write(out)
    print('lumps:', numlumps, ' invertidos:', stats)


if __name__ == '__main__':
    main()
