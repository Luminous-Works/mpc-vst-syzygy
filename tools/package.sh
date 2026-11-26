#!/usr/bin/env bash
# Local test package: the SDK zip plus our licence files, which the SDK packager leaves out.
set -e
cd "$(dirname "$0")/.."
python ../mpc-plugin-builder-sdk/tools/package.py "$PWD"
python - <<'PY'
import zipfile
with zipfile.ZipFile('dist/syzygy-0.1.0-mpc.zip','a',zipfile.ZIP_DEFLATED) as z:
    for f in ('LICENSE','THIRD_PARTY_NOTICES.md'):
        z.write(f,f)
z=zipfile.ZipFile('dist/syzygy-0.1.0-mpc.zip')
assert z.testzip() is None
names=z.namelist(); print(len(names),'files; licences:', [n for n in names if n in ('LICENSE','THIRD_PARTY_NOTICES.md')])
print('scripts in zip:', [n for n in names if n.endswith(('.sh','.awk'))])
PY
