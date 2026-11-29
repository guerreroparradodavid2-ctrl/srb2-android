#!/usr/bin/env python3
"""Copia el codigo de SRB2 Demo 4.1 (Doom Legacy 1.30) a engine/ con nombres en minusculas,
saltos de linea LF y los #include en minusculas (el codigo original es de Windows)."""
import os, re, sys
src, dst = sys.argv[1], sys.argv[2]
os.makedirs(dst, exist_ok=True)
n = 0
for name in sorted(os.listdir(src)):
    p = os.path.join(src, name)
    if not os.path.isfile(p):
        continue
    ext = name.rsplit('.', 1)[-1].lower() if '.' in name else ''
    if ext not in ('c', 'h', 'inc'):
        continue
    txt = open(p, 'rb').read().decode('latin-1').replace('\r\n', '\n').replace('\r', '\n')
    txt = re.sub(r'(#\s*include\s*")([^"]+)(")',
                 lambda m: m.group(1) + m.group(2).lower().replace('\\', '/') + m.group(3), txt)
    with open(os.path.join(dst, name.lower()), 'w', encoding='latin-1', newline='\n') as f:
        f.write(txt)
    n += 1
print(n, 'archivos copiados')
