"""Makes our version of the game's frame (its PIPELINES/*.BIN are XML) from the player's own archive, for the folder that stands before the game's:
  python pipeline.py <game folder> <NMS_HOME> [--empty STAGE,STAGE,...] [--off]     --off: the game's own again
The result is derived from the game's file: it is made on the player's machine and stays there."""
import argparse, fnmatch, os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pak import Pak, write
ap = argparse.ArgumentParser(); ap.add_argument('game'); ap.add_argument('home'); ap.add_argument('--empty', default=''); ap.add_argument('--off', action='store_true')
ap.add_argument('--file', default='PIPELINES/PIPELINEDEFERRED.BIN')
a = ap.parse_args()
to = os.path.join(a.home, 'nms/GAMEDATA/PCBANKS/NMSARC.PIPELINES.PAK')
if a.off:
    if os.path.exists(to): os.remove(to)
    sys.exit()
pak = Pak(os.path.join(a.game, 'GAMEDATA/PCBANKS/NMSARC.pipelines.pak'))
xml, done = pak.get(a.file).decode('utf-8-sig'), []
xml = re.sub(r'<!--.*?-->', '', xml, flags=re.S)
def stage(m):
    if not any(fnmatch.fnmatchcase(m[2], p) for p in a.empty.split(',')): return m[0]
    done.append(m[2])
    return m[1] + '\n    </Stage>'
xml = re.sub(r'(<Stage id="([^"]+)"[^>]*>)(.*?)</Stage>', stage, xml, flags=re.S)
os.makedirs(os.path.dirname(to), exist_ok=True)
write(pak, to, {a.file: xml.encode()})
if Pak(to).get(a.file) != xml.encode(): sys.exit('what was written does not read back')
print('emptied %d stages: %s' % (len(done), ' '.join(done)))
