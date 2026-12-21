"""Test only synthetic wizard exports. Passphrases arrive via stdin."""
from pathlib import Path
import os
import io
import zipfile
import runpy
import sys

isolated = runpy.run_path(str(Path(__file__).with_name('windows-recovery.py')))['isolated']
directory = Path(os.environ['RUNNER_TEMP']) / 'Disposable Keys'
passwords = sys.stdin.buffer.read().splitlines()
if len(passwords) != 2 or passwords[0] == passwords[1]:
    raise ValueError('Expected two distinct disposable phrases')
root = directory.parent
source = Path('tests/interop/Harbor Test.quillbinder')
docs = list((source / 'content').rglob('text.md'))
backups = list((root / 'Wizard Backups').rglob('*.zip.gpg'))
if len(docs) != 3 or not backups or list((root / 'Wizard Backups').rglob('*.zip')):
    raise ValueError('Unexpected manuscript or backup inventory')
original = docs[0].read_bytes()
with isolated() as gpg:
    for path in directory.rglob('*-key-public.asc'):
        gpg('--import', data=path.read_bytes())
    rows = gpg('--with-colons', '--list-keys').splitlines()
    ids = [r.split(b':')[4].decode() for r in rows if r.startswith(b'pub:')]
    if len(set(ids)) != 2:
        raise ValueError('Expected two public keys')
    message = gpg('--trust-model', 'always', '--recipient', ids[0], '--recipient', ids[1],
                  '--encrypt', data=original)
for name, password in zip(('my', 'recovery'), passwords):
    with isolated() as gpg:
        gpg('--import', data=next(directory.rglob(name + '-key-secret.asc')).read_bytes())
        gpg('--decrypt', data=message, password=b'wrong synthetic phrase', reject=True)
        if gpg('--decrypt', data=message, password=password) != original:
            raise ValueError('Unexpected recovered document')
        for doc in docs:
            ciphertext = (root / source.name / doc.relative_to(source)).read_bytes()
            if gpg('--decrypt', data=ciphertext, password=password) != doc.read_bytes():
                raise ValueError('Wizard manuscript mismatch')
        if os.environ.get('QB_VERIFY_RESTORED'):
            restored = Path(os.environ['QB_VERIFY_RESTORED'])
            if restored == root / source.name or len(list((restored / 'content').rglob('text.md'))) != 3:
                raise ValueError('Unexpected restore location or document count')
            for doc in docs:
                encrypted = (restored / doc.relative_to(source)).read_bytes()
                if gpg('--decrypt', data=encrypted, password=password) != doc.read_bytes():
                    raise ValueError('Restored encrypted text differs')
            print(f'Verified all three restored encrypted documents with {name} export')
        for backup in backups:
            plain = gpg('--decrypt', data=backup.read_bytes(), password=password)
            with zipfile.ZipFile(io.BytesIO(plain)) as archive:
                files = [n for n in archive.namelist() if n.endswith('/text.md')]
                if archive.testzip() or len(files) != 3:
                    raise ValueError('Wizard archive integrity or document count')
                # Backups preserve the encrypted project files inside the encrypted ZIP.
                recovered = {Path(n).parent.name: gpg('--decrypt', data=archive.read(n), password=password)
                             for n in files}
                if recovered != {d.parent.name: d.read_bytes() for d in docs}:
                    raise ValueError('Wizard backup mismatch')
        print(f'Verified {name} wizard recovery for all three installed manuscripts and {len(backups)} backups')
        print(f'Verified {name} wizard export in independent GnuPG store')
