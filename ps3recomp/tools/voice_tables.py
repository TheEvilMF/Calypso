# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Writes libs/audio/voice_codec_tables.h: voice_tables.py voice_codec_tables.h [counts.txt]

counts.txt comes from tests/test_voice_codec.c built with VC_TRAIN (train); without it the tables are a guess to begin with.
Trained tables belong to the program for good: players with others cannot hear each other.
"""
import math,sys,numpy as np
KINDS,LEVELS,SIDES,UNDER=24,24,8,5; T=0.64
lam=[0.13*(14/0.13)**(c/(KINDS-1)) for c in range(KINDS)]
def dist(l): return 1-math.exp(-T/l), math.exp(-1/l)
kind=[tuple(min(32700,max(8,round(v*32768))) for v in dist(l)) for l in lam]
means=[(1-p)/(1-t) for p,t in (dist(l) for l in lam)]
def nearest(m): return min(range(KINDS), key=lambda c: abs(math.log(max(m,1e-5))-math.log(means[c])))
def mean_of(l): p,t=dist(l); return (1-p)/(1-t)
base=np.array([[[mean_of(0.62*2**((L-UNDER)/4)) for s in range(SIDES)] for L in range(LEVELS)] for t in range(2)])
env=np.ones((2,16))
if len(sys.argv)>2:
    d=np.loadtxt(sys.argv[2]); n=2*LEVELS*SIDES
    cc=d[:n].reshape(2,LEVELS,SIDES,2); env=d[n:,0].reshape(2,16)
    # the average for each place, pulled to a smooth plane where little was seen
    for t in range(2):
        c=cc[t]; pts=[(L,s,c[L,s,0],math.log((c[L,s,1]+.05)/(c[L,s,0]+1))) for L in range(LEVELS) for s in range(SIDES) if c[L,s,0]>50]
        A=np.array([[1,L,L*L,s,s*s,L*s] for L,s,_,_ in pts],float); w=np.sqrt(np.array([min(p[2],20000) for p in pts])); y=np.array([p[3] for p in pts])
        k=np.linalg.lstsq(A*w[:,None],y*w,rcond=None)[0]
        for L in range(LEVELS):
            for s in range(SIDES):
                pl=math.exp(min(3,float(np.dot(k,[1,L,L*L,s,s*s,L*s])))); n0=400; base[t,L,s]=(c[L,s,1]+n0*pl)/(c[L,s,0]+n0)
            for s in range(1,SIDES): base[t,L,s]=max(base[t,L,s],base[t,L,s-1])
with open(sys.argv[1],'w',newline='\n') as f:
    f.write("/* Written by tools/voice_tables.py from what tests/test_voice_codec.c (train) has counted in speech. Whole numbers: they are a part of the packets' language, another\n * table is another language (np_vlan's version has to go up then). */\n")
    f.write('static const uint16_t k_kind[KINDS][2] = {      /* how much of 32768 is zero, and how much of the rest goes on to the next size */\n    ')
    f.write(',\n    '.join(', '.join('{ %d, %d }'%k for k in kind[i:i+8]) for i in range(0,KINDS,8))+' };\n')
    f.write('static const uint8_t k_kind_of[2][LEVELS][SIDES] = {      /* first frame of a packet, the others; by how far the band stands over its step, and by the lines beside */\n    ')
    f.write(',\n    '.join('{ '+',\n      '.join(', '.join('{ '+', '.join('%d'%nearest(base[t,L,s]) for s in range(SIDES))+' }' for L in range(l,l+4)) for l in range(0,LEVELS,4))+' }' for t in range(2))+' };\n')
    f.write('static const uint16_t k_env[2][16] = {      /* the loudness against its guess, -7 to 7 steps and "something else": first frame of a packet, the others */\n    ')
    rows=[]
    for i in range(2):
        e=env[i]+env[i].sum()*0.0008+0.5; e=e/e.sum(); v=[max(12,int(round(x*32768))) for x in e]; v[int(np.argmax(v))]+=32768-sum(v); rows.append('{ '+', '.join(map(str,v))+' }')
    f.write(',\n    '.join(rows)+' };\n')
