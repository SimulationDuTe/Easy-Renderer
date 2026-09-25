# -*- coding: utf-8 -*-
p = 'aa_fig_ds.py'
s = open(p, encoding='utf-8').read()
b = s
s = s.replace('relation(g, [(230, 656), (230, 790)]', 'relation(g, [(230, 662), (230, 790)]')
s = s.replace('relation(g, [(430, 655), (430, 620), (1450, 620), (1450, 472)],',
              'relation(g, [(430, 662), (430, 740), (1450, 740), (1450, 472)],')
assert s != b
open(p, 'w', encoding='utf-8').write(s)
print('ok')
