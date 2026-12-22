#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Genera la tabella quest_routes[] (Atlante delle Nebbie) per il Server.
Parse di myst.zon (partizione vnum->zona come boot_zones, = indice runtime) + mudroot/lib/myst.wld
(uscite), BFS da room 3087 (Il Crocevia), rotta cardinale compressa fino alla
stanza di confine della zona; se il cammino attraversa un'uscita secret (EX_SECRET=8)
la rotta si tronca con "...la mappa si interrompe".
Le rotte curate a mano (OVERRIDES) hanno la precedenza.
Uso: python3 gen_atlas_routes.py <myst.zon> <myst.wld> <utility.cpp>
"""
import re, sys, collections, bisect

CROSSROADS = 3087
EX_SECRET = 8
LET = {0: 'n', 1: 'e', 2: 's', 3: 'w', 4: 'u', 5: 'd'}

# Rotte curate a mano (per da_vnum dell'area in quest_zones). Verbatim.
OVERRIDES = {
    50:    "1e",  # Le strade di Myst
    900:   "21w s w s w n 2w s 3w s",  # Rifugi Oscuri
    1100:  "4w 1n 1w 1s",  # Contea
    1400:  "5n 3w 1u",  # Scacchiera
    1700:  "9w 2n 2w n 2e n",  # Monastero
    1800:  "5n 1w 3n",  # Circo
    1900:  "9w 2n 2w n e n",  # Jungle Chult
    1944:  "9w 2n 2w n e n 3e n w n",  # Jungle Pyramid Top
    2800:  "4w n w 2n 5e",  # Emerald
    3300:  "12w 2s 2w s 2e s 3e 3s 6e 2n w s",  # Palazzo Principi
    3400:  "12w 2s 2w s 2e s 3e 3s 6e 2n 2w n 3e 5s",  # Ator
    3900:  "8e 3n",  # Moria 1-2
    4100:  "8e 8n 2w n 3w d",  # Moria 3-4
    4200:  "11e n 2e 3n e 4n 4w n e n w n",  # BofGorRak
    4600:  "11e s",  # Piana Battaglia
    4700:  "16w 3s 4w s e",  # Rocca Quainor
    4800:  "7s 1e 14s 1w 10s 4w 2s 1w 6s 2e 1s 1w 2s 1e ...la mappa si interrompe",  # Borgo Imrryr
    4900:  "5s w",  # Foresta Gwyldan
    5000:  "11e n 2e 3n e n 5e s 2e s 2e s 8e 2s 5w 4s e",  # Great Eastern Desert
    5100:  "11e n 2e 3n e n 5e s 2e s 2e s 8e 2s 5w 4s 3e n d n 2d",  # drow city
    5200:  "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 4e u 6s w s 2w 3s w",  # Old Thalos
    5300:  "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 4e u 5s w u",  # Grande Piramide
    5400:  "7s e 14s w 10s 4w 2s w 6s 2e s w 5s 2e s 2w 4s e 2s",  # pista battuta
    5500:  "7s e 14s w 10s 4w 2s w 6s 2e s w 5s 2e s 2w 4s e 5s e 2n e 3s 2w 2s 3e s",  # acquitrino
    5600:  "7s e 14s w 10s 4w 2s w 6s 2e s w 5s 2e s 2w 4s e 5s e 2n e 3s e 2n e n 4e n e 5s d",  # Villaggio pigmei
    5700:  "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 4e u 3s 2e s",  # Deserto dipinto
    5800:  "4w n w",  # Colline Brea
    5900:  "7s e 14s w 10s 4w 2s w 6s 2e s w 2s w",  # Palude Bloslum
    6000:  "9w",  # Lorien
    6100:  "21w s w s w n 2w s w",  # Hypnos
    6200:  "12w 2s 2w s e",  # Oscura Boscaglia
    6222:  "4w 5n 2w 1n",  # Rhyana
    6600:  "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 12e 4n",  # Prydain
    6700:  "7s e 14s w n",  # Avamposto Dannati
    6800:  "4w 11n",  # Arctica
    7000:  "12w 2s 2w s 2e s 3e 3s 6e 2n 2w n 3e 3s 3e d",  # Fogne
    7200:  "12w 2s 2w s 2e s 3e 3s 6e 2n 2w n 3e 3s 3e d w d n d",  # Labirinto fogne
    7400:  "12w 2s 2w s 2e s 3e 3s 6e 2n 2w n 3e 3s 3e d w d 2w d",  # Tunnels
    7500:  "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 12e 3n e s",  # Scogliera
    7600:  "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 12e 3n e s ...la mappa si interrompe",  # Nastrond
    7700:  "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 12e 3n e s ...la mappa si interrompe",  # Utgard
    8100:  "4w 1n 1w 4n",  # Bosco Cet 1
    8400:  "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 4e u 3s 3e n 2e n ...la mappa si interrompe",  # Canyon drago pietra
    9200:  "8e 10n 2e 3n",  # Hill Giant Smial
    9600:  "7s e s w",  # Foresta Ragni
    9800:  "4w n w 11n w",  # Citta Brea
    11000: "8e s 2e 2s",  # Castle Python
    13300: "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e n 3e",  # New Thalos
    13700: "21w 1s 1w 1s 1w 1n 2w 1s 6w",  # Graecia
    13714: "21w s w s w n 2w s 6w 5n 2w",  # Labors Hercules
    13728: "21w s w s w n 2w s 6w 3n e",  # Spooky Forest
    13755: "21w s w s w n 2w s 6w 3n 2e n",  # Ade
    13900: "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e n 4e u 3n 2e d 5n",  # Forest Rhowyn
    15500: "4w 18n w n d",  # Terre Troll
    15800: "7s e 14s w 7s 8w 8n 2w 3d",  # Skexie palace
    16000: "9e",  # Eastern Mountains
    16100: "11e 1n 2e 3n 1e 1n 5e 1s 3e",  # Tzigano
    16600: "21w s w s w n 2w s 6w 3n 3w s 3w s 3w s",  # Hoeur
    16900: "7s 1e 14s 1w 10s 1w 4s 1e 6s 1e 9s",  # Licantropia
    17000: "21w s w s w n 2w s 6w 3n 3e 2n e n e 2n e",  # White Plume Mtn
    17300: "7s 1e 14s 1w 10s 4w 2s 1w 6s 2e 1s 1w 2s 1e",  # Imrryr
    18000: "7s 1e 9s",  # Mordilnia
    18500: "21w s w s w n 2w s 6w 3n 2e s",  # FogRiver
    18600: "5n 3w 1u ...la mappa si interrompe",  # Scala di Seta
    19800: "21w s w s w n 2w s 6w s",  # Guaracanos Grotte
    20000: "7s e s 5w s w s e s",  # Arachnos
    21000: "7s e 14s w 10s 4w 2s 4w n",  # Ershteep
    21100: "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 4e u 3s e s",  # Tor Ancient Road
    21200: "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 4e u 3s 3e 2s 2e 7s",  # Troglodyte
    21800: "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e n 4e u 3n 2e d 7n e 5n 4w s",  # Sauria
    22600: "12w n",  # Elven Forest
    24000: "9e 1n",  # Accademia di magia
    24700: "12w 2s 2w s 2e s 3e 3s 6e 2n 2w n 3e 5s e 2s e",  # Catacombe Myst
    24800: "21w s w s w n 2w s 6w 3n 2e n d n",  # Abyss
    27350: "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e n 4e u 3n 2e d 7n e 5n 3e 3n 2e 7s",  # Rupe Rossa
    27400: "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e n 4e u 3n 2e d 7n e 5n 3e 4n e d",  # Terra di Sotto
    27500: "11e 1n 1e 2n 1w 3n",  # Droll Gleinas
    32800: "7s 1e 14s 1w 10s 4w 2s 1w 6s 2e 1s 1w 3s",  # Foresta Incantata
    37100: "7s e 14s w 7s 8w 8s 3e n 3u",  # Mordor
}


def load_zones(path):
    """Partizione zone ESATTAMENTE come boot_zones del server: blocchi di
    myst.zon in ordine (inclusa la 'Scratch zone' top 0 che aree.index non
    elenca). L'indice di lista = rp->zone a runtime. Ritorna [(top, name)]."""
    L = open(path, encoding="latin-1").read().split("\n")
    n = len(L); i = 0; zones = []
    while i < n:
        if re.match(r'^#\d+\s*$', L[i].strip()):
            j = i + 1
            while j < n and not L[j].rstrip().endswith("~"):
                j += 1
            name = L[j].rstrip()[:-1].strip() if j < n else ""
            j += 1
            while j < n and L[j].strip() == "":
                j += 1
            if j < n:
                parts = L[j].split()
                if parts and re.match(r'^-?\d+$', parts[0]):
                    zones.append((int(parts[0]), name))
                    i = j + 1
                    continue
        i += 1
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
        txt = (txt + " " if txt else "") + "...la mappa si interrompe"
    return txt


def main():
    zon, wld, util = sys.argv[1], sys.argv[2], sys.argv[3]
    zones = load_zones(zon)
    tops = [z[0] for z in zones]
    def zone_of(v):
        i = bisect.bisect_left(tops, v)  # primo blocco con top >= v = rp->zone runtime
        return i if i < len(zones) else -1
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
    nfull = sum(1 for _, r, _ in rows if r and "si interrompe" not in r)
    ncut = sum(1 for _, r, _ in rows if "si interrompe" in r)
    nemp = sum(1 for _, r, _ in rows if not r)
    print(f"/* zone: {len(rows)} | con rotta {nfull} | troncate-secret {ncut} | senza rotta {nemp} */")


if __name__ == "__main__":
    main()
