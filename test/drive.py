#!/usr/bin/env python3
"""Runs the host build of q2-ipodgames as Q2 Pod would (fake /dev/fb0 from fbshim.so, input as
datagrams on /tmp/q2-ipodgames.input.sock, TERM to end it), against a GitHub made of files
(IPG_API, IPG_RAW: file:// folders), with test/fakegame standing in for the games' binaries.

It checks: the catalogue and releases are read; GET installs a release (a zip with its card folder
inside, and one with the files at its root); UPDATE replaces what the release has and leaves the
player's .ipg and saves alone; PLAY starts the game from its folder with Q2 Pod's sound arguments
and every datagram is passed on to it; the store comes back when it ends; a TERM while a game runs
ends both. Frames land in OUT_DIR/*.raw (view.py makes them PNGs).

Usage: drive.py BUILD_DIR OUT_DIR"""
import json, os, shutil, signal, socket, subprocess, sys, tempfile, time, zipfile

build, outdir = map(os.path.abspath, sys.argv[1:3])
repo = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOCK = '/tmp/q2-ipodgames.input.sock'
tmp = tempfile.mkdtemp()
card, gh = os.path.join(tmp, 'card'), os.path.join(tmp, 'github')
app = os.path.join(card, '.ipodgames')
os.makedirs(app)
shutil.copy(os.path.join(build, 'q2-ipodgames'), app)
fake = os.path.join(build, 'fakegame')
icons = {'vortex': os.environ.get('VX_ICON'), 'challengerdeep': os.environ.get('CD_ICON')}

# the catalogue as shipped, but its source is our file GitHub
cat = open(os.path.join(repo, 'catalog.txt')).read()
remote = os.path.join(gh, 'catalog.txt')
os.makedirs(gh)
cat_local = cat.replace('https://raw.githubusercontent.com/Carbon-66/Q2-iPodGames/main/catalog.txt', 'file://' + remote)
open(os.path.join(app, 'catalog.txt'), 'w').write(cat_local)
# the remote one has a changed word, to show it's read
open(remote, 'w').write(cat_local.replace('Breakout down a tube.', 'Breakout down a tube (from GitHub).'))

lists = {}

def release(owner_repo, tag, date, zipname, members, notes='', draft=False, pre=False):
    """adds a release to the repository's list (newest first, as GitHub gives it); members None: no assets"""
    d = os.path.join(gh, 'api', 'repos', owner_repo)
    os.makedirs(d, exist_ok=True)
    rel = {'tag_name': tag, 'name': f'{owner_repo} {tag}', 'published_at': date, 'body': notes, 'draft': draft,
           'prerelease': pre, 'assets': []}
    lists.setdefault(owner_repo, []).insert(0, rel)
    json.dump(lists[owner_repo], open(os.path.join(d, 'releases'), 'w'))  # file:// drops ?per_page=10
    if members is None:
        json.dump(lists[owner_repo], open(os.path.join(d, 'releases'), 'w'))
        return
    zp = os.path.join(gh, 'dl', owner_repo, tag, zipname)
    os.makedirs(os.path.dirname(zp), exist_ok=True)
    with zipfile.ZipFile(zp, 'w', zipfile.ZIP_DEFLATED) as z:
        for name, data in members.items():
            if name.endswith('/'):
                z.writestr(zipfile.ZipInfo(name), '')
            else:
                z.writestr(name, data)
    rel['assets'] = [{'name': 'source.tar.gz', 'size': 1, 'browser_download_url': 'file:///nope'},
                     {'name': zipname, 'size': os.path.getsize(zp), 'browser_download_url': 'file://' + zp}]
    json.dump(lists[owner_repo], open(os.path.join(d, 'releases'), 'w'))

fake_bin = open(fake, 'rb').read()
# a fallback folder name alone, as Vortex and Challenger Deep have, doesn't keep a game at the root
fake_bin = fake_bin + b'\0/mnt/mmc/.vortex\0/mnt/mmc/.challengerdeep\0/mnt/mmc/.mini-golf\0'
zuma_bin = fake_bin + b'\0/mnt/mmc/.zuma/assets\0'  # a game that names its own root folder
icon_v = open(icons['vortex'], 'rb').read()
icon_c = open(icons['challengerdeep'], 'rb').read()
release('Carbon-66/Q2-Vortex', '1.1', '2026-11-28T10:00:00Z', 'Q2-Vortex-cardRELEASE.zip',
        {'.vortex/': b'', '.vortex/q2-vortex': fake_bin + b'\0vortex 1.1', '.vortex/q2app': b'name=Vortex\ngame=1\naudio=1\n',
         '.vortex/icon.png': icon_v, '.vortex/README.txt': b'new readme 1.1\n', '../evil.txt': b'no'},
        'Faster bat on the wheel.\r\nNew sound test.')
release('Carbon-66/Q2-ChallengerDeep', '1.0', '2026-11-23T03:09:14Z', 'challenger-deep-1.1-card.zip',
        {'q2-challengerdeep': fake_bin, 'q2app': b'name=Challenger Deep\ngame=1\naudio=1\n', 'icon.png': icon_c,
         'README.txt': b'cd\n'})
# Zuma ships only betas; Diamond Crush's newest is a draft and the one before has no zip
release('lampsonlnguyen/q2-zuma', '1.2.0-beta.6', '2026-11-19T06:54:21Z', 'q2-zuma.zip', {'.zuma/q2-zuma': zuma_bin, '.zuma/q2app': b'name=Zuma\ngame=1\n'}, pre=True)
release('lampsonlnguyen/q2-zuma', '1.2.0-beta.7', '2026-11-20T17:36:59Z', 'q2-zuma.zip', {'.zuma/q2-zuma': zuma_bin, '.zuma/q2app': b'name=Zuma\ngame=1\n'}, pre=True)
release('lampsonlnguyen/q2-diamond-crush', '1.0.0', '2026-11-18T09:18:31Z', 'q2-diamond-crush.zip', {'.diamond-crush/q2-diamond-crush': fake_bin, '.diamond-crush/q2app': b'name=Diamond Crush\ngame=1\n', '.diamond-crush/icon.png': icon_v, '.diamond-crush/assets/icon.png': b'not this one'})
release('lampsonlnguyen/q2-diamond-crush', 'v1.1.0', '2026-11-19T01:14:48Z', '', None)
release('lampsonlnguyen/q2-diamond-crush', 'v1.3.0', '2026-11-20T07:02:37Z', 'q2-diamond-crush.zip', {'.diamond-crush/q2app': b'x'}, draft=True)
for r in ['lampsonlnguyen/q2-minigolf', 'lampsonlnguyen/q2-pego']:  # no releases yet
    os.makedirs(os.path.join(gh, 'api', 'repos', r), exist_ok=True)
    open(os.path.join(gh, 'api', 'repos', r, 'releases'), 'w').write('[]')
# Zuma is on the card already, put there by Q2 Pod's App Store: the same files as beta.7, version unknown
zm = os.path.join(card, '.zuma')
os.makedirs(zm)
open(os.path.join(zm, 'q2-zuma'), 'wb').write(zuma_bin)
os.chmod(os.path.join(zm, 'q2-zuma'), 0o755)
open(os.path.join(zm, 'q2app'), 'wb').write(b'name=Zuma\ngame=1\n')
# Mini Golf is on the card already, in its own-named folder (catalog.txt's folder: .mini-golf)
mg = os.path.join(card, '.mini-golf')
os.makedirs(mg)
shutil.copy(fake, os.path.join(mg, 'q2-mini-golf'))
open(os.path.join(mg, 'q2app'), 'w').write('name=Mini Golf\ngame=1\n')
raw = os.path.join(gh, 'raw', 'Carbon-66', 'Q2-ChallengerDeep', 'HEAD', 'card')
os.makedirs(raw)
open(os.path.join(raw, 'icon.png'), 'wb').write(icon_c)

# Vortex 1.0 is already on the card (the store put it there), with the player's .ipg and a save
vx = os.path.join(card, '.vortex')  # at the root, as an older store or Q2 Pod's App Store put it
os.makedirs(vx)
shutil.copy(fake, os.path.join(vx, 'q2-vortex'))
open(os.path.join(vx, 'icon.png'), 'wb').write(icon_v)
open(os.path.join(vx, 'README.txt'), 'w').write('old readme 1.0\n')
open(os.path.join(vx, 'Vortex.ipg'), 'w').write('the player\'s own')
open(os.path.join(vx, 'vortex.sav'), 'w').write('scores\n')
open(os.path.join(app, 'ipodgames.sav'), 'w').write('game\tvortex\t3\t1764300000\t1.0\n')

vx_root, mg_root = vx, mg
vx = os.path.join(app, 'games', 'vortex')  # where the store moves it
dump = os.path.join(tmp, 'fb.raw')
env = dict(os.environ, LD_PRELOAD=os.path.join(build, 'fbshim.so'), FB_DUMP=dump, FB_FINAL=os.path.join(tmp, 'fb.final'),
           IPG_API='file://' + os.path.join(gh, 'api'), IPG_RAW='file://' + os.path.join(gh, 'raw'), TZ='UTC', IPG_TEST_DELAY_MS='2500', FB_MEM=os.path.join(tmp, 'fb.mem'), FAKE_DRAW='1')
if os.path.exists(SOCK):
    os.unlink(SOCK)
proc = subprocess.Popen([os.path.join(app, 'q2-ipodgames'), 'plughw:0,0', '80'], env=env, cwd=tmp)
log = os.path.join(app, 'ipodgames.log')
fails = []

def logtext():
    return open(log).read() if os.path.exists(log) else ''

def wait_for(cond, secs, what):
    end = time.time() + secs
    while time.time() < end:
        if cond():
            return True
        time.sleep(0.05)
    fails.append(f'no {what} after {secs} s')
    return False

def check(ok, what):
    print(('ok: ' if ok else 'FAIL: ') + what)
    if not ok:
        fails.append(what)

wait_for(lambda: os.path.exists(SOCK), 5, 'input socket')
s = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)

def send(m):
    s.sendto(m.encode(), SOCK)
    time.sleep(0.03)

def key(code):
    send(f'k d {code}'); send(f'k u {code}'); time.sleep(0.25)

def wheel(steps):  # clockwise (down) for positive steps
    for _ in range(abs(steps)):
        send(f'w {-22 if steps > 0 else 22}')
    time.sleep(0.3)

def tap(x, y):
    send(f't d {x} {y}'); send(f't u {x} {y}'); time.sleep(0.3)

def snap(name):
    time.sleep(0.6)
    data = open(dump, 'rb').read()
    open(os.path.join(outdir, name + '.raw'), 'wb').write(data)

time.sleep(0.4)
check(not os.path.exists(vx_root) and os.path.exists(os.path.join(vx, 'Vortex.ipg')) and os.path.exists(os.path.join(vx, 'vortex.sav')),
      "a game at the card's root moved into .ipodgames/games with its .ipg and save")
check(not os.path.exists(mg_root) and os.path.exists(os.path.join(app, 'games', 'mini-golf', 'q2-mini-golf')), 'catalogue folder override moved in too')
check(os.path.exists(os.path.join(zm, 'q2-zuma')) and not os.path.exists(os.path.join(app, 'games', 'zuma')),
      'a game whose program names its root folder stays there')
key(223); wheel(1)  # Installed (Mini Golf, Vortex): Vortex
key(171)  # Play/Pause straight away, with GitHub still being asked: Vortex starts, the check goes on
check(wait_for(lambda: os.path.exists(os.path.join(vx, 'started.txt')), 3, 'Vortex started during the check'), 'an installed game starts without waiting for GitHub')
check('net: file://' not in logtext(), 'the check was still going when the game started')
send('k d 171'); time.sleep(0.8)
os.unlink(os.path.join(vx, 'started.txt')); os.unlink(os.path.join(vx, 'received.txt'))
check('vortex ended with 0' in logtext(), 'back from the game started during the check')
send('k u 171'); key(222)  # back to Store
wait_for(lambda: 'q2-pego/releases' in logtext(), 10, 'GitHub asked')
time.sleep(0.8)
check('Q2-Vortex/releases?per_page=10 -> 200' in logtext(), 'Vortex release read')
check(os.path.exists(os.path.join(app, 'cache', 'challengerdeep.png')), 'icon of a game not on the card fetched')
check(os.path.exists(os.path.join(app, 'catalog-cache.txt')), 'catalogue fetched and kept')
snap('1-featured')
send('k d 171'); send('k u 171'); time.sleep(0.2)  # Play/Pause on the first banner: the newest, Vortex
check(wait_for(lambda: os.path.exists(os.path.join(vx, 'started.txt')), 5, 'Vortex started'), 'Play/Pause starts the highlighted game')
time.sleep(0.3)
for m in ['w -40', 'k d 218', 'k u 218', 't d 100 200', 't u 100 200']:
    send(m)
time.sleep(0.3)
started = open(os.path.join(vx, 'started.txt')).read() if os.path.exists(os.path.join(vx, 'started.txt')) else ''
check(f'cwd {vx}' in started and 'argv1 plughw:0,0' in started and 'argv2 80' in started, 'game started in its folder with the sound arguments')
send('k d 171')  # the fake game ends on Play/Pause
time.sleep(0.8)
rec = open(os.path.join(vx, 'received.txt')).read().split('\n') if os.path.exists(os.path.join(vx, 'received.txt')) else []
check(rec[:5] == ['w -40', 'k d 218', 'k u 218', 't d 100 200', 't u 100 200'], 'input passed on untouched')
check(wait_for(lambda: 'vortex ended with 0' in logtext(), 3, 'store back'), 'store back after the game')
send('k u 171'); time.sleep(0.3)
snap('2-featured-after-play')
tap(228, 39)  # What's Hot, by touch
snap('2b-whats-hot-tapped')
wheel(-3)  # up past the banners: the wheel's highlight on New / What's Hot
snap('2c-segment-wheel')
wheel(1)

wheel(6)
snap('2d-store-scrolled')
wheel(-6)
key(223)  # Next: Installed
snap('3-installed')
key(223)  # Updates
snap('4-updates')
check(os.path.exists(dump), 'drawn')
sav = open(os.path.join(app, 'ipodgames.sav')).read()
check('rel\tzuma\t1.2.0-beta.7\t' in sav, 'a pre-release is offered when there is nothing else')
check('game\tzuma\t0\t0\t1.2.0-beta.7\n' in sav, 'a game installed elsewhere with the release\'s files needs no update')
check(open(os.path.join(app, 'cache', 'diamond-crush.png'), 'rb').read() == icon_v and 'diamond-crush: icon from its release zip' in logtext(),
      "a game with no icon in its repository gets the one in its release zip")
check('challengerdeep: icon from the repository' in logtext(), 'an icon from the repository when it has one')
check('zuma: the card already has 1.2.0-beta.7' in logtext() and 'vortex: the card differs from 1.1' in logtext(), 'installed files compared with the release')
check('rel\tdiamond-crush\t1.0.0\t' in sav, 'drafts and releases without a zip are passed over')
check('rel\tmini-golf\t-\t' in sav and 'game\tmini-golf\t' in sav, 'catalogue folder override, and no release yet')
# Updates: the Vortex update sorts first; open it and press UPDATE (second button after PLAY)
key(218)
snap('5-vortex-page')
wheel(1); key(218)
wait_for(lambda: 'unpacked' in logtext() and logtext().count('unpacked') >= 1, 10, 'update unpacked')
time.sleep(0.6)
snap('6-vortex-updated')
check(open(os.path.join(vx, 'README.txt')).read() == 'new readme 1.1\n', 'update replaced the release files')
check(open(os.path.join(vx, 'Vortex.ipg')).read() == "the player's own" and os.path.exists(os.path.join(vx, 'vortex.sav')),
      "update kept the player's .ipg and save")
check(not os.path.exists(os.path.join(card, 'evil.txt')) and not os.path.exists(os.path.join(tmp, 'evil.txt')), 'no path escapes the card folder')
# Uninstall, at the bottom of the page: the wheel scrolls down to it, Centre asks, the wheel picks
wheel(12)
snap('6b-page-bottom')
key(218)
snap('6c-uninstall-confirm')
wheel(1); key(218)
time.sleep(0.4)
left = sorted(os.listdir(vx)) if os.path.isdir(vx) else []
check(left == ['Vortex.ipg'], f"Uninstall deleted Vortex but kept the player's .ipg ({left})")
snap('6d-uninstalled')
key(170)  # back: Vortex and Challenger Deep both GET now, in catalogue order
wheel(1); key(218)
snap('7-cd-page')
key(218)
wait_for(lambda: logtext().count('unpacked') >= 2, 10, 'install unpacked')
time.sleep(0.6)
cd = os.path.join(app, 'games', 'challengerdeep')
check(not os.path.exists(os.path.join(card, '.challengerdeep')), "GET installs inside .ipodgames, not at the card's root")
check(os.path.exists(os.path.join(cd, 'q2-challengerdeep')) and os.access(os.path.join(cd, 'q2-challengerdeep'), os.X_OK), 'GET installed a root-level zip as .challengerdeep')
snap('8-cd-installed')
sav = open(os.path.join(app, 'ipodgames.sav')).read()
check('game\tvortex\t5\t0' not in sav and 'game\tvortex\t5\t' in sav and 'game\tvortex\t5\t' + sav.split('game\tvortex\t5\t')[1].split('\t')[0] + '\t-\n' in sav and 'game\tchallengerdeep\t0\t0\t1.0' in sav, 'plays and installed versions saved')
# PLAY it, then a held Return (Q2 Pod's TERM) while it runs
store_page = open(os.path.join(tmp, 'fb.mem.y')).read().strip()
key(218)
wait_for(lambda: os.path.exists(os.path.join(cd, 'started.txt')), 5, 'Challenger Deep started')
wait_for(lambda: open(os.path.join(tmp, 'fb.mem.y')).read().strip() != store_page, 3, 'the game\'s frame up')
time.sleep(0.3)
proc.send_signal(signal.SIGTERM)
try:
    code = proc.wait(6)
except subprocess.TimeoutExpired:
    proc.kill(); code = 'hung'
check(code == 0, f'TERM during a game ends the store cleanly (status {code})')
check('challengerdeep ended with 143' in logtext(), 'the game got the TERM')
check(not os.path.exists(SOCK), 'socket removed')
fin = open(os.path.join(tmp, 'fb.final')).read() if os.path.exists(os.path.join(tmp, 'fb.final')) else ''
check(fin.startswith('yoffset 0 '), 'panel handed back on Q2 Pod\'s page: ' + fin.strip())
# what showed between the game's end and Q2 Pod's repaint: the game's last frame, not the store
page = open(os.path.join(tmp, 'fb.mem'), 'rb').read()[int(fin.split()[1]) * 320 * 4:][:320 * 375 * 4]
red = page.count(bytes([0, 0, 255, 255]))
check(red > 320 * 375 * 0.99, f'a held Return in a game shows the game\'s last frame, not the store ({red} red pixels)')
# a bad tap on an alert-free screen etc. is covered by the run itself; the log for the record
open(os.path.join(outdir, 'log.txt'), 'w').write(logtext())
print('FAILED: ' + '; '.join(fails) if fails else 'all ok')
sys.exit(1 if fails else 0)
