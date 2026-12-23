# iPod Classic: Collection

A store for the Shanling Q2 under [Q2 Pod](https://github.com/DiamondBond/q2-pod), styled after the
first iPhone App Store, for the Q2 ports of the click-wheel iPod games. It's a **card game** in
Library → Games that lists the games, installs and updates them from GitHub, and starts them.

The games aren't built in. [`catalog.txt`](catalog.txt) names each game's repository, and the
store installs that repository's newest release that has a card zip. Pre-releases count, because
several of the games only ship betas:

| Game | Repository |
| --- | --- |
| Vortex | [Carbon-66/Q2-Vortex](https://github.com/Carbon-66/Q2-Vortex) |
| Challenger Deep | [Carbon-66/Q2-ChallengerDeep](https://github.com/Carbon-66/Q2-ChallengerDeep) |
| Zuma | [lampsonlnguyen/q2-zuma](https://github.com/lampsonlnguyen/q2-zuma) |
| Mini Golf | [lampsonlnguyen/q2-minigolf](https://github.com/lampsonlnguyen/q2-minigolf) (card folder `.mini-golf`) |
| Diamond Crush | [lampsonlnguyen/q2-diamond-crush](https://github.com/lampsonlnguyen/q2-diamond-crush) |
| Pego | [lampsonlnguyen/q2-pego](https://github.com/lampsonlnguyen/q2-pego) |
| Texas Hold'em | [lampsonlnguyen/q2-poker](https://github.com/lampsonlnguyen/q2-poker) (a remake: needs no `.ipg`) |

The player's guide (install, controls, tabs) is [card/README.txt](card/README.txt), copied into the
card folder as `README.txt`.

## Adding a game, or shipping an update

- **An update to a game**: publish a new release in the game's repository with its card zip
  attached, as you already do for Q2 Pod's App Store. Every store shows UPDATE the next time it
  checks. The release's notes appear as "What's New".
- **A new game**: add a block to `catalog.txt` in this repository's `main` branch and push. Each
  store fetches the catalogue from its `source:` line when it checks GitHub, so no new build of
  the store is needed. The bundled copy is only the fallback for a store that has never been
  online.

`source:` points at `https://raw.githubusercontent.com/Carbon-66/Q2-iPodGames/main/catalog.txt`.
If the repository has another name, change that line before building.

Games are installed in `.ipodgames/games/<id>`, not at the card's root, so Q2 Pod's Games list
(which scans only the root for `q2app`) shows the store once instead of every game twice. When
the store starts, it moves catalogue games found at the root into `games/`, along with the player's
`.ipg` and saves (a `rename`, so nothing is copied).

A game stays at the root (`.<id>`) when either of these holds:
- its program opens its own root folder by name, like `/mnt/mmc/.zuma/assets/...`;
- its catalogue block says `root: yes`.

A bare `/mnt/mmc/.<id>` doesn't count. Vortex and Challenger Deep carry one only as a fallback
for when `argv[0]` has no folder, and otherwise use the folder they're started in. The store
starts every game from its own folder, with its full path as `argv[0]`.

A game's release must be a zip containing its card folder: the folder holding `q2app`, anywhere
in the zip (`.vortex/q2app` and `q2app` at the root both work). The card folder's name is the
repository's name less `q2-`, in lower case, which is how Q2 Pod's App Store names it too. A game
whose folder is named differently says so with `folder:` (Mini Golf's is `.mini-golf`). Files
already in the folder that the zip doesn't have (the player's `.ipg`, saves) are left alone. Icons
of games not yet installed come from `card/icon.png` in the game's repository.

## How it starts a game

Q2 Pod only knows about the store, so its input datagrams arrive on
`/tmp/q2-ipodgames.input.sock`. The store forks the game's own binary (`q2-<id>` in
`.ipodgames/games/<id>`, run from that folder, with Q2 Pod's sound arguments) and passes every datagram on to
`/tmp/q2-<id>.input.sock` unchanged. The game owns `/dev/fb0` until it exits, then hands back the
page the store last showed, and the store redraws. Holding Return makes Q2 Pod TERM the store,
which TERMs the game. The game is also set to get a TERM if the store dies first
(`PR_SET_PDEATHSIG`).

When that TERM comes while a game is running, the store copies the game's last frame onto the
panel page that isn't showing, and draws nothing more. So what shows between the game ending and
Q2 Pod repainting is the game, not a flash of the store.

So a game that exits by itself (Vortex's Exit Game) returns to the store. A game whose only way out
is a held Return (Challenger Deep) leaves the store too.

## Networking

libcurl is the rootfs's own, opened with `dlopen` as Wordle for Q2 does. Without it, the store
still starts what's installed. Requests:

- `GET https://api.github.com/repos/<owner>/<repo>/releases?per_page=10`: the newest release
  that isn't a draft and has a `.zip` asset, which may be a pre-release. Its tag, date, notes and
  zip are used. Unauthenticated, so GitHub allows 60 an hour per address. A store asks once
  per game each time it opens or Check Now is pressed.
- The asset's `browser_download_url` (redirects followed), up to 48 MB. This is fetched for
  GET and UPDATE, and also when an installed game's recorded tag isn't the newest. In that case the
  game's `q2-<id>` and `q2app` on the card are compared with the zip's, by size and CRC-32. If they
  match, the card is taken to have that release and UPDATE isn't offered. That covers games installed by
  Q2 Pod's App Store or by hand, and tags that moved on with the program unchanged.
- Icons of games not on the card: `https://raw.githubusercontent.com/<owner>/<repo>/HEAD/card/icon.png`,
  or else the `icon.png` in the release zip's card folder, which every card game has. They're kept in
  `cache/<id>.png` and show as each one arrives, not when the whole check ends. Games whose release
  is already known get theirs before anything else is asked. The card zip ships `cache/` with the
  icons of games whose icons are in this repository (`card/cache/`), so those show with no
  network at all.

OpenSSL's functions for skipping certificate dates are looked up through libcurl's own handle, so
they come from the OpenSSL libcurl loaded. Q2 Pod 2.0 rebuilt its libraries. Opening `libssl.so.1.1`
by name found a different version from libcurl's, and the store crashed on its first request. A
crash now writes `crash: signal N while fetching <address>` to the log before the store quits.

Certificates are checked against `cacert.pem` in the card folder, falling back to
`/etc/scrobble-ca.pem`. Their dates aren't checked (Q2 Pod's `tls_untimed`). What GitHub last said
is kept in `ipodgames.sav`, so the store looks right offline.

## Building

```sh
./build.sh       # build/q2-ipodgames and dist/.ipodgames (copy .ipodgames to the card's root)
test/run.sh      # host tests: the real store on a fake Q2 panel against a GitHub made of files
```

This needs `clang`, `ld.lld`, `python3` with Pillow, and Liberation Sans (`LIBERATION_DIR`). It's
built as Vortex and Challenger Deep are, with no MIPS sysroot. MIPS32r2 little-endian, o32, FR=1,
NaN2008, glibc 2.28, interpreter `/lib/ld-linux-mipsn8.so.1`. `sysroot/stubs/gen.py` makes stub
`libc.so.6`, `libpthread.so.0` and `libdl.so.2`. If you add a libc call, add it there too.
`cacert.pem` is Mozilla's roots (`CACERT`, default Python's certifi).

The host tests need the host's libcurl. `test/fakegame.c` stands in for a game: it binds its socket
as a real one does and records what it receives. They check:

- GET of both zip layouts.
- Pre-release-only repositories.
- Drafts and zip-less releases being passed over.
- The `folder:` override.
- Uninstall keeping the player's `.ipg`.
- Root installs moving into `games/` with their `.ipg` and saves.
- A game that opens its root folder by name staying put, while bare fallback names are ignored.
- GET installing inside.
- A held Return mid-game leaving the game's frame on the panel. `FB_MEM` makes fbshim's panel shared
  between the store and the game, as on the Q2.
- UPDATE keeping the `.ipg` and saves.
- No path escaping the folder.
- Input passing through untouched.
- Coming back after the game.
- A TERM during a game ending both cleanly.

## Layout

| Path | What it is |
| --- | --- |
| `src/q2.c` | The platform: panel, input, starting a game and relaying its input, `main()` |
| `src/store.c` | The store's screens and controls |
| `src/net.c` | The catalogue, GitHub's API, downloads, unpacking, the save file |
| `src/gfx.c` | Gradients, rounded boxes, masks, scaled icons, text, PNG |
| `src/inflate.c` | Raw deflate (after zlib's puff), from Vortex for Q2 |
| `tools/` | The baked type, the tab icons, the card icon |
| `catalog.txt` | The games |
| `test/` | Host build, fake framebuffer, fake game, scripted run, frame viewer |
