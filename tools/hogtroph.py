#!/usr/bin/env python3
# hogtroph.py native/<game>/trophies.txt -> native/<game>/trophies.c (the ids and conditions for hogtroph.c); checks the list
import sys,re
rows=[l.rstrip('\n').split('|') for l in open(sys.argv[1],encoding='utf-8') if l.strip() and l[0]!='#']; ids=[int(r[0]) for r in rows]
assert ids==list(range(len(rows))),'ids must be 0,1,2...'; assert rows[0][1]=='P' and [r[1] for r in rows].count('P')==1
assert len({r[2] for r in rows})==len(rows) and len({r[3] for r in rows})==len(rows),'names and details must differ'
for r in rows[1:]: assert r[5] and all(re.fullmatch(r'\w+[=><#][^=><#&]+',t) for t in r[5].split('&')),r
pts={'P':0,'G':90,'S':30,'B':15}; print({g:[r[1] for r in rows].count(g) for g in 'PGSB'},'points without platinum',sum(pts[r[1]] for r in rows))
open(sys.argv[1].replace('.txt','.c'),'w').write('// made by hogtroph.py from trophies.txt\ntypedef struct { int id; const char *cond; } hog_trophy;\nconst hog_trophy game_trophies[] = {\n'+''.join('  { %d, "%s" },\n'%(int(r[0]),r[5]) for r in rows[1:])+'  { -1, 0 } };\n')
