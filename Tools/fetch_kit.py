"""Optional source for rebuilding the bundled one-shots. No network in the app."""
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import subprocess, json, hashlib

rev = 'f07ce00df34a46b6b08375be56fe116cf15782bc'
repo = 'sfzinstruments/karoryfer.big-rusty-drums'
cache = Path('.build/rusty')
# Two dynamics per instrument. The harder snare is a rimshot.
kit = [
    ('kick_24/kick','k',[9,14],['kick','oh']),
    ('snare_14/center','sn_center',[6,10],['top','btm','oh']),
    ('hihat_14/cl','ht_cl',[3,6],['cl','oh']),
    ('hihat_14/ho','ht_ho',[2,4],['cl','oh']),
    ('ride_22/rd','rd',[6,10],['cl','oh']),
    ('crash_17/cr','cr',[3,5],['oh']),
    ('china_18/cn','cn',[3,5],['oh']),
    ('tom_14/center','t14',[4,6],['cl','oh']),
    ('tom_15/center','t15',[5,7],['cl','oh']),
    ('tom_18/center','t18',[6,8],['cl','oh']),
    ('ride_22/bl','rd_bl',[2,4],['cl','oh']),
]
def sources(i,layer,rr):
    folder,prefix,levels,mics = kit[i]
    if i==1 and layer: folder,prefix,levels = 'snare_14/rimshot','sn_rims',[0,6]
    return [f'Samples/{folder}/{m}/{prefix}_vl{levels[layer]}_rr{rr+1}.flac' for m in mics]
def variants():
    for i in range(len(kit)):
        for layer in range(2):
            for rr in range(3 if i==4 else 4):
                yield i,layer,rr
if __name__=='__main__':
    cache.mkdir(parents=True,exist_ok=True)
    index = Path('.build/kit.json')
    if not index.exists():
        subprocess.run(['curl','-fsSL',f'https://api.github.com/repos/{repo}/git/trees/{rev}?recursive=1','-o',index],check=True)
    tree=json.loads(index.read_bytes())
    assert tree['sha']==rev
    files={x['path']:x for x in tree['tree']}
    paths=[s for v in variants() for s in sources(*v)]
    print(len(paths),sum(files[p]['size'] for p in paths)/1e6,'MB',flush=True)
    def fetch(path):
        dest=cache/path
        dest.parent.mkdir(exist_ok=True,parents=True)
        if not dest.exists():
            subprocess.run(['curl','-fsSL','--max-time','45','--retry','3',f'https://raw.githubusercontent.com/{repo}/{rev}/{path}','-o',dest],check=True)
        data=dest.read_bytes()
        assert hashlib.sha1(b'blob %d\0'%len(data)+data).hexdigest()==files[path]['sha'],path
    with ThreadPoolExecutor(6) as workers:
        list(workers.map(fetch,paths))
