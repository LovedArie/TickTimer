import sys, json, collections, re
d = json.load(open(sys.argv[1])); pr = d['profile']; nodes = {n['id']: n for n in pr['nodes']}
dt = pr['timeDeltas']; self = collections.Counter()
for s, t in zip(pr['samples'], dt): self[s] += t
parent = {}
for n in pr['nodes']:
    for c in n.get('children', []): parent[c] = n['id']
def name(i):
    f = nodes[i]['callFrame']; return f['functionName'] or '(anon)'
tot = sum(self.values()); byname = collections.Counter(); incl = collections.Counter()
for i, t in self.items():
    byname[name(i)] += t
    seen = set(); j = i
    while j is not None:
        nm = name(j)
        if nm not in seen: incl[nm] += t; seen.add(nm)
        j = parent.get(j)
idle = byname.get('(idle)', 0); prog = byname.get('(program)', 0); gc = byname.get('(garbage collector)', 0)
print(f"wall {d['wall']} ms  sampled {tot/1000:.0f} ms  idle {idle/1000:.0f}  program {prog/1000:.0f}  active {(tot-idle-prog)/1000:.0f} ms")
act = tot - idle - prog
print(" SELF"); 
for n, t in byname.most_common(int(sys.argv[2]) if len(sys.argv) > 2 else 22):
    if n in ('(idle)', '(program)'): continue
    print(f"  {t/1000:8.1f} ms {100*t/act:5.1f}%  {n[:110]}")
pat = sys.argv[3] if len(sys.argv) > 3 else None
print(" INCLUSIVE")
k = 0
for n, t in incl.most_common(400):
    if n in ('(root)', '(idle)', '(program)'): continue
    if pat and not re.search(pat, n): continue
    print(f"  {t/1000:8.1f} ms {100*t/act:5.1f}%  {n[:110]}"); k += 1
    if k >= (int(sys.argv[4]) if len(sys.argv) > 4 else 40): break
