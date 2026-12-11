import sys,json,zipfile
from pathlib import Path
w=Path(sys.argv[1])
with zipfile.ZipFile(w/"RE-Turnip-A725-EXP21-Gameplay-Compatibility.zip") as src, zipfile.ZipFile(w/"RE-Turnip-A725-BR04.zip","w",zipfile.ZIP_DEFLATED) as dst:
    for n in src.namelist():
        data=src.read(n)
        if n=="meta.json":
            m=json.loads(data);m.update(name="RE-Turnip A725 BR04 Banner Half Wave A725",description="EXP21 baseline; Banner compute mesh emulation",packageVersion="104");data=json.dumps(m,indent=2).encode()
        dst.writestr(n,data)
