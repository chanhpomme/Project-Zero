#!/usr/bin/env python3
"""Build stationary cockpit shells. See docs/MACHINES.md for the fitting workflow."""
import argparse
from concurrent.futures import ProcessPoolExecutor
from dataclasses import dataclass
import os
from pathlib import Path

if __package__:
    from .cockpit_model import export
    from .pack import pack
    from .vehicle_source import NAMES, ROOT, TITLES
else:
    from cockpit_model import export
    from pack import pack
    from vehicle_source import NAMES, ROOT, TITLES


# Glass half-beam and nose ahead of the windshield in cm, measured on the
# detailed GX body from vehicle_source. For multiple seats use the driver's
# pane. Next: construction, shoulder rise (mm), frame sweep, outlet vanes,
# trim and the four body paints in selector order. Glassless craft use the
# crew opening. Do not infer frame style from paint or from the racer number.
FITS = {
    'rgaze':  (32,257,'blade', 26,  86,  6,'ffd45b','c61b2c 1856aa 629024 b76b26'),
    'wcat':   (36,116,'oval',  22,   0,  9,'f3f5ff','828bdc c9c474 e789b6 6bc9b2'),
    'gfox':   (33,117,'wedge', 12, 118,  5,'202333','f6b92e 364dcc de3d36 357653'),
    'itiger': (65,219,'wing',  14,   0, 11,'f5ba31','697aa6 bf6869 64a882 bfb375'),
    'fsting': (28, 46,'oval',  38, 154,  6,'ffcf38','ed398e 394be1 31a262 e89632'),
    'wgoose': (36, 20,'blade', 46,  65,  7,'e9a23a','278343 344ea7 b32329 8c4196'),
    'dclaw':  (39, 66,'fork',  34,  95,  4,'272a35','cc302e 1b8caf 528239 8357af'),
    'gstar':  (44, 77,'wedge', 10,  76,  8,'bac6e4','794db8 89995a ce6175 51b6bf'),
    'lwy':    (38,143,'fork',  24, 136,  9,'afbecd','384180 963554 237768 9b712c'),
    'mwolf':  (31,  7,'blade', 36,  47,  5,'efe0aa','dea625 5652a9 2c9475 ba4d91'),
    'spira':  (43, 21,'oval',  15,   0,  7,'e62d4b','16b9c9 2454c8 e5b02f 727786'),
    'danc':   (32,191,'blade', 21,  60, 10,'5ce9fa','194296 bc852a 9e336e 288061'),
    'arobin': (46,115,'oval',   9, 203,  8,'ffc852','234aca ad6525 b22f86 208566'),
    'bfang':  (44, 75,'fork',  48,  60,  6,'b9cdd5','577037 763778 1e6b86 914339'),
    'sphan':  (52,207,'wedge',  8, 131, 12,'faf4e9','2e4db6 b145ad 2e9959 bf8828'),
    'gpan':   (41, 78,'tank',  39,  52,  8,'c9ab7a','485938 8c4670 455a81 9f592b'),
    'hspeed': (21,181,'blade', 32, 126,  7,'ffb72b','305567 b02723 2f4895 93822e'),
    'sang':   (33, 52,'oval',  54, 100,  5,'b5cfe8','304d99 986a3d 953f7c 33775d'),
    'kmete':  (35,254,'blade', 18,   0,  5,'b0c1e3','ad1228 214cbe 1c7536 333841'),
    'qmete':  (35,254,'blade', 18,   0,  8,'f9d1c1','d83348 3766e2 389951 515a65'),
    'tnori':  (39,205,'fork',  29, 180,  8,'dce5f2','394d96 a14366 417e6a 8e7c2d'),
    'nthun':  (59,172,'wing',  28,   0,  7,'ffd833','25305a 71452a 733b89 30734f'),
    'wboar':  (84, 38,'tank',  31,  82,  5,'a4acb5','d77843 4088bf 46723c 964e87'),
    'hhawk':  (98,120,'wing',   7,   0,  9,'f2cf98','a9202b 28478c 30693e 793884'),
    'wwasp':  (30,104,'fork',  36,  76,  5,'ffcd39','398da9 c43431 3a842d c88a2a'),
    'mty':    (38,101,'fork',  40, 108, 11,'e3b878','627736 902d79 315a9a a25623'),
    'mhurr':  (37,129,'fork',  31,   0, 10,'fcb05a','258ec5 b05239 537f53 784486'),
    'cbear':  (50,142,'tank',  24,  34,  4,'352831','dab462 9e5177 4a753a 444653'),
    'bbull':  (44,245,'wedge', 43,  60,  6,'ba3732','363c47 76272d 45512d 253e72'),
    'darks':  (37,157,'blade', 44, 180,  9,'bbc4ee','774ba1 b56563 608c4e 468599'),
    'fats':   (54,124,'tank',  50, 124, 10,'e1e9fa','43619b d5af25 44895a 96498e'),
    'scarp':  (25,232,'blade', 11, 150,  5,'ebfaff','298dcc d62f32 974eb1 dcc223'),
    'pinks':  (34, 18,'oval',  34,  72,  4,'e0d1a5','d55c86 56606d 3e5aab 93a73e'),
    'mgull':  (64, 97,'wing',  17,   0,  4,'f7f8ff','8593cb 9fb665 d284b0 62afba'),
    'srat':   (26, 56,'oval',  20,   0,  6,'d9d5c9','a96739 3051a7 468e5b 913d92'),
    'smoon':  (36, 49,'oval',  26,   0, 10,'fff4d3','efc52c 537add d85591 33bb82'),
    'prabbit':(52, 13,'oval',  43,   0,  5,'fff1f4','ea779d 66baa7 7160a1 d8ae56'),
    'gtaxi':  (73,146,'tank',  11,  45,  7,'171923','ffbb27 3048ac d14b96 3d9a73'),
    'rrock':  (50, 25,'tank',  56,   0,  6,'a5a58a','485538 733f68 886945 43647a'),
    'rainp':  (29, 79,'fork',  20,  90,  6,'ffb543','e2363c 58a458 2b51c2 eb912d'),
}


# Parts 25..49. The first two measurements are local to the detachable
# cockpit module. The glass can overhang the body or sit between twin fins.
# The driver's garage colour replaces the paint at draw time.
MODULES = {
    'cpt01': (23, 10,'wedge', 25, 88, 6),  'cpt02': (31,  0,'oval',  22,  0, 7),
    'cpt03': (26,  0,'blade', 14,136, 8),  'cpt04': (27, 33,'wedge', 17,103, 5),
    'cpt05': (30, 21,'blade', 16,  0, 9),  'cpt06': (29, 21,'oval',  36,124, 6),
    'cpt07': (52, 24,'oval',  24,  0, 9),  'cpt08': (29,  1,'blade', 19,127, 6),
    'cpt09': (21, 10,'tank',  52, 60, 5),  'cpt10': (30, 18,'fork',  25, 78, 8),
    'cpt11': (31, 90,'wedge', 23, 83, 7),  'cpt12': (31, 10,'fork',  36,  0, 7),
    'cpt13': (39,146,'oval',  34,164,10),  'cpt14': (35, 17,'wing',  10,  0, 5),
    'cpt15': (29,  2,'blade', 41, 98, 9),  'cpt16': (58, 13,'oval',  56,  0, 5),
    'cpt17': (34,  2,'oval',  29,128, 9),  'cpt18': (34, 31,'fork',  28,115, 6),
    'cpt19': (29, 22,'blade', 26,  0, 7),  'cpt20': (28, 39,'tank',  33, 64, 6),
    'cpt21': (48,  7,'oval',  43,  0, 7),  'cpt22': (30,  5,'wedge', 46, 78, 5),
    'cpt23': (27, 29,'tank',  27, 46, 4),  'cpt24': (85,  0,'wing',   9,  0, 9),
    'cpt25': (31,  0,'blade', 28,104, 8),
}


@dataclass(frozen=True)
class Cabin:
    index: int
    key: str
    beam: int
    nose: int
    style: str
    rise: int
    sweep: int
    vanes: int
    trim: bytes
    paint: list

    @property
    def pane(self):
        return min(1.95, .44 + self.beam / 60)

    @property
    def curve(self):
        return 2.2 if self.style == 'oval' else .2 if self.style in ('tank', 'wedge') else 1.

    @property
    def rake(self):
        return min(.32, .20 / self.pane + self.rise * .001)


def profile(key):
    if key in MODULES:
        return Cabin(40 + int(key[3:]), key, *MODULES[key], bytes.fromhex('a4b7ca'), [[68, 87, 107]]*4)
    *shape, trim, paint = FITS[key]
    return Cabin(NAMES.index(key), key, *shape, bytes.fromhex(trim), [list(bytes.fromhex(c)) for c in paint.split()])


def build(job):
    key, directory = job
    cabin = profile(key)
    name = key if key in MODULES else TITLES[cabin.index].title().replace(' ', '-')
    glb = directory / (name + '.glb')
    export(glb, cabin)
    pack(glb, directory / f'{cabin.index:02}.cx')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('machines', nargs='*', help='GX names, e.g. fsting gfox. Default: all except bfalcon.')
    parser.add_argument('--output', type=Path, default=ROOT/'out/Cockpits')
    parser.add_argument('-j', type=int, default=min(8, os.cpu_count() or 1))
    args = parser.parse_args()
    available = [*FITS, *MODULES]
    if set(FITS) != set(NAMES[:41]) - {'bfalcon'} or set(args.machines) - set(available):
        parser.error('Expected a fitted GX machine name')
    with ProcessPoolExecutor(args.j) as workers:
        list(workers.map(build, [(k, args.output) for k in dict.fromkeys(args.machines or available)]))
