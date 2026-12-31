# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
# roof() of tm_look.cpp and tm_newcars_name_up() of tm_newcars_special.cpp with the few lines they need, as files of their own for repairs_test.cpp
import sys, re
s = open(sys.argv[1], encoding='utf8').read(); f = s[s.index('double roof()'):]; f = f[:f.index('\n}') + 3]
line = lambda k: next(q for q in s.splitlines() if q.startswith('constexpr') and re.search(r'\b%s = ' % k, q))
open(sys.argv[2], 'w').write('static struct { uint32_t car; } s_w;\n' + '\n'.join(dict.fromkeys((line('OVER_ROOF'), line('V_TYPE'), line('CONVEX')))) + '\nstatic float rf(uint32_t a) { return tm_float(a); }\nstatic ' + next(q for q in s.splitlines() if re.match(r'(static )?bool ok\(uint32_t', q)).replace('static ', '') + '\n' + f)
s = open(sys.argv[3], encoding='utf8').read(); f = s[s.index('float tm_newcars_name_up('):]; open(sys.argv[4], 'w').write(f[:f.index('\n}') + 3])
