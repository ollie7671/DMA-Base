#!/usr/bin/env python3
"""Fetch exact official SDK headers for reproducible builds; no DLLs/firmware."""
import hashlib
from pathlib import Path
import sys
import urllib.request

FILES = [
    ('ufrisk/MemProcFS', '4ab7925a6afea1d269f472f615a2014efadc16ad', 'includes/vmmdll.h', 'vmmdll.h', '0a44905d0b868da5dfb80fb25e7356db42c0abff437d02b41ca04ff40035d54f'),
    ('ufrisk/LeechCore', '23f1919853d4e365e6873576e0f58176c84f81a4', 'includes/leechcore.h', 'leechcore.h', 'd3dd1553cd3dc57e620722e6d4456e9aaa819a97066119c921db43aac1c3f6e3'),
    ('ufrisk/MemProcFS', '4ab7925a6afea1d269f472f615a2014efadc16ad', 'LICENSE', 'MemProcFS-LICENSE', '8486a10c4393cee1c25392769ddd3b2d6c242d6ec7928e1414efff7dfb2f07ef'),
    ('ufrisk/LeechCore', '23f1919853d4e365e6873576e0f58176c84f81a4', 'LICENSE', 'LeechCore-LICENSE', '589ed823e9a84c56feb95ac58e7cf384626b9cbf4fda2a907bc36e103de1bad2'),
]

def main():
    root = Path(sys.argv[1] if len(sys.argv)>1 else 'build-sdk/memprocfs')
    root.mkdir(parents=True, exist_ok=True)
    for repo, commit, source, name, digest in FILES:
        with urllib.request.urlopen(f'https://raw.githubusercontent.com/{repo}/{commit}/{source}', timeout=60) as response:
            data=response.read()
        if hashlib.sha256(data).hexdigest()!=digest:
            raise RuntimeError(f'Hash mismatch: {name}')
        (root/name).write_bytes(data)
    if sys.platform!='win32':
        # Case-sensitive cross-build hosts need the Windows SDK spelling alias.
        (root/'Windows.h').write_text('#include <windows.h>\n')
    print(f'Verified official headers and licenses: {root}')

if __name__=='__main__': main()
