"""Check the images actually linked into the app against the NASM sources."""
from pathlib import Path
from subprocess import run

src = Path('../pedswap')


def assemble(name):
    out = Path('build') / (name + '.bin')
    run(['nasm', '-f', 'bin', src / (name + '.asm'), '-o', out], check=True)
    return out.read_bytes()


def check(name, data):
    header = (src / (name + '.h')).read_text()
    embedded = bytes(map(int, header.split('{', 1)[1].split('}', 1)[0].split(',')))
    assert embedded == data and f'{name}_bin_len = {len(data)};' in header, name + '.h is stale'


for helper in ('model', 'final', 'sid', 'guard'):
    check(helper, assemble(helper))
spawn = assemble('spawn')
assert len(spawn) <= 0xf0
check('cave', spawn.ljust(0xf0, b'\xcc') + assemble('mkref'))
