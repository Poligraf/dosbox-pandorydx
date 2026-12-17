DOSBox 0.74-3 for Pandory DX  (https://www.dosbox.com)

TEST BUILD: checked under emulation on a PC, not yet run on a Pandory.

ADDING GAMES
  Copy each game into its own folder:  <card>/pandory/dosbox/games/<name>/
  Then start "dosbox" from the front end and pick the game from the list.
  The first time, pick which program to run; it is remembered.
  To pick again (for example SETUP.EXE, to choose sound): highlight the game and press C.
  For sound in a game's setup choose Sound Blaster (port 220, IRQ 7, DMA 1) or AdLib.
  CD games: put the .iso, or .cue + .bin, in the game's folder; it becomes drive D:.
  A floppy image (.ima, .vfd) becomes drive A: (only the first by name).
  Several CD images: "Next disk / CD" in the menu changes disc.
  If a game needs installing, pick "DOS prompt here" after pressing C on it.
  "DOS prompt" in the game list has the games folder as drive C:.
  Program names must be DOS names (8 characters, a dot, 3) to appear in the list.

BUTTONS IN THE GAME LIST AND MENUS
  Stick: move      A or K: choose      B, L or Select: back      C or M: pick program

BUTTONS IN A GAME ("Keyboard keys", the starting layout)
  Stick  arrow keys        A  Ctrl      B  Alt       C  Space
  D      Enter             E  Esc       F  on-screen keyboard
  Start (1)  Enter
  Select (I or 9), or 1 and 2 together:  MENU
  Player 2: stick = W S A D, K = Shift, L = Z, M = X, N = C, Start (2) = Enter

THE MENU
  Controls: Keyboard keys / DOS joystick / Mouse (change with stick left and right)
    DOS joystick: stick + A, B are joystick 1; player 2's stick + K, L are joystick 2.
                  Also choose "joystick" in the game's own setup.
    Mouse:        stick moves the pointer, A = left button, B = right button.
  Change player 1 / 2 buttons: give any button any key, joystick or mouse action.
  Each game remembers its own settings; each of the three layouts keeps its own changes.
  CPU speed: change this if a game runs too fast or too slow.
  Volume: starts at 10% because the cabinet is usually at full volume.
  Frame skip: on by default (1 = every second picture is skipped; 0 turns it off in the menu).
  Also: CPU core, next disk / CD, back to the game list, Quit DOSBox.

ON-SCREEN KEYBOARD (to answer Y/N, type a name or a DOS command)
  A add a key    B erase    C send and press Enter    D or Start send    Select close
  "Move" puts the keyboard at the other end of the screen.
  For one key such as F1: choose it with A, then press D.

USB KEYBOARD AND MOUSE (optional)
  The mouse works as it is.
  Typing on a keyboard switches the cabinet layout off, so letters arrive as typed.
  (Letters the cabinet also uses, A-F, I, K-P, switch only after some other key,
  such as Enter or Space, has been pressed; or use Scroll Lock.)
  Scroll Lock, or "USB keyboard" in the menu, switches back.
  While typing, hold 1 and 2 together for the menu.

FILES AND SWITCHES (in <card>/pandory/dosbox/)
  pandory.conf         settings for all games; a dosbox.conf in a game's folder is read after it
  games/<name>/pandory.cfg   that game's buttons and speed (delete to reset)
  settings.cfg         volume
  last.cfg, autoexec.tmp     the last game played and how it was started
  dosbox.log           the log of the last session, with a speed line every 5 seconds
  empty file nolog     no log
  empty file vsync     wait for the screen; try it if you see tearing
  empty file smooth    soften the picture (default: hard pixels; 320x200 shows at exactly 2x, with bars)

NOT IN THIS BUILD
  MIDI music, CD audio tracks in MP3/OGG, networking, OpenGL output, screenshots.

Licence: GPL v2 or later (see LICENSE.txt). SDL 1.2 is provided by sdl12-compat
(licenses/sdl12-compat.txt). Built with Linaro GCC 6.3.1 for SDL 2.0.7.
