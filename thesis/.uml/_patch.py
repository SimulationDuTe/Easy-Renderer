# -*- coding: utf-8 -*-
p = 'staruml.py'
s = open(p, encoding='utf-8').read()
b = s
s = s.replace('    # Liang-Barsky against a slightly inset rectangle so touching borders is ok\n    eps = 2.0',
              '    # Liang-Barsky against a slightly inset rectangle so touching borders is ok\n    eps = 1.0')
assert s != b
open(p, 'w', encoding='utf-8').write(s)

p = 'fig_ds.py'
s = open(p, encoding='utf-8').read()
b = s
s = s.replace('relation(g, [(420, 609), (420, 700), (1060, 700), (1060, 940), (1040, 940)],',
              'relation(g, [(420, 609), (420, 700), (910, 700), (910, 940)],')
assert s != b
open(p, 'w', encoding='utf-8').write(s)
print('ok')
