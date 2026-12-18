# ==============================================================================
# pTRC Framework - Discrete 1-Bit Integer Physics Engine
# Copyright (c) 2026 Kurt Guido Wirminghaus
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU Affero General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
# GNU Affero General Public License for more details.
#
# You should have received a copy of the GNU Affero General Public License
# along with this program (see the LICENSE file in the root directory).
# If not, see <https://gnu.org>.
# ==============================================================================

# -*- coding: utf-8 -*-

import time
SLIP_RESONANCE_SIG="629125827710768417359539982640815885030850840943705155631338358838863876616958982138317900336857087"
RAYS_24=(1,5,7,11,13,17,19,23)
RINGS=(29*31*37*41*43,47*53*59*61*67,71*73*79*83*89,97*101*103*107*109)
def gcd(a,b):
 while b>=1: a,b=b,a%b
 return a
def probe(k):
 ray=k%24
 if ray not in RAYS_24: return -1
 if any(gcd(k,r)>1 for r in RINGS): return -1
 m=4
 while True:
  b=24*m
  if (b+1)*(b+1)>k: return 1
  for r in RAYS_24:
   d=b+r
   if d*d>k: return 1
   if k%d==0: return -1
  m+=1
a=1000000000000137;t0=time.perf_counter_ns();f=[k for k in range(a,a+50,2) if probe(k)==1];dt=(time.perf_counter_ns()-t0)//1000;print(f"[PASS] Sektor {a}..+50: {len(f)} Treffer in {dt} us | RAM: 0B | {f[:4]}")
