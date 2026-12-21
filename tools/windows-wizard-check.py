"""Test only synthetic wizard exports. Passphrases arrive via stdin."""
from pathlib import Path
import os
import runpy
import sys

isolated = runpy.run_path(str(Path(__file__).with_name('windows-recovery.py')))['isolated']
directory = Path(os.environ['RUNNER_TEMP']) / 'Disposable Keys'
passwords = sys.stdin.buffer.read().splitlines()
if len(passwords) != 2 or passwords[0] == passwords[1]:
    raise ValueError('Expected two distinct disposable phrases')
original = next(Path('tests/interop/Harbor Test.quillbinder/content').rglob('text.md')).read_bytes()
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
        print(f'Verified {name} wizard export in independent GnuPG store')
