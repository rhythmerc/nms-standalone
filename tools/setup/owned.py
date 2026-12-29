"""Ownership, as in open-isolation: the player's own whole copy of the game shows it. Every file is checked against Steam's version by hash, and only
then is the record written that the game is started with. No whole copy: no record. Never ship a record, or write one without this check.
The free trial may have the same files, so Steam is asked too (steam_says.py), and its answers go into the record: without a yes from it the game is the trial.

  python owned.py <the game's folder> <record> [--jobs 8]

The game is only read.
"""
import argparse, concurrent.futures, hashlib, os, subprocess, sys
APP, BUILD = 275850, 27085133
LIST = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'files-%d.txt' % BUILD)

def look(one):
    path, size, sha = one
    at = os.path.join(a.game, *path.split('/'))
    if not os.path.isfile(at): return path, 'missing'
    if os.path.getsize(at) != size: return path, 'not the size it should be'
    with open(at, 'rb') as f: return path, None if hashlib.file_digest(f, 'sha1').hexdigest() == sha else 'changed'

ap = argparse.ArgumentParser()
ap.add_argument('game'); ap.add_argument('record'); ap.add_argument('--jobs', type=int, default=8)
a = ap.parse_args()
if os.path.exists(a.record): os.remove(a.record)  # (an earlier one says nothing of this copy)
with open(LIST, encoding='utf-8') as f: files = [(p, int(n), s) for p, n, s in (line.rstrip('\n').split('\t') for line in f)]
if not any(p == 'Binaries/NMS.exe' for p, _, _ in files): sys.exit('the list of files is not whole')
with concurrent.futures.ThreadPoolExecutor(a.jobs) as pool: wrong = [(p, why) for p, why in pool.map(look, files) if why]
for p, why in wrong[:10]: print('%s: %s' % (p, why))
if wrong: sys.exit('%d of %d files are not as Steam has them: no record. Let Steam verify the game\'s files, then try again.' % (len(wrong), len(files)))
print('all %d files are as Steam has them' % len(files))
try: said = subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'steam_says.py')], capture_output=True, text=True, timeout=30)
except subprocess.TimeoutExpired: said = None
if said and said.returncode == 1: sys.exit('Steam says this account does not have the game: no record')
has = [l for l in said.stdout.splitlines() if l.startswith('has ')] if said and not said.returncode else []
if not said or said.returncode: print('Steam did not answer (%s): start it, sign in and run this again, or the game is the free trial' % (said.stderr.strip()[-200:] if said else 'it took too long'))
with open(a.record, 'w') as f: f.write('app %d\nbuild %d\n' % (APP, BUILD) + ''.join(l + '\n' for l in has))
print('record written; Steam says yes to: %s' % (', '.join(l[4:] for l in has) or 'nothing more'))
