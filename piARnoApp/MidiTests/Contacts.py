import numpy as np

def assign(keys, tips, hide_uncertain=False):
    events = []
    occupied = {}
    for i, chord in enumerate(keys):
        occupied = {k:f for k,f in occupied.items() if k in chord}
        notes = sorted(chord - occupied.keys())
        if not notes:
            continue
        # Assign simultaneous attacks jointly, keeping held fingers reserved.
        states = {sum(1<<f for f in occupied.values()):(0., [])}
        for k in notes:
            octave, n = divmod(k-60, 12)
            black = n in (1,3,6,8,10)
            x = (7*octave+[0,.5,1,1.5,2,3,3.5,4,4.5,5,5.5,6][n])*23.6
            x += {1:-1.41,3:1.41,6:-1.93,10:1.93}.get(n,0.)
            end = i+1
            while end<len(keys) and k in keys[end]:
                end += 1
            a,b,c = tips[i:min(i+4,end)].transpose(2,0,1)
            cost = ((a-x)**2 + .65*(b-(14 if black else 6))**2
                    + (np.maximum(0,c-22)**2 if black else 0)).mean(0)
            nxt = {}
            for mask,(total,path) in states.items():
                for f,v in enumerate(cost):
                    if mask & (1<<f):
                        continue
                    m = mask | (1<<f)
                    if m not in nxt or nxt[m][0]>total+v:
                        nxt[m] = total+v,path+[(f,int(np.sqrt(v)))]
            states = nxt
        for k,(f,err) in zip(notes,min(states.values())[1]):
            if err>14:
                print('Review frame, MIDI, finger, distance', i,k,f,err)
            occupied[k] = f
            events.append((i,k,10 if hide_uncertain and err>14 else f))

    return events
