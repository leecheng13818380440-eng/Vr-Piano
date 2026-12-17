"""Convert the local two-staff Mariage d'Amour practice MIDI (requires mido)."""
import argparse
from hashlib import sha256
from itertools import combinations
from pathlib import Path
import struct
import mido


def finger(groups, sign):
    # Viterbi over possible finger assignments. Prefer a stable wrist,
    # predictable crossings, and the same digit on repeated pitches.
    states = {(): (0, 0)}
    history = []
    prev = []
    for notes in groups:
        keys = sorted(notes, reverse=sign < 0)
        costs, parents = {}, {}
        for digits in combinations(range(5), len(keys)):
            offsets = [sign*k - (0, 3, 5, 7, 9)[f] for k, f in zip(keys, digits)]
            wrist = sum(offsets)/len(offsets)
            def transition(item):
                old, (score, center) = item
                if not old:
                    return score
                cost = abs(wrist-center)
                for k, f in zip(keys, digits):
                    if k in prev and old[prev.index(k)] != f:
                        cost += 5
                if len(keys) == len(prev) == 1 and keys != prev:
                    if old == digits:
                        cost += 8
                    elif sign*(keys[0]-prev[0])*(digits[0]-old[0]) < 0:
                        cost += 2 if 0 in (old[0],digits[0]) else 10
                return score + cost
            parent = min(states.items(), key=transition)
            penalty = (max(offsets)-min(offsets))**2
            penalty += sum(1 for k,f in zip(keys,digits) if f in (0,4) and k%12 in (1,3,6,8,10))
            costs[digits] = (transition(parent)+penalty, wrist)
            parents[digits] = parent[0]
        prev, states = keys, costs
        history.append((keys, parents))
    digits = min(states, key=lambda key: states[key][0])
    result = []
    for notes, parents in reversed(history):
        slots = [0]*5
        for f,k in zip(digits,notes):
            slots[f] = k
        result.append(slots)
        digits = parents[digits]
    return reversed(result)


def bake(source, output):
    if sha256(source.read_bytes()).hexdigest() != '678bef85c82ab4edbe68be25a72385f691e1dfb1c8cda3c4967cb7b06f6a51b2':
        raise ValueError("Expected A5 MIDI version 2 with separate staves")
    hands = [{}, {}]
    t = 0
    for e in mido.MidiFile(source):
        t += e.time
        if e.type == "note_on" and e.velocity:
            hands[int(e.channel < 2)].setdefault(round(1000*t), []).append(e.note)
    data = bytearray(b'MAD1')
    for groups, sign in zip(hands, (-1,1)):
        for ms, slots in zip(groups, finger(groups.values(), sign)):
            data.extend(struct.pack('<I5B', ms, *slots))
        data.extend(struct.pack('<I5x', round(t*1000)))
    # Map every sixteenth to performance time, including the final ritardando.
    midi = mido.MidiFile(source)
    changes = {}
    elapsed = tick = 0
    tempo = 500000
    events = iter(midi.merged_track)
    event = next(events, None)
    due = event.time
    for grid in range(1021):
        target = grid * midi.ticks_per_beat // 4
        while event and due <= target:
            elapsed += mido.tick2second(due-tick, midi.ticks_per_beat, tempo)
            tick = due
            if event.type == 'set_tempo':
                tempo = event.tempo
            if event.type == 'time_signature':
                changes[tick*4//midi.ticks_per_beat] = (event.numerator, event.denominator)
            event = next(events, None)
            if event:
                due += event.time
        if grid in changes:
            meter = changes[grid]
        seconds = elapsed + mido.tick2second(target-tick, midi.ticks_per_beat, tempo)
        data.extend(struct.pack('<IBB', round(seconds*1000)+650, *meter))
    output.write_bytes(data)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    bake(args.source, args.output)
