"""Independent GnuPG verifier for small synthetic Windows recovery fixtures only."""
import io
import secrets
import subprocess
import sys
import tempfile
import zipfile
from contextlib import contextmanager
from pathlib import Path


@contextmanager
def isolated():
    with tempfile.TemporaryDirectory() as root:
        def run(*args, data=b'', password=None, reject=False):
            cmd = ['gpg', '--no-options', '--homedir', root, '--batch', '--no-tty']
            if password is not None:
                cmd.extend(['--pinentry-mode', 'loopback', '--passphrase-fd', '0'])
                data = password + b'\n' + data
            result = subprocess.run(cmd + list(args), input=data, capture_output=True, timeout=90)
            if (result.returncode == 0) == reject:
                raise RuntimeError('Unexpected GnuPG result')
            return result.stdout
        try:
            yield run
        finally:
            subprocess.run(['gpgconf', '--homedir', root, '--kill', 'all'],
                           capture_output=True, check=True, timeout=30)


def verify(original, manuscript, backup, recipients):
    fingerprints = set()
    for key, password in recipients:
        with isolated() as run:
            run('--import', data=key)
            rows = run('--with-colons', '--list-secret-keys').splitlines()
            if sum(row.startswith(b'sec:') for row in rows) != 1:
                raise ValueError('Require one secret key per export')
            fingerprints.add(next(row.split(b':')[9] for row in rows if row.startswith(b'fpr:')))
            run('--decrypt', data=manuscript, password=secrets.token_hex().encode(), reject=True)
            if run('--decrypt', data=manuscript, password=password) != original:
                raise ValueError('Manuscript mismatch')
            contents = run('--decrypt', data=backup, password=password)
            with zipfile.ZipFile(io.BytesIO(contents)) as archive:
                if archive.testzip() or not any(archive.read(i) == original for i in archive.infolist()
                                                if i.filename.endswith('/text.md')):
                    raise ValueError('Backup mismatch')
            for encrypted in (manuscript, backup):
                run('--decrypt', data=encrypted[:-10], password=password, reject=True)
    if len(fingerprints) != 2:
        raise ValueError('Require distinct writer and recovery exports')


def selftest():
    original = next(Path('tests/interop/Harbor Test.quillbinder/content').rglob('text.md')).read_bytes()
    archive = io.BytesIO()
    with zipfile.ZipFile(archive, 'w') as z:
        z.writestr('content/example/text.md', original)
    recipients = []
    with isolated() as run:
        options = []
        for role in ('writer', 'recovery'):
            identity = role + '@example.invalid'
            password = secrets.token_hex().encode()
            run('--quick-generate-key', identity, 'rsa2048', 'encr', '1d', password=password)
            recipients.append((run('--export-secret-keys', identity, password=password), password))
            options.extend(['--recipient', identity])
        encrypted = [run('--trust-model', 'always', *options, '--encrypt', data=b)
                     for b in (original, archive.getvalue())]
    verify(original, *encrypted, recipients)
    print('Synthetic GnuPG harness passed for two separate exports, manuscript, ZIP, wrong password and truncation')


if __name__ == '__main__':
    if sys.argv[1:] != ['--selftest']:
        raise SystemExit('Use --selftest for synthetic data only')
    selftest()
