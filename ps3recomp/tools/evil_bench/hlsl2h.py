# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""hlsl2h.py: shader texts as C strings (own shaders only). Two ways:
  hlsl2h.py <file.hlsl>                                      <file>_hlsl.h with g_evl_hlsl beside it, without comments (the light)
  hlsl2h.py <in.hlsl> <name> [<in2.hlsl> <name2> ...] > out.h      several texts to stdout (the relief)"""
import os, re, sys
def text(lines): return ['"%s\\n"' % l.replace('\\', '\\\\').replace('"', '\\"') for l in lines]
a = sys.argv[1:]
if len(a) == 1:
    f = a[0]; b = os.path.splitext(f)[0]; n = os.path.basename(b); s = re.sub(r'/\*.*?\*/', '', open(f, encoding='utf-8').read(), flags=re.S)
    out = ['/* %s_hlsl.h: made from %s by tools/evil_bench/hlsl2h.py. Change that file, not this one. */' % (n, os.path.basename(f)), 'static const char g_evl_hlsl[] =']
    open(b + '_hlsl.h', 'w', encoding='utf-8', newline='\n').write('\n'.join(out + text([l.rstrip() for l in s.split('\n') if l.strip()])) + ';\n')
else:
    print('/* made by tools/evil_bench/hlsl2h.py; do not edit */')
    for f, n in zip(a[::2], a[1::2]):
        print('static const char %s[] =' % n)
        for l in text([l.rstrip() for l in open(f, encoding='utf8').read().split('\n') if l.strip() and not l.lstrip().startswith('//')]): print(l)
        print(';')
