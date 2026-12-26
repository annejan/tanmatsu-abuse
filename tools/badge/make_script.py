#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
import random,sys
# make_script.py <seed> <seconds> [start ms]: keys for a run through a level,
# for script.txt (components/abuse/port/ab_script.h): Escape ends the title,
# Enter starts the game, then it walks, jumps, aims and fires at random.
# The same seed gives the same keys.
r=random.Random(int(sys.argv[1])); end=int(sys.argv[2])*1000; t=int(sys.argv[3]) if len(sys.argv)>3 else 1000
wait=3000
print(f"{t} key 41"); t+=wait
print(f"{t} key 40"); t+=500
print(f"{t} key 40"); t+=1500
ev=[]; right=True
x=t
while x<end:
    d=r.randint(900,4000); k=7 if r.random()<0.65 else 4
    ev+=[(x,f"down {k}"),(x+d,f"up {k}")]; x+=d+20
x=t
while x<end:
    d=r.randint(200,900); ev+=[(x,"down 26"),(x+d,"up 26")]; x+=d+r.randint(100,1200)
x=t
while x<end:
    d=r.randint(500,2500); ev+=[(x,"down 44"),(x+d,"up 44")]; x+=d+r.randint(50,900)
x=t
while x<end:
    k=r.choice([79,80,81,82]); d=r.randint(60,500); ev+=[(x,f"down {k}"),(x+d,f"up {k}")]; x+=d+r.randint(100,900)
x=t+3000
while x<end:
    ev+=[(x,"shot")]; x+=(end-t)//4
for a,b in sorted(ev): 
    if a<end: print(a,b)
print(end,"end")
