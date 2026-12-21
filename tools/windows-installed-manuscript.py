"""Synthetic interrupted conversion. Requires the preceding installed backup check."""
import base64
import json
from pathlib import Path
import runpy
import shutil
import sys

context = runpy.run_path(str(Path(__file__).with_name('windows-installed-backup.py')))
isolated = context['isolated']
private = context['private']
ring = context['data'] / 'keyring'
source = Path('tests/interop/Harbor Test.quillbinder')
target = context['root'] / 'Conversion' / source.name


def prepare():
    shutil.copytree(source, target)
    marker = json.loads((context['project'] / 'encryption.json').read_bytes())
    marker.update(encryptedProject=True, converting='encrypt')
    (target / 'encryption.json').write_text(json.dumps(marker))
    with (ring / 'secring.gpg').open('xb') as output:
        output.write((private / 'writer').read_bytes())
    entry = 'OpenPGP passphrase ' + marker['writerKey']
    password = base64.b64encode((private / 'writer.pw').read_bytes()).decode()
    (private / 'test-store.json').write_text(json.dumps({entry: password}))
    index = target / 'Harbor Test.qbx'
    with isolated() as gpg:
        gpg('--import', data=(ring / 'pubring.gpg').read_bytes())
        index.write_bytes(gpg('--trust-model', 'always', '--recipient', marker['writerKey'],
                              '--recipient', marker['recoveryKey'], '--encrypt', data=index.read_bytes()))
    print('Prepared GnuPG index and interrupted project conversion')


def check():
    state = json.loads((target / 'encryption.json').read_bytes())
    if state.get('converting') or not state.get('encryptedProject'):
        raise ValueError('Project encryption incomplete')
    docs = list((source / 'content').rglob('text.md'))
    if len(docs) != 3:
        raise ValueError('Unexpected source fixture')
    for role in context['roles']:
        with isolated() as gpg:
            gpg('--import', data=(private / role).read_bytes())
            password = (private / (role + '.pw')).read_bytes()
            for i, original in enumerate(docs):
                encrypted = (target / original.relative_to(source)).read_bytes()
                if not i:
                    gpg('--decrypt', data=encrypted, password=b'wrong disposable password', reject=True)
                if gpg('--decrypt', data=encrypted, password=password) != original.read_bytes():
                    raise ValueError('Manuscript differs from pinned original')
                gpg('--decrypt', data=encrypted[:-10], password=password, reject=True)
        print(f'Installed manuscript recovery passed for {role}, three originals, wrong password and truncation')


if __name__ == '__main__':
    {'prepare': prepare, 'check': check}[sys.argv[1]]()
