#!/usr/bin/env python3
"""Bake a separate weathered Blue Falcon from the unmodified local race GLB."""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

from pack import Model
from vehicle_source import ROOT


def rebuild(source, output, tool):
    model = Model(source)
    images = {item['name']: item for item in model.doc['images']}
    changed = {}
    for chart in ('Hull', 'Fins'):
        targets = [images[chart+'-'+suffix] for suffix in ('BaseColor', 'Normal', 'ORM')]
        paths = [tool.parent/(image['name']+'.png') for image in targets]
        for image, path in zip(targets, paths):
            path.write_bytes(model.image(image))
        subprocess.run([tool, *paths], check=True)
        for image, path in zip(targets, paths):
            changed[image['bufferView']] = path.read_bytes()

    # Copy each untouched buffer view verbatim, including marks and all geometry.
    data = bytearray()
    for i, view in enumerate(model.doc['bufferViews']):
        blob = changed[i] if i in changed else model.view(i)
        view.update(byteOffset=len(data), byteLength=len(blob))
        data.extend(blob)
        data.extend(bytes(-len(data) % 4))
    model.doc['buffers'][0]['byteLength'] = len(data)
    doc = json.dumps(model.doc, separators=(',', ':'), allow_nan=False).encode()
    doc += b' '*(-len(doc) % 4)
    header = struct.pack('<4sIII4s', b'glTF', 2, 28+len(doc)+len(data), len(doc), b'JSON')
    output.parent.mkdir(exist_ok=True, parents=True)
    output.write_bytes(header + doc + struct.pack('<I4s', len(data), b'BIN\0') + data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, default=ROOT/'out/Blue-Falcon-Race/Blue-Falcon-Race.glb')
    parser.add_argument('--out', type=Path, default=ROOT/'out/Machines')
    parser.add_argument('--libpng', type=Path, help='optional libpng installation prefix')
    args = parser.parse_args()
    output = args.out/'Blue-Falcon.glb'
    if args.source.resolve() == output.resolve():
        parser.error('Choose a different output directory to keep the original file intact.')
    with tempfile.TemporaryDirectory() as work:
        tool = Path(work)/'falcon-wear'
        flags = ['-I', args.libpng/'include', '-L', args.libpng/'lib'] if args.libpng else []
        subprocess.run([os.environ.get('CXX', 'c++'), '-O3', '-std=c++20', *flags,
                        Path(__file__).with_suffix('.cpp'), '-lpng', '-o', tool], check=True)
        rebuild(args.source, output, tool)


if __name__ == '__main__':
    main()
