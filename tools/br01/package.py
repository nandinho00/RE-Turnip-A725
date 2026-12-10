import sys,json,zipfile
from pathlib import Path
w=Path(sys.argv[1])
with zipfile.ZipFile(w/"RE-Turnip-A725-EXP21-Gameplay-Compatibility.zip") as src, zipfile.ZipFile(w/"RE-Turnip-A725-BR01.zip","w",zipfile.ZIP_DEFLATED) as dst:
    for n in src.namelist():
        data=src.read(n)
        if n=="meta.json":
            m=json.loads(data);m.update(name="RE-Turnip A725 BR01 SSBO Diagnostic",description="EXP21 baseline; SSBO lowering diagnostic",packageVersion="101");data=json.dumps(m,indent=2).encode()
        dst.writestr(n,data)
