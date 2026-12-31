# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""text.py <name>: libs/video/<name>.hlsl -> libs/video/<name>_hlsl.h, the shader's text as the program holds it (g_<name>_text)."""
import os, sys
n = sys.argv[1]; d = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'libs', 'video'); s = open(os.path.join(d, n + '.hlsl'), encoding='utf-8').read().split('\n')
q = '\n'.join('"%s\\n"' % l.replace('\\', '\\\\').replace('"', '\\"') for l in s if l.strip())
open(os.path.join(d, n + '_hlsl.h'), 'w', encoding='utf-8', newline='\n').write('/* made from %s.hlsl by tools/evil_bench/text.py: change that one */\nstatic const char g_%s_text[] =\n%s;\n' % (n, n.replace('rsx_', ''), q)); print(n, len(q))
