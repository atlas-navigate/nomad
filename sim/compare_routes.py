"""Compares NOMAD's routes (route_pairs) with Valhalla, a router by other people, from the same road data.
   python3 compare_routes.py pairs.jsonl <valhalla folder with conf.json and tiles>
Two routers know different speeds, so times are compared fairly: Valhalla also times NOMAD's own route, by its own speeds.
Runs Valhalla in podman without a network."""
import json, math, os, subprocess, sys

IMAGE = 'ghcr.io/valhalla/valhalla:latest'
pairs = [json.loads(l) for l in open(sys.argv[1])]
folder = os.path.abspath(sys.argv[2])


def ask(requests):
    """All of them in one container."""
    os.makedirs(folder + '/ask', exist_ok=True)
    for i, r in enumerate(requests):
        with open(f'{folder}/ask/{i}.json', 'w') as f:
            json.dump(r, f)
    loop = f'i=0; while [ $i -lt {len(requests)} ]; do ' + '; '.join(
        f'valhalla_service /d/conf.json route /d/ask/$((i+{k})).json > /d/ask/$((i+{k})).out 2>/dev/null &' .rstrip(';') for k in range(3)).replace('&;', '&') + ' wait; i=$((i+3)); done'
    subprocess.run(['podman', 'run', '--rm', '--network', 'none', '--cap-drop', 'all', '--security-opt', 'label=disable', '-v', folder + ':/d', IMAGE, 'sh', '-c', loop], check=True)
    answers = []
    for i in range(len(requests)):
        trip = None
        for line in open(f'{folder}/ask/{i}.out'):
            if line.startswith('{'):
                trip = json.loads(line).get('trip')
        answers.append(trip and trip['summary'])
    return answers


def spots(line, most=18):
    """Points spread evenly along NOMAD's route, so Valhalla has to follow it."""
    at, d = [0], 0
    for p, q in zip(line, line[1:]):
        d += math.hypot(p[0] - q[0], (p[1] - q[1]) * math.cos(math.radians(p[0])))
        at.append(d)
    out, k = [], 0
    for i in range(1, most + 1):
        while at[k] < d * i / (most + 1):
            k += 1
        out.append(line[k])
    return out


def request(p, through=()):
    ends = lambda q: {'lat': q[0], 'lon': q[1]}
    return {'locations': [ends(p['from'])] + [dict(ends(q), type='through', radius=5) for q in through] + [ends(p['to'])], 'costing': 'auto', 'units': 'kilometers', 'directions_type': 'none'}


best = ask([request(p) for p in pairs])
known = [(p, v) for p, v in zip(pairs, best) if v and p['s'] > 0]
print(f'{len(pairs)} pairs of cities, {len(known)} with a route in both')
for p, v in zip(pairs, best):
    if (v is None) != (p['s'] < 0):
        print(f"  only one has a route: {p['a']} to {p['b']} (NOMAD {'none' if p['s'] < 0 else 'yes'})")
km = [p['km'] / v['length'] - 1 for p, v in known]
time = [p['s'] / v['time'] - 1 for p, v in known]
middle = lambda x: sorted(x)[len(x) // 2]
print(f'length: middle {middle(km):+.1%}, from {min(km):+.0%} to {max(km):+.0%}; over 10% apart: {sum(abs(x) > .1 for x in km)}')
print(f'time by each one\'s own speeds: middle {middle(time):+.1%}, from {min(time):+.0%} to {max(time):+.0%}; over 10% apart: {sum(abs(x) > .1 for x in time)}')
far = [(p, v) for (p, v), a, b in zip(known, km, time) if abs(a) > .1 or abs(b) > .1]
again = ask([request(p, spots(p['line'])) for p, _ in far])
worst = 0
for (p, v), w in zip(far, again):
    extra = w['time'] / v['time'] - 1 if w else None
    follows = w and abs(w['length'] / p['km'] - 1) < .02
    worst = max(worst, extra or 0)
    print(f"  {p['a']} to {p['b']}: NOMAD {p['km']:.0f} km {p['s'] / 60:.0f} min, Valhalla {v['length']:.0f} km {v['time'] / 60:.0f} min; NOMAD's route by Valhalla's speeds: " +
          (f"{extra:+.0%}" + ('' if follows else f" (it only roughly follows: {w['length']:.0f} km)") if w else 'not found'))
print(f'worst of these, by Valhalla\'s own speeds: {worst:+.0%}')
