#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Genera la tabella quest_routes[] (Atlante delle Nebbie) per il Server.
Parse di aree.index (partizione vnum->zona, = indice runtime) + mudroot/lib/myst.wld
(uscite), BFS da room 3087 (Il Crocevia), rotta cardinale compressa fino alla
stanza di confine della zona; se il cammino attraversa un'uscita secret (EX_SECRET=8)
la rotta si tronca con "...da qui non si riesce piu' a leggere".
Le rotte curate a mano (OVERRIDES) hanno la precedenza.
Uso: python3 gen_atlas_routes.py <aree.index> <myst.wld> <utility.cpp>
"""
import re, sys, collections, bisect

CROSSROADS = 3087
EX_SECRET = 8
LET = {0: 'n', 1: 'e', 2: 's', 3: 'w', 4: 'u', 5: 'd'}

# Rotte curate a mano (per da_vnum dell'area in quest_zones). Verbatim.
OVERRIDES = {
    50:    "1e",                                                  # Le strade di Myst
    1100:  "4w 1n 1w 1s",                                         # Contea
    1400:  "5n 3w 1u",                                            # Scacchiera
    6222:  "4w 5n 2w 1n",                                         # Rhyana
    1800:  "5n 1w 3n",                                            # Circo
    4700:  "16w 3s 4w s e",                                       # Rocca di Quainor
    16100: "11e 1n 2e 3n 1e 1n 5e 1s 3e",                         # Tzigano
    18000: "7s 1e 9s",                                            # Mordilnia
    13300: "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e n 3e",         # New Thalos (room 13569)
    16900: "7s 1e 14s 1w 10s 1w 4s 1e 6s 1e 9s",                  # Licantropia
    13700: "21w 1s 1w 1s 1w 1n 2w 1s 6w",                         # Graecia
    8100:  "4w 1n 1w 4n",                                         # Bosco Cet
    17300: "7s 1e 14s 1w 10s 4w 2s 1w 6s 2e 1s 1w 2s 1e",         # Imrryr
    4200:  "11e n 2e 3n e 4n 4w n e n w n",                       # BofGorRak
    32800: "7s 1e 14s 1w 10s 4w 2s 1w 6s 2e 1s 1w 3s",            # Foresta Incantata
    27500: "11e 1n 1e 2n 1w 3n",                                  # Droll Gleinas
    24000: "9e 1n",                                               # Accademia di magia
}


def load_zones(path):
    zones = []
    for ln in open(path, encoding="latin-1"):
        m = re.match(r'\s*(\d+):\s*(\d+):([^:]+):(.*)', ln)
        if m:
            zones.append((int(m.group(1)), int(m.group(2)), m.group(4).strip()))
    return zones


def parse_world(path):
    rooms = {}
    L = open(path, encoding="latin-1").read().split("\n")
    n = len(L); i = 0
    def rt(i):
        while i < n and not L[i].rstrip().endswith("~"):
            i += 1
        return i + 1
    while i < n:
        m = re.match(r'^#(\d+)\s*$', L[i].strip())
        if not m:
            i += 1; continue
        v = int(m.group(1)); i += 1; i = rt(i); i = rt(i)
        while i < n and L[i].strip() == "":
            i += 1
        i += 1  # zone flags sector (scartata, come fa il motore)
        ex = {}
        while i < n:
            s = L[i].strip()
            if s == "S":
                i += 1; break
            dm = re.match(r'^D(\d)', s)
            if dm:
                d = int(dm.group(1)); i += 1; i = rt(i); i = rt(i)
                nums = L[i].split(); i += 1
                try:
                    info = int(nums[0]); to = int(nums[2])
                    if to > 0:
                        ex[d] = (to, bool(info & EX_SECRET))
                except (IndexError, ValueError):
                    pass
            elif s.startswith("E"):
                i += 1; i = rt(i); i = rt(i)
            elif re.match(r'^#\d', s):
                break
            else:
                i += 1
        rooms[v] = ex
    return rooms


def compress(seg):
    out = []; cur = None; c = 0
    for d in seg:
        if d == cur:
            c += 1
        else:
            if cur is not None:
                out.append((str(c) if c > 1 else "") + LET[cur])
            cur = d; c = 1
    if cur is not None:
        out.append((str(c) if c > 1 else "") + LET[cur])
    return " ".join(out)


def route_text(path):
    cut = next((k for k, (d, s) in enumerate(path) if s), None)
    seg = [d for d, _ in (path if cut is None else path[:cut])]
    txt = compress(seg)
    if cut is not None:
        txt = (txt + " " if txt else "") + "...da qui non si riesce piu' a leggere"
    return txt


def main():
    aree, wld, util = sys.argv[1], sys.argv[2], sys.argv[3]
    zones = load_zones(aree)
    tops = [z[1] for z in zones]
    def zone_of(v):
        i = bisect.bisect_left(tops, v)
        return i if i < len(zones) and zones[i][0] <= v <= zones[i][1] else -1
    rooms = parse_world(wld)
    # BFS da Il Crocevia
    dist = {CROSSROADS: []}
    q = collections.deque([CROSSROADS])
    while q:
        r = q.popleft()
        for d, (to, sec) in sorted(rooms.get(r, {}).items()):
            if to in rooms and to not in dist:
                dist[to] = dist[r] + [(d, sec)]
                q.append(to)
    # rotta reale verso la stanza di confine piu' vicina di ogni zona
    zbest = {}
    for v, p in dist.items():
        z = zone_of(v)
        if z < 0:
            continue
        if z not in zbest or len(p) < len(zbest[z][1]):
            zbest[z] = (v, p)
    # quest zones da utility.cpp
    qz = []
    for ln in open(util, encoding="latin-1"):
        m = re.match(r'\s*\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(true|false)\s*\},\s*/\*(.*?)\*/', ln)
        if m:
            qz.append((int(m.group(1)), m.group(5).strip()))
    seen = {}
    rows = []
    for da, name in qz:
        z = zone_of(da)
        if z < 0 or z in seen:
            continue
        seen[z] = True
        if da in OVERRIDES:
            route = OVERRIDES[da]
        elif z in zbest:
            route = route_text(zbest[z][1])
        else:
            route = ""  # non raggiungibile a piedi -> fallback a runtime
        rows.append((z, route, name))
    rows.sort(key=lambda r: r[0])
    print("/* Generato da tools/gen_atlas_routes.py - NON modificare a mano le rotte")
    print(" * auto; le rotte curate stanno in OVERRIDES nello script. */")
    print("static const struct quest_route_type quest_routes[] = {")
    for z, route, name in rows:
        print(f'    {{ {z:3}, "{route}" }},  /* {name} */')
    print("};")
    nfull = sum(1 for _, r, _ in rows if r and "non si riesce" not in r)
    ncut = sum(1 for _, r, _ in rows if "non si riesce" in r)
    nemp = sum(1 for _, r, _ in rows if not r)
    print(f"/* zone: {len(rows)} | con rotta {nfull} | troncate-secret {ncut} | senza rotta {nemp} */")


if __name__ == "__main__":
    main()
