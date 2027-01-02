#!/usr/bin/env python3
import csv,json,pathlib,subprocess,sys,tempfile
P=str(pathlib.Path(sys.argv[1]).resolve())
def run(data,*args):
 with tempfile.NamedTemporaryFile() as f:
  f.write(data);f.flush();return subprocess.run([P,f.name,*args],text=True,capture_output=True)
def ck(x,m):
 if not x:raise AssertionError(m)
r=run(b"AAAABBBBAAAA","4");ck(r.returncode==0,r.stderr);ck("Duplicates: 1" in r.stdout,"duplicate")
ck("Potential savings: 33.33%" in r.stdout,"savings")
r=run(b"AABBAAC","2");ck(r.returncode==0 and "Duplicates: 1" in r.stdout,"partial block")
r=run(b"AAAAxxxxAAAAyyyyAAAA","4","--json");j=json.loads(r.stdout)
ck(j["duplicate_blocks"]==2 and j["duplicate_groups"]==1,"repeat blocks")
ck(j["redundant_bytes"]==8 and len(j["duplicates"])==2,"duplicate details")
with tempfile.TemporaryDirectory() as d:
 p=pathlib.Path(d)/"line\nbreak.bin";p.write_bytes(b"AAAABBBBAAAA")
 r=subprocess.run([P,str(p),"4","--json"],text=True,capture_output=True)
 ck(r.returncode==0 and json.loads(r.stdout)["file"]==str(p),"JSON escaping")
r=run(b"AAAABBBBAAAA","4","--csv");rows=list(csv.DictReader(r.stdout.splitlines()))
s={x["metric"]:x["value"] for x in rows if x["record_type"]=="summary"}
ck(s["potential_savings_percent"]=="33.33","CSV savings")
r=run(b"AAAABBBB","4","--wrap","--json");ck(json.loads(r.stdout)["boundary_changes"]==2,"wrap")
ck(subprocess.run([P,"--help"]).returncode==0,"help")
v=subprocess.run([P,"--version"],text=True,capture_output=True);ck("2.0.0" in v.stdout,"version")
ck(run(b"","4").returncode!=0,"empty");ck(run(b"data","0").returncode!=0,"zero")
ck(run(b"data","4","--json","--csv").returncode!=0,"conflicting formats")
print("All BlockScope v2.0.0 tests passed.")
