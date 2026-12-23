iPOD CLASSIC: COLLECTION for the Shanling Q2 (Q2 Pod)
====================================================

A store for the Q2 ports of the click-wheel iPod games, in the style of the first iPhone App Store.
It installs, updates and starts them. The games aren't inside it: each one is a GitHub repository,
and GET and UPDATE download that repository's newest release (betas included). The catalogue has
Vortex, Challenger Deep, Zuma, Mini Golf, Diamond Crush, Pego and Texas Hold'em.

INSTALL
1. Copy the .ipodgames folder to the root of the card. On a Mac, press Cmd-Shift-. in Finder to
   see dot-folders.
2. Eject the card and open Library -> Games -> iPod Classic: Collection.
3. Turn Wi-Fi on for GET and UPDATE. With Wi-Fi off, games already installed still start.

Games are installed inside this folder, in .ipodgames/games/<game> (games/vortex,
games/challengerdeep, ...), so Q2 Pod's Games list shows iPod Classic: Collection once instead of
every game a second time. Games already at the card's root (.vortex, .zuma, ...) are moved in when
the store starts, with your .ipg and saves. A game that only works from the root stays there.

The games still need what they always needed: copy your own .ipg into each game's folder (Texas
Hold'em needs none). A game's page says whether its .ipg was found, and if not, which folder to copy
it to. (A game's own messages may still name its old root folder: go by the page.) A game whose
repository has no release yet shows no GET button until it has one.

CONTROLS
  Wheel          move the highlight (clockwise goes down)
  Centre         open a game's page; press PLAY, GET, UPDATE or Uninstall on it
  Wheel on a page  PLAY / GET / UPDATE, then down through the words, then Uninstall
  Return         back from a game's page
  Prev / Next    change tab
  Play/Pause     play the highlighted game straight away
  Touch          tap anything; drag a list
  Hold Return    leave (Q2 Pod's own); in a game, this leaves the store too

TABS
  Store      every game, newest release first (New) or most played (What's Hot). Scroll up past
             the banners to reach New / What's Hot with the wheel.
  Installed  the games on your card, A to Z
  Updates    what GitHub has that your card doesn't. Check Now asks GitHub again (scroll up past
             the first row to reach it). The store also asks each time it opens.

Installed games start straight away, even while the store is still checking GitHub.
When a game ends, you are back in the store. UPDATE only shows when GitHub's newest release has a
different program from the one on your card, however the game got there (this store, Q2 Pod's
App Store, or a copy by hand).

Updating keeps your .ipg, saves and logs: only the files in the release are replaced.

UNINSTALLING
Open the game's page and scroll down to the red Uninstall button at the bottom (wheel, or drag the
page), then confirm. The game and its saves are deleted. Your .ipg stays in the game's folder, so
GET brings the game back ready to play.

If you install or update a game from Q2 Pod's own App Store instead, it goes to the card's root
again and shows twice; opening this store moves it back in.

FILES
  q2-ipodgames        the store
  catalog.txt         the games it lists (it fetches a newer one from GitHub when it can)
  catalog-cache.txt   the last catalogue fetched
  cacert.pem          certificates for talking to GitHub
  ipodgames.sav       plays, installed versions, what GitHub said last
  games/              the games
  cache/              icons of games not on the card yet
  ipodgames.log       what the store did, for when something goes wrong

iPod Classic: Collection's code is its own (MIT licence). Its type is Liberation Sans (SIL Open Font
Licence 1.1). It isn't Apple's and isn't connected with Apple or the games' publishers.
