# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""hlsl_text.py <file.hlsl> <file.h> <name>: the text of a shader file as one string constant of C. Comments and empty lines are left out."""
import re, sys
src, out, name = sys.argv[1:4]
text = re.sub(r'/\*.*?\*/', '', open(src, encoding='utf-8').read(), flags=re.S)
lines = [re.sub(r'[ \t]+$', '', l) for l in text.splitlines()]
with open(out, 'w', encoding='utf-8', newline='\n') as f:
    f.write('/* made by tools/hlsl_text.py from %s: do not edit */\nstatic const char %s[] =\n' % (src.replace('\\', '/').split('/')[-1], name))
    for l in lines:
        l = l.strip()
        if l: f.write('    "%s\\n"\n' % l.replace('\\', '\\\\').replace('"', '\\"'))
    f.write('    ;\n')
