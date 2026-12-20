"""Runner-only backup interoperability test. Only public keys enter the application."""
import io
import json
import os
from pathlib import Path
import runpy
import secrets
import sys
import zipfile

isolated = runpy.run_path(str(Path(__file__).with_name('windows-recovery.py')))['isolated']
root = Path(os.environ['RUNNER_TEMP'])
private = root / 'disposable-exports'
backups = root / 'encrypted-backups'
data = root / 'Test Ä english' / 'data'
project = root / 'Fixture english' / 'Harbor Test.quillbinder'
roles = ('writer', 'recovery')


def prepare():
    private.mkdir()
    backups.mkdir()
    marker = dict(format='quillbinder-encryption', version=1, encryptedProject=False,
                  encryptedBackups=True)
    with isolated() as gpg:
        for role in roles:
            password = secrets.token_hex().encode()
            identity = role + '@example.invalid'
            gpg('--quick-generate-key', identity, 'ed25519', 'cert,sign', '0', password=password)
            rows = gpg('--with-colons', '--list-keys', identity).splitlines()
            fp = next(r.split(b':')[9].decode() for r in rows if r.startswith(b'fpr:'))
            gpg('--quick-add-key', fp, 'cv25519', 'encr', '0', password=password)
            marker[role+'Key'] = fp
            (private / role).write_bytes(gpg('--export-secret-keys', fp, password=password))
            (private / (role+'.pw')).write_bytes(password)
        ring = data / 'keyring'
        ring.mkdir(exist_ok=True)
        with (ring / 'pubring.gpg').open('xb') as out:
            out.write(gpg('--export'))
    (project / 'encryption.json').write_text(json.dumps(marker))
    ini = data / 'settings/Quillbinder/Quillbinder.ini'
    ini.parent.mkdir(parents=True, exist_ok=True)
    with ini.open('a', encoding='utf-8') as out:
        out.write(f'\n[backup]\nonOpen=true\nonClose=false\ndir={backups.as_posix()}\n')
    print('Prepared two disposable public recipients')


def check():
    files = list(backups.rglob('*.zip.gpg'))
    if len(files) != 2 or list(backups.rglob('*.zip')):
        raise ValueError('Expected encrypted backup only')
    expected = {p.parent.name: p.read_bytes() for p in Path('tests/interop/Harbor Test.quillbinder/content').rglob('text.md')}
    if len(expected) != 3:
        raise ValueError('Expected three documents')
    for role in roles:
        with isolated() as gpg:
            gpg('--import', data=(private / role).read_bytes())
            gpg('--decrypt', data=files[0].read_bytes(), password=secrets.token_hex().encode(), reject=True)
            for path in files:
                plain = gpg('--decrypt', data=path.read_bytes(), password=(private / (role+'.pw')).read_bytes())
                gpg('--decrypt', data=path.read_bytes()[:-10], password=(private / (role+'.pw')).read_bytes(), reject=True)
                with zipfile.ZipFile(io.BytesIO(plain)) as archive:
                    docs = [n for n in archive.namelist() if n.endswith('/text.md')]
                    if archive.testzip() or len(docs) != 3 or {Path(n).parent.name: archive.read(n) for n in docs} != expected:
                        raise ValueError('Recovered documents differ')
        print(f'Installed backup verified for {role}, {len(files)} archives with three matching documents each, incorrect password and truncated backups rejected')


if __name__ == '__main__':
    {'prepare': prepare, 'check': check}[sys.argv[1]]()
