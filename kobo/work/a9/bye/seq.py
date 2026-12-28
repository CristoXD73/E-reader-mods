"""seq.py : the timeline of the fall, about 110 ms per frame."""
import fall as F, numpy as np
K = F.K; T = []
def add(**k): k.setdefault("smoke", len(T) * .8); T.append(K(**k))
S0 = -78
add(walk=0, dx=S0 + 20); add(walk=1, dx=S0 + 10); add(walk=2, dx=S0)                                       # strolling, not a care in the world
add(lean=5, arm=12, arm2=-25, flop=-8, sway=-8, eye="O", kick=(0, 22), dx=S0 + 2)                            # trips
add(lean=14, arm=42, arm2=-60, flop=-16, sway=-14, eye="O", kick=(4, 40), dx=S0 + 10)
add(lean=28, arm=78, arm2=-95, flop=-24, sway=-12, eye="O", kick=(12, 55), dx=S0 + 24, cig=(262, 392, 20))   # the cigarette gets away
add(lean=48, arm=96, arm2=-125, flop=-32, sway=-4, eye="O", kick=(22, 66), dx=S0 + 44, cig=(212, 318, 95))
add(lean=72, arm=104, arm2=-145, flop=-36, sway=14, eye="O", kick=(34, 74), dx=S0 + 66, lift=12, cig=(158, 276, 170))
sm = [(-6, 636, 16), (22, 632, 12)]
add(lean=91, lift=31, squash=.93, arm=96, arm2=-160, flop=38, sway=52, eye="x", kick=(62, 84), cig=(96, 280, 245), fx=(("lines", 196, 596, 74, 122, 35, 145, 7), ("dust", [(-12, 637, 18), (450, 637, 16), (482, 637, 11)])))   # face first
add(lean=89, lift=42, arm=84, arm2=-150, flop=20, sway=46, eye="x", kick=(84, 70), cig=(38, 326, 320), fx=(("lines", 196, 586, 96, 132, 40, 140, 6), ("dust", [(468, 634, 20), (500, 636, 13)])))
add(lean=90, lift=32, arm=90, arm2=-120, flop=-6, sway=50, eye="x", kick=(70, 48), cig=(-12, 414, 395), fx=(("dust", [(486, 632, 13)]),))
add(lean=90, lift=32, arm=90, arm2=-70, flop=8, sway=48, eye="x", kick=(44, 24), cig=(-52, 536, 460))
add(lean=90, lift=32, arm=90, arm2=-35, flop=2, sway=49, eye="x", kick=(20, 6), cig=(-78, 629, 535), fx=(("lines", -78, 622, 40, 58, 60, 120, 3),))       # tink
add(lean=90, lift=32, arm=90, arm2=-16, flop=0, sway=49, eye="x", kick=(4, 0), cig=(-90, 596, 620))
add(lean=90, lift=32, arm=90, arm2=-8, flop=0, sway=49, eye="x", cig=(-96, 616, 690))
L = dict(lean=90, lift=32, arm=90, arm2=-6, sway=49, eye="x", cig=(-99, 629.5, 720))
star = lambda t: (("star", [(196 + 74 * np.cos(t + a), 470 + 17 * np.sin(t + a), 13, 20 * t) for a in (0, 2.1, 4.2)]),)
for i in range(8): add(fx=star(i * .62) + ("puff",), kick=((0, 0), (14, 0), (0, 0), (0, 0), (0, 12), (0, 0), (0, 0), (0, 0))[i], flop=(0, 0, 0, 5, 0, 0, 0, 0)[i], **L)   # seeing stars; a foot twitches
