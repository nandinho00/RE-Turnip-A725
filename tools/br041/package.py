import sys,json,zipfile
from pathlib import Path
w=Path(sys.argv[1])
with zipfile.ZipFile(w/"RE-Turnip-A725-EXP21-Gameplay-Compatibility.zip") as src, zipfile.ZipFile(w/"RE-Turnip-A725-BR04.1.zip","w",zipfile.ZIP_DEFLATED) as dst:
    for n in src.namelist():
        data=src.read(n)
        if n.endswith(".so") and b"BR04.1 subgroup" not in data:
            raise RuntimeError("Missing BR04.1 binary signature")
        if n=="meta.json":
            m=json.loads(data);m.update(name="RE-Turnip A725 BR04.1 Banner Half Wave A725",description="BR04 half-wave; physical subgroup diagnostics",packageVersion="1041");data=json.dumps(m,indent=2).encode()
        dst.writestr(n,data)
