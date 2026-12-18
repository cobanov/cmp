"""Inventory the exact source packages for the shared objects in the bundle."""
import subprocess as sp
import sys
import pathlib
from urllib.parse import quote

libs = pathlib.Path(sys.argv[1])
paths = [pathlib.Path('/lib/ld-linux-aarch64.so.1')]
for line in sp.check_output(['ldd', 'build/cmp'], text=True).splitlines():
    cols=line.split()
    if len(cols)>=3 and cols[1]=='=>' and (libs/pathlib.Path(cols[2]).name).is_file():
        paths.append(pathlib.Path(cols[2]))
owners={}
for line in sp.check_output(['dpkg-query','-S',*[str(p.resolve()) for p in paths]],text=True).splitlines():
    pkg,_,path=line.partition(': ')
    owners[path]=pkg
packages={}
for line in sp.check_output(['dpkg-query','-W','-f=${binary:Package}\\t${source:Package}\\t${source:Version}\\n'], text=True).splitlines():
    pkg,source,version=line.split('\t')
    packages[pkg]=(source,version)
seen=set()
for p in sorted(paths,key=lambda x:x.name):
    pkg=owners[str(p.resolve())]
    source,version=packages[pkg]
    print(p.name,pkg,source,version,'https://snapshot.debian.org/package/'+source+'/'+quote(version,safe='')+'/',sep='\t')
    seen.add(p.name)
assert seen == {p.name for p in libs.iterdir()}
