/*
 *  Pandory DX support for DOSBox: cabinet buttons, game list, menu and
 *  on-screen keyboard.  GPL v2 or later, as DOSBox.
 *
 *  The cabinet's stick and buttons arrive as keyboard keys.  This file turns
 *  them into whatever the game wants (DOS keys, the DOS joystick or the DOS
 *  mouse).  Everything here can be done with the stick and buttons alone; a USB
 *  keyboard and mouse are extras.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <ucontext.h>
#include <unistd.h>
#include <algorithm>
#include <deque>
#include <string>
#include <vector>

#include "dosbox.h"
#include "control.h"
#include "cpu.h"
#include "joystick.h"
#include "keyboard.h"
#include "mapper.h"
#include "mouse.h"
#include "timer.h"
#include "video.h"
#include "pandory.h"
#include "pandory_logic.h"
#include "../ints/int10.h"

SDL_Surface * SDL_SetVideoMode_Wrap(int width, int height, int bpp, Bit32u flags);
void MIXER_SetMaster(float volume);
void swapInNextDisk(bool pressed);

using std::string;
using std::vector;

/* ---------------------------------------------------------------- actions -- */

enum ActType { A_NONE, A_KEY, A_AXIS, A_JOYBTN, A_MOVE, A_MOUSEBTN, A_OSK, A_MENU };
struct Action {
	const char * id;
	const char * label;
	ActType type;
	int a, b, c;		/* key | stick,axis,direction | stick,button | dx,dy | button */
};

#define K(id, label) { #id, label, A_KEY, KBD_##id, 0, 0 }
static const Action actions[] = {
	{ "none", "(nothing)", A_NONE, 0, 0, 0 },
	{ "osk", "On-screen keyboard", A_OSK, 0, 0, 0 },
	{ "menu", "Menu", A_MENU, 0, 0, 0 },
	K(up, "Key: Up"), K(down, "Key: Down"), K(left, "Key: Left"), K(right, "Key: Right"),
	K(leftctrl, "Key: Ctrl"), K(leftalt, "Key: Alt"), K(leftshift, "Key: Shift"),
	K(rightshift, "Key: Right Shift"), K(space, "Key: Space"), K(enter, "Key: Enter"),
	K(esc, "Key: Esc"), K(tab, "Key: Tab"), K(backspace, "Key: Backspace"),
	K(y, "Key: Y"), K(n, "Key: N"),
	K(a, "Key: A"), K(b, "Key: B"), K(c, "Key: C"), K(d, "Key: D"), K(e, "Key: E"),
	K(f, "Key: F"), K(g, "Key: G"), K(h, "Key: H"), K(i, "Key: I"), K(j, "Key: J"),
	K(k, "Key: K"), K(l, "Key: L"), K(m, "Key: M"), K(o, "Key: O"), K(p, "Key: P"),
	K(q, "Key: Q"), K(r, "Key: R"), K(s, "Key: S"), K(t, "Key: T"), K(u, "Key: U"),
	K(v, "Key: V"), K(w, "Key: W"), K(x, "Key: X"), K(z, "Key: Z"),
	K(1, "Key: 1"), K(2, "Key: 2"), K(3, "Key: 3"), K(4, "Key: 4"), K(5, "Key: 5"),
	K(6, "Key: 6"), K(7, "Key: 7"), K(8, "Key: 8"), K(9, "Key: 9"), K(0, "Key: 0"),
	K(f1, "Key: F1"), K(f2, "Key: F2"), K(f3, "Key: F3"), K(f4, "Key: F4"),
	K(f5, "Key: F5"), K(f6, "Key: F6"), K(f7, "Key: F7"), K(f8, "Key: F8"),
	K(f9, "Key: F9"), K(f10, "Key: F10"), K(f11, "Key: F11"), K(f12, "Key: F12"),
	K(insert, "Key: Insert"), K(delete, "Key: Delete"), K(home, "Key: Home"),
	K(end, "Key: End"), K(pageup, "Key: Page Up"), K(pagedown, "Key: Page Down"),
	K(comma, "Key: ,"), K(period, "Key: ."), K(minus, "Key: -"), K(equals, "Key: ="),
	K(slash, "Key: /"),
	K(kp8, "Key: Keypad 8"), K(kp2, "Key: Keypad 2"), K(kp4, "Key: Keypad 4"),
	K(kp6, "Key: Keypad 6"), K(kp7, "Key: Keypad 7"), K(kp9, "Key: Keypad 9"),
	K(kp1, "Key: Keypad 1"), K(kp3, "Key: Keypad 3"), K(kp5, "Key: Keypad 5"),
	K(kp0, "Key: Keypad 0"), K(kpenter, "Key: Keypad Enter"),
	{ "joyup", "Joystick 1: up", A_AXIS, 0, 1, -1 }, { "joydown", "Joystick 1: down", A_AXIS, 0, 1, 1 },
	{ "joyleft", "Joystick 1: left", A_AXIS, 0, 0, -1 }, { "joyright", "Joystick 1: right", A_AXIS, 0, 0, 1 },
	{ "joy1", "Joystick 1: button 1", A_JOYBTN, 0, 0, 0 }, { "joy2", "Joystick 1: button 2", A_JOYBTN, 0, 1, 0 },
	{ "joy2up", "Joystick 2: up", A_AXIS, 1, 1, -1 }, { "joy2down", "Joystick 2: down", A_AXIS, 1, 1, 1 },
	{ "joy2left", "Joystick 2: left", A_AXIS, 1, 0, -1 }, { "joy2right", "Joystick 2: right", A_AXIS, 1, 0, 1 },
	{ "joy3", "Joystick 2: button 1", A_JOYBTN, 1, 0, 0 }, { "joy4", "Joystick 2: button 2", A_JOYBTN, 1, 1, 0 },
	{ "mup", "Mouse: up", A_MOVE, 0, -1, 0 }, { "mdown", "Mouse: down", A_MOVE, 0, 1, 0 },
	{ "mleft", "Mouse: left", A_MOVE, -1, 0, 0 }, { "mright", "Mouse: right", A_MOVE, 1, 0, 0 },
	{ "ml", "Mouse: left button", A_MOUSEBTN, 0, 0, 0 }, { "mr", "Mouse: right button", A_MOUSEBTN, 1, 0, 0 },
	{ "mm", "Mouse: middle button", A_MOUSEBTN, 2, 0, 0 },
};
#undef K
static const int NACTIONS = sizeof(actions) / sizeof(actions[0]);

static int action_by_id(const string & id) {
	for (int i = 0; i < NACTIONS; i++) if (id == actions[i].id) return i;
	return 0;
}

/* ------------------------------------------------------------------ slots -- */

enum { S_UP, S_DOWN, S_LEFT, S_RIGHT, S_A, S_B, S_C, S_D, S_E, S_F, S_START, PER_PLAYER };
static const int NSLOTS = PER_PLAYER * 2;
static const char * const slot_id[PER_PLAYER] =
	{ "up", "down", "left", "right", "a", "b", "c", "d", "e", "f", "start" };
static const char * const slot_label[2][PER_PLAYER] = {
	{ "Stick up", "Stick down", "Stick left", "Stick right", "A", "B", "C", "D", "E", "F", "Start (1)" },
	{ "Stick up", "Stick down", "Stick left", "Stick right", "K", "L", "M", "N", "O", "P", "Start (2)" },
};
static const SDLKey slot_key[NSLOTS] = {
	SDLK_UP, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT, SDLK_a, SDLK_b, SDLK_c, SDLK_d, SDLK_e, SDLK_f, SDLK_1,
	SDLK_PAGEUP, SDLK_PAGEDOWN, SDLK_HOME, SDLK_END, SDLK_k, SDLK_l, SDLK_m, SDLK_n, SDLK_o, SDLK_p, SDLK_2,
};

struct Preset { const char * id, * label; const char * map[NSLOTS]; };
static const Preset presets[] = {
	{ "keys", "Keyboard keys",
	  { "up", "down", "left", "right", "leftctrl", "leftalt", "space", "enter", "esc", "osk", "enter",
	    "w", "s", "a", "d", "leftshift", "z", "x", "c", "none", "none", "enter" } },
	{ "joystick", "DOS joystick",
	  { "joyup", "joydown", "joyleft", "joyright", "joy1", "joy2", "space", "enter", "esc", "osk", "enter",
	    "joy2up", "joy2down", "joy2left", "joy2right", "joy3", "joy4", "none", "none", "none", "none", "enter" } },
	{ "mouse", "Mouse",
	  { "mup", "mdown", "mleft", "mright", "ml", "mr", "space", "enter", "esc", "osk", "enter",
	    "mup", "mdown", "mleft", "mright", "ml", "mr", "none", "none", "none", "none", "enter" } },
};
enum { NPRESETS = 3 };

/* --------------------------------------------------------------- settings -- */

struct Profile {
	int maps[NPRESETS][NSLOTS];	/* each preset keeps its own changes */
	int * map() { return maps[preset]; }
	const int * map() const { return maps[preset]; }
	int preset;
	string cycles, core, frameskip, run;	/* empty: leave DOSBox's own setting */
};

static void default_maps(Profile & p) {
	p.preset = 0;
	for (int n = 0; n < NPRESETS; n++)
		for (int i = 0; i < NSLOTS; i++) p.maps[n][i] = action_by_id(presets[n].map[i]);
}

static string slot_name(int s) {
	return (s >= PER_PLAYER ? "p2." : "") + string(slot_id[s % PER_PLAYER]);
}

static string dir_base;		/* the dosbox folder on the card */
static string profile_path;
static Profile prof;
static int volume = 10;		/* percent: the cabinet's mixer is usually at its maximum */

static bool read_pairs(const string & path, vector<std::pair<string, string> > & out) {
	FILE * f = fopen(path.c_str(), "r");
	if (!f) return false;
	char line[1024];
	while (fgets(line, sizeof(line), f)) {
		line[strcspn(line, "\r\n")] = 0;
		char * eq = strchr(line, '=');
		if (line[0] == '#' || !eq) continue;
		*eq = 0;
		out.push_back(std::make_pair(string(line), string(eq + 1)));
	}
	fclose(f);
	return true;
}

static Profile load_profile(const string & path) {
	Profile p;
	default_maps(p);
	vector<std::pair<string, string> > kv;
	read_pairs(path, kv);
	for (size_t i = 0; i < kv.size(); i++) {
		const string & k = kv[i].first, & v = kv[i].second;
		if (k == "cycles") p.cycles = v;
		else if (k == "core") p.core = v;
		else if (k == "frameskip") p.frameskip = v;
		else if (k == "run") p.run = v;
		for (int n = 0; n < NPRESETS; n++) {
			if (k == "preset" && v == presets[n].id) p.preset = n;
			for (int s = 0; s < NSLOTS; s++)		/* e.g. keys.a=space */
				if (k == string(presets[n].id) + "." + slot_name(s)) p.maps[n][s] = action_by_id(v);
		}
	}
	return p;
}

static void save_profile(const string & path, const Profile & p) {
	if (path.empty()) return;
	string tmp = path + ".new";
	FILE * f = fopen(tmp.c_str(), "w");
	if (!f) { fprintf(stderr, "pandory: cannot write %s: %s\n", tmp.c_str(), strerror(errno)); return; }
	fprintf(f, "preset=%s\n", presets[p.preset].id);
	for (int n = 0; n < NPRESETS; n++)
		for (int s = 0; s < NSLOTS; s++)
			if (p.maps[n][s] != action_by_id(presets[n].map[s]))
				fprintf(f, "%s.%s=%s\n", presets[n].id, slot_name(s).c_str(), actions[p.maps[n][s]].id);
	if (!p.cycles.empty()) fprintf(f, "cycles=%s\n", p.cycles.c_str());
	if (!p.core.empty()) fprintf(f, "core=%s\n", p.core.c_str());
	if (!p.frameskip.empty()) fprintf(f, "frameskip=%s\n", p.frameskip.c_str());
	if (!p.run.empty()) fprintf(f, "run=%s\n", p.run.c_str());
	fclose(f);
	rename(tmp.c_str(), path.c_str());
}

static void load_volume(void) {
	vector<std::pair<string, string> > kv;
	read_pairs(dir_base + "/settings.cfg", kv);
	for (size_t i = 0; i < kv.size(); i++)
		if (kv[i].first == "volume") volume = std::max(0, std::min(100, atoi(kv[i].second.c_str())));
}

static void save_volume(void) {
	if (dir_base.empty()) return;
	FILE * f = fopen((dir_base + "/settings.cfg").c_str(), "w");
	if (!f) return;
	fprintf(f, "volume=%d\n", volume);
	fclose(f);
}

/* ------------------------------------------------------- drawing and input -- */

static SDL_Surface * ui;		/* 640x480x32 while a list or menu is up */

static Uint32 rgb(int r, int g, int b) { return SDL_MapRGB(ui->format, r, g, b); }

static void box(int x, int y, int w, int h, Uint32 colour) {
	SDL_Rect r;
	r.x = x; r.y = y; r.w = w; r.h = h;
	SDL_FillRect(ui, &r, colour);
}

/* 8x16 VGA font, drawn at twice the size when scale is 2 */
static void text(int x, int y, const string & s, Uint32 colour, int scale = 2) {
	for (size_t i = 0; i < s.size(); i++, x += 8 * scale) {
		if (x < 0 || x + 8 * scale > ui->w || y < 0 || y + 16 * scale > ui->h) continue;
		const Bit8u * glyph = &int10_font_16[(unsigned char)s[i] * 16];
		for (int gy = 0; gy < 16; gy++)
			for (int gx = 0; gx < 8; gx++)
				if (glyph[gy] & (0x80 >> gx))
					for (int sy = 0; sy < scale; sy++) {
						Uint32 * p = (Uint32 *)((Uint8 *)ui->pixels + (y + gy * scale + sy) * ui->pitch) + x + gx * scale;
						for (int sx = 0; sx < scale; sx++) p[sx] = colour;
					}
	}
}

static bool ui_open(void) {
	ui = SDL_SetVideoMode_Wrap(640, 480, 32, SDL_SWSURFACE | SDL_FULLSCREEN);
	if (!ui) { fprintf(stderr, "pandory: cannot set the menu's video mode: %s\n", SDL_GetError()); return false; }
	SDL_EnableKeyRepeat(350, 90);
	SDL_ShowCursor(SDL_DISABLE);
	return true;
}

static void ui_close(void) {
	SDL_EnableKeyRepeat(0, 0);
	ui = NULL;
}

enum Nav { N_NONE, N_UP, N_DOWN, N_LEFT, N_RIGHT, N_OK, N_BACK, N_X, N_Y, N_START, N_SELECT, N_QUIT };

static Nav nav_of(SDLKey k) {
	switch (k) {
	case SDLK_UP: case SDLK_PAGEUP: return N_UP;
	case SDLK_DOWN: case SDLK_PAGEDOWN: return N_DOWN;
	case SDLK_LEFT: case SDLK_HOME: return N_LEFT;
	case SDLK_RIGHT: case SDLK_END: return N_RIGHT;
	case SDLK_a: case SDLK_k: case SDLK_RETURN: case SDLK_KP_ENTER: return N_OK;
	case SDLK_b: case SDLK_l: case SDLK_ESCAPE: case SDLK_BACKSPACE: return N_BACK;
	case SDLK_i: case SDLK_9: return N_SELECT;
	case SDLK_c: case SDLK_m: return N_X;
	case SDLK_d: case SDLK_n: return N_Y;
	case SDLK_1: case SDLK_2: return N_START;
	default: return N_NONE;
	}
}

static Nav ui_wait(void) {
	SDL_Event e;
	for (;;) {
		while (SDL_PollEvent(&e)) {
			if (e.type == SDL_QUIT) return N_QUIT;
			if (e.type == SDL_KEYDOWN) {
				Nav n = nav_of(e.key.keysym.sym);
				if (n != N_NONE) return n;
			}
		}
		SDL_Delay(10);
	}
}

/* a list with a title; returns the item, or -1 for back.  *extra is set when
 * C or M was used on an item.  left/right call change(item, +-1). */
typedef void (*Changer)(int item, int dir, void * ctx);
typedef void (*Builder)(vector<string> & items, void * ctx);

static int ui_list(const string & title, Builder build, void * ctx, int start, const string & hint,
                   Changer change = NULL, bool * extra = NULL) {
	int sel = start, top = 0;
	for (;;) {
		vector<string> items;
		build(items, ctx);
		const int n = (int)items.size(), rows = 13;
		if (n == 0) return -1;
		if (sel >= n) sel = n - 1;
		if (sel < 0) sel = 0;
		if (sel < top) top = sel;
		if (sel >= top + rows) top = sel - rows + 1;
		box(0, 0, 640, 480, rgb(10, 12, 40));
		box(0, 0, 640, 48, rgb(40, 50, 140));
		text(16, 8, title.substr(0, 38), rgb(255, 255, 255));
		for (int i = top; i < n && i < top + rows; i++) {
			int y = 56 + (i - top) * 30;
			if (i == sel) box(8, y - 1, 624, 31, rgb(200, 170, 40));
			text(24, y, items[i].substr(0, 37), i == sel ? rgb(0, 0, 0) : rgb(220, 220, 220));
		}
		if (top > 0) text(616, 60, "\x18", rgb(255, 255, 255), 1);
		if (top + rows < n) text(616, 430, "\x19", rgb(255, 255, 255), 1);
		text(16, 450, hint.substr(0, 76), rgb(150, 160, 220), 1);
		SDL_Flip(ui);
		switch (ui_wait()) {
		case N_UP: sel = (sel + n - 1) % n; break;
		case N_DOWN: sel = (sel + 1) % n; break;
		case N_LEFT: if (change) change(sel, -1, ctx); else sel -= rows; break;
		case N_RIGHT: if (change) change(sel, 1, ctx); else sel += rows; break;
		case N_OK: case N_START: if (extra) *extra = false; return sel;
		case N_X: if (extra) { *extra = true; return sel; } break;
		case N_BACK: case N_SELECT: return -1;
		case N_QUIT: return -2;
		default: break;
		}
	}
}

static void build_strings(vector<string> & items, void * ctx) { items = *(vector<string> *)ctx; }

/* ----------------------------------------------------------- the game list -- */

static vector<string> saved_args;
static bool back_to_list = false;	/* start the list again when DOSBox ends */

static string lower(string s) {
	for (size_t i = 0; i < s.size(); i++) s[i] = (char)tolower((unsigned char)s[i]);
	return s;
}

static bool has_ext(const string & name, const char * ext) {
	string n = lower(name);
	size_t l = strlen(ext);
	return n.size() > l && n.compare(n.size() - l, l, ext) == 0;
}

static void scan(const string & dir, vector<string> & dirs, vector<string> & files) {
	DIR * d = opendir(dir.c_str());
	if (!d) return;
	struct dirent * e;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.' || strchr(e->d_name, '"')) continue;
		struct stat st;
		if (stat((dir + "/" + e->d_name).c_str(), &st)) continue;
		if (S_ISDIR(st.st_mode)) dirs.push_back(e->d_name);
		else files.push_back(e->d_name);
	}
	closedir(d);
	std::sort(dirs.begin(), dirs.end());
	std::sort(files.begin(), files.end());
}

/* programs in the game folder and one level below, as DOS paths */
static vector<string> programs_of(const string & dir) {
	vector<string> out, dirs, files;
	scan(dir, dirs, files);
	for (int level = 0; level < 2; level++) {
		if (level == 0) {
			for (size_t i = 0; i < files.size(); i++)
				if (pandory::IsDosName(files[i].c_str()) &&
				    (has_ext(files[i], ".exe") || has_ext(files[i], ".com") || has_ext(files[i], ".bat")))
					out.push_back(files[i]);
		} else {
			for (size_t j = 0; j < dirs.size(); j++) {
				if (!pandory::IsDosName(dirs[j].c_str())) continue;
				vector<string> d2, f2;
				scan(dir + "/" + dirs[j], d2, f2);
				for (size_t i = 0; i < f2.size(); i++)
					if (pandory::IsDosName(f2[i].c_str()) &&
					    (has_ext(f2[i], ".exe") || has_ext(f2[i], ".com") || has_ext(f2[i], ".bat")))
						out.push_back(dirs[j] + "\\" + f2[i]);
			}
		}
	}
	return out;
}

static bool file_has(const string & path, const char * needle) {
	FILE * f = fopen(path.c_str(), "r");
	if (!f) return false;
	char line[1024];
	bool found = false;
	while (!found && fgets(line, sizeof(line), f)) found = lower(line).find(needle) != string::npos;
	fclose(f);
	return found;
}

static bool file_exists(const string & path) {
	struct stat st;
	return stat(path.c_str(), &st) == 0;
}

/* the profile's "run" entry is a DOS path; find the file whatever its case */
static bool program_exists(const string & gamedir, const string & run) {
	vector<string> all = programs_of(gamedir);
	for (size_t i = 0; i < all.size(); i++) if (lower(all[i]) == lower(run)) return true;
	return false;
}

static void add_arg(const string & a) { saved_args.push_back(a); }

/* write the lines that mount the game and add the arguments that start it */
static bool prepare_game(const string & gamedir, const string & run, bool own_autoexec) {
	const string tmp = dir_base + "/autoexec.tmp";
	FILE * f = fopen(tmp.c_str(), "w");
	if (!f) { fprintf(stderr, "pandory: cannot write %s\n", tmp.c_str()); return false; }
	fprintf(f, "[autoexec]\n@echo off\nmount c \"%s\"\n", gamedir.c_str());
	vector<string> dirs, files;
	scan(gamedir, dirs, files);
	string cds, floppy;
	for (size_t i = 0; i < files.size(); i++) {
		if (has_ext(files[i], ".cue") || has_ext(files[i], ".iso")) cds += " \"" + gamedir + "/" + files[i] + "\"";
		if (floppy.empty() && (has_ext(files[i], ".ima") || has_ext(files[i], ".vfd"))) floppy = files[i];
	}
	if (!cds.empty()) fprintf(f, "imgmount d%s -t iso\n", cds.c_str());
	/* DOSBox mounts one floppy image this way (several are only allowed for CDs): the first by name */
	if (!floppy.empty()) fprintf(f, "imgmount a \"%s/%s\" -t floppy\n", gamedir.c_str(), floppy.c_str());
	fprintf(f, "c:\n");
	size_t slash = run.rfind('\\');
	if (slash != string::npos) fprintf(f, "cd %s\n", run.substr(0, slash).c_str());
	fprintf(f, "cls\n");
	fclose(f);

	add_arg("-conf"); add_arg(tmp);
	if (file_exists(gamedir + "/dosbox.conf")) { add_arg("-conf"); add_arg(gamedir + "/dosbox.conf"); }
	if (!run.empty() && !own_autoexec) {
		string name = slash == string::npos ? run : run.substr(slash + 1);
		add_arg("-c"); add_arg((has_ext(name, ".bat") ? "call " : "") + name);
		/* leave anything the program printed on screen until a button is pressed */
		add_arg("-c"); add_arg("@echo Press Start to go back to the game list.");
		add_arg("-c"); add_arg("@pause");
		add_arg("-c"); add_arg("exit");
	}
	return true;
}

/* returns false when the user quits */
static bool game_list(void) {
	const string games = dir_base + "/games";
	string last;
	{
		vector<std::pair<string, string> > kv;
		read_pairs(dir_base + "/last.cfg", kv);
		for (size_t i = 0; i < kv.size(); i++) if (kv[i].first == "game") last = kv[i].second;
	}
	int sel = 0;
	for (;;) {
		vector<string> dirs, files, items;
		scan(games, dirs, files);
		items = dirs;
		items.push_back("[ DOS prompt ]");
		items.push_back("[ Quit ]");
		for (size_t i = 0; i < dirs.size(); i++) if (dirs[i] == last) sel = (int)i;
		bool choose = false;
		string title = dirs.empty() ? "No games: put folders in games/" : "Choose a game";
		int i = ui_list(title, build_strings, &items, sel, "A or Start: play    C: pick which program to run", NULL, &choose);
		last.clear();
		if (i == -2 || i == (int)items.size() - 1) return false;
		if (i < 0) continue;
		sel = i;
		if (i == (int)dirs.size()) {			/* DOS prompt: games are drive C */
			profile_path = dir_base + "/prompt.cfg";
			prof = load_profile(profile_path);
			return prepare_game(games, "", false);
		}
		const string gamedir = games + "/" + dirs[i];
		FILE * f = fopen((dir_base + "/last.cfg").c_str(), "w");
		if (f) { fprintf(f, "game=%s\n", dirs[i].c_str()); fclose(f); }
		profile_path = gamedir + "/pandory.cfg";
		prof = load_profile(profile_path);
		bool own = file_has(gamedir + "/dosbox.conf", "[autoexec]");
		if (!choose) {
			if (!prof.run.empty() && program_exists(gamedir, prof.run)) return prepare_game(gamedir, prof.run, false);
			if (own) return prepare_game(gamedir, "", true);
		}
		vector<string> progs = programs_of(gamedir);
		if (!choose && progs.size() == 1) return prepare_game(gamedir, progs[0], false);
		progs.push_back("[ DOS prompt here ]");
		int p = ui_list(dirs[i], build_strings, &progs, 0, "A: run it (remembered)    B: back");
		if (p < 0) continue;
		if (p == (int)progs.size() - 1) return prepare_game(gamedir, "", false);
		prof.run = progs[p];
		save_profile(profile_path, prof);
		return prepare_game(gamedir, prof.run, false);
	}
}

/* ------------------------------------------------------------ crash report -- */

static void crash_note(int sig, siginfo_t * info, void * context) {
	char msg[200];
#if defined(__arm__)
	const mcontext_t & m = ((ucontext_t *)context)->uc_mcontext;
	int n = snprintf(msg, sizeof(msg), "pandory: crashed with signal %d, address %p, pc %08lx lr %08lx sp %08lx\n",
	                 sig, info->si_addr, m.arm_pc, m.arm_lr, m.arm_sp);
#else
	int n = snprintf(msg, sizeof(msg), "pandory: crashed with signal %d, address %p\n", sig, info->si_addr);
#endif
	if (write(2, msg, n) < 0) {}
	int fd = open("/proc/self/maps", O_RDONLY);
	if (fd >= 0) {
		char buf[1024];
		ssize_t got;
		while ((got = read(fd, buf, sizeof(buf))) > 0) if (write(2, buf, got) < 0) break;
		close(fd);
	}
	/* SA_RESETHAND: returning runs into the fault again and ends the program */
	if (sig == SIGABRT) raise(sig);
}

static void install_crash_note(void) {
	static char stack[65536];
	stack_t st;
	memset(&st, 0, sizeof(st));
	st.ss_sp = stack;
	st.ss_size = sizeof(stack);
	sigaltstack(&st, NULL);
	struct sigaction sa;
	memset(&sa, 0, sizeof(sa));
	sa.sa_sigaction = crash_note;
	sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
	const int sigs[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };
	for (size_t i = 0; i < sizeof(sigs) / sizeof(sigs[0]); i++) sigaction(sigs[i], &sa, NULL);
}

void PANDORY_Launch(int * argc, char *** argv) {
	setvbuf(stdout, NULL, _IOLBF, 0);
	install_crash_note();
	const char * dir = getenv("PANDORY_DIR");
	if (!dir || !*dir) { default_maps(prof); return; }
	dir_base = dir;
	load_volume();
	for (int i = 0; i < *argc; i++) saved_args.push_back((*argv)[i]);
	if (*argc > 1) {		/* started with its own arguments: no list */
		profile_path = dir_base + "/prompt.cfg";
		prof = load_profile(profile_path);
		return;
	}
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_NOPARACHUTE) < 0) {
		fprintf(stderr, "pandory: SDL_Init failed: %s\n", SDL_GetError());
		return;
	}
	if (!ui_open()) return;
	add_arg("-conf"); add_arg(dir_base + "/pandory.conf");
	bool go = game_list();
	box(0, 0, 640, 480, 0);
	SDL_Flip(ui);
	ui_close();
	if (!go) { SDL_Quit(); exit(0); }
	back_to_list = true;
	static vector<char *> av;
	for (size_t i = 0; i < saved_args.size(); i++) {
		av.push_back(const_cast<char *>(saved_args[i].c_str()));
		fprintf(stderr, "pandory: argument %s\n", saved_args[i].c_str());
	}
	av.push_back(NULL);
	*argc = (int)saved_args.size();
	*argv = &av[0];
}

/* 42 asks the launcher to run DOSBox again, which shows the game list.  (A
 * fresh process from the launcher: nothing of the old one keeps the display.) */
int PANDORY_Finish(void) {
	return back_to_list ? 42 : 0;
}

/* ------------------------------------------------------- sending to the game -- */

static int held_count[NACTIONS];
static bool slot_down[NSLOTS];		/* what the game currently gets from each slot */
static int slot_action[NSLOTS];
static bool usb_mode = false;
static bool want_menu = false, want_osk = false;

static void axis_update(int stick, int axis) {
	int v = 0;
	for (int i = 0; i < NACTIONS; i++)
		if (actions[i].type == A_AXIS && actions[i].a == stick && actions[i].b == axis && held_count[i]) v += actions[i].c;
	if (axis == 0) JOYSTICK_Move_X(stick, (float)v);
	else JOYSTICK_Move_Y(stick, (float)v);
}

static void send_action(int n, bool down) {
	const Action & a = actions[n];
	if (down) { if (held_count[n]++) return; }
	else { if (!held_count[n] || --held_count[n]) return; }
	switch (a.type) {
	case A_KEY: KEYBOARD_AddKey((KBD_KEYS)a.a, down); break;
	case A_AXIS: axis_update(a.a, a.b); break;
	case A_JOYBTN: JOYSTICK_Button(a.a, a.b, down); break;
	case A_MOUSEBTN: if (down) Mouse_ButtonPressed(a.a); else Mouse_ButtonReleased(a.a); break;
	case A_OSK: if (down) want_osk = true; break;
	case A_MENU: if (down) want_menu = true; break;
	default: break;
	}
}

static void slot_set(int slot, bool down) {
	if (slot_down[slot] == down) return;
	slot_down[slot] = down;
	if (down) slot_action[slot] = prof.map()[slot];
	send_action(slot_action[slot], down);
}

static void release_all(void) {
	for (int s = 0; s < NSLOTS; s++) slot_set(s, false);
}

static void joystick_setup(void) {
	bool use[2] = { false, false };
	for (int s = 0; s < NSLOTS; s++) {
		const Action & a = actions[prof.map()[s]];
		if ((a.type == A_AXIS || a.type == A_JOYBTN) && (s < PER_PLAYER || prof.preset == 1)) use[a.a] = true;
	}
	JOYSTICK_Enable(0, use[0]);
	JOYSTICK_Enable(1, use[1]);
}

/* the mapper writes the emulated joystick from real sticks; ours goes on top */
void PANDORY_ApplyJoystick(void) {
	for (int i = 0; i < NACTIONS; i++) {
		if (!held_count[i]) continue;
		if (actions[i].type == A_AXIS) axis_update(actions[i].a, actions[i].b);
		else if (actions[i].type == A_JOYBTN) JOYSTICK_Button(actions[i].a, actions[i].b, true);
	}
}

/* typed text waiting to be sent: one change every 30 ms of emulated time */
static std::deque<std::pair<int, bool> > typing;
static pandory::StartFilter start_filter[2];
static bool start_physical[2];
static unsigned chord_since = 0;
static bool chord_armed = false;
static int mouse_ms = 0;

/* profile line: emulated milliseconds and pictures against the clock */
static bool profiling = false;
static unsigned prof_ticks = 0, prof_pictures = 0, prof_since = 0;
static double prof_present = 0, present_start = 0, prof_mix = 0, mix_start = 0;
static void profile_restart(void) { prof_ticks = prof_pictures = 0; prof_present = prof_mix = 0; prof_since = 0; }

static double now_ms(void) {
	struct timeval tv;
	gettimeofday(&tv, NULL);
	return tv.tv_sec * 1000.0 + tv.tv_usec / 1000.0;
}

void PANDORY_MixBegin(void) { if (profiling) mix_start = now_ms(); }
void PANDORY_MixEnd(void) { if (profiling) prof_mix += now_ms() - mix_start; }
void PANDORY_PresentBegin(void) { if (profiling) present_start = now_ms(); }
void PANDORY_PresentEnd(void) {
	if (!profiling) return;
	prof_present += now_ms() - present_start;
	prof_pictures++;
}

static void tick(void) {
	const unsigned now = SDL_GetTicks();
	for (int p = 0; p < 2; p++) slot_set(p * PER_PLAYER + S_START, start_filter[p].Step(now));
	if (chord_armed && now - chord_since >= 600) { chord_armed = false; want_menu = true; }

	static int type_wait = 0;
	if (type_wait) type_wait--;
	else if (!typing.empty()) {
		KEYBOARD_AddKey((KBD_KEYS)typing.front().first, typing.front().second);
		typing.pop_front();
		type_wait = 30;
	}

	int dx = 0, dy = 0;
	for (int i = 0; i < NACTIONS; i++)
		if (actions[i].type == A_MOVE && held_count[i]) { dx += actions[i].a; dy += actions[i].b; }
	if (dx || dy) {
		mouse_ms++;
		if (mouse_ms % 10 == 1) {		/* slow at first, for aiming, then faster */
			float speed = 1.5f + (mouse_ms > 600 ? 600 : mouse_ms) / 100.0f;
			Mouse_CursorMoved(dx * speed, dy * speed, 0, 0, true);
		}
	} else mouse_ms = 0;

	if (profiling) {
		prof_ticks++;
		if (!prof_since) prof_since = now;
		if (now - prof_since >= 5000) {
			double s = (now - prof_since) / 1000.0;
			fprintf(stderr, "profile: speed %.0f%% | %.1f pictures/s | present %.1f ms (%.0f%% of time) | sound %.0f%% of time | cycles %d%s\n",
			        prof_ticks / s / 10.0, prof_pictures / s, prof_pictures ? prof_present / prof_pictures : 0.0,
			        prof_present / (s * 10.0), prof_mix / (s * 10.0),
			        (int)CPU_CycleMax, CPU_CycleAutoAdjust ? " (max)" : "");
			prof_ticks = prof_pictures = 0;
			prof_present = prof_mix = 0;
			prof_since = now;
		}
	}
}

/* --------------------------------------------------------------- settings -- */

static void apply_section(const char * section, const string & line) {
	Section * s = control->GetSection(section);
	if (!s) return;
	s->ExecuteDestroy(false);
	s->HandleInputline(line);
	s->ExecuteInit(false);
}

#ifdef PANDORY_PGO_TRAIN
/* Only in the instrumented build that makes the profile for a PGO build: SIGTERM ends the run in the normal way, so the
 * profile data is written. */
static void pgo_term(int) { exit(0); }
#endif

void PANDORY_Start(void) {
#ifdef PANDORY_PGO_TRAIN
	signal(SIGTERM, pgo_term);
#endif
	if (!prof.cycles.empty()) apply_section("cpu", "cycles=" + prof.cycles);
	if (!prof.core.empty()) apply_section("cpu", "core=" + prof.core);
	if (!prof.frameskip.empty()) apply_section("render", "frameskip=" + prof.frameskip);
	MIXER_SetMaster(volume / 100.0f);
	joystick_setup();
	const char * p = getenv("PANDORY_PROFILE");
	profiling = p && *p == '1';
	fprintf(stderr, "pandory: controls %s, volume %d%%, profile %s, joysticks %d\n", presets[prof.preset].label, volume,
	        profiling ? "on" : "off (set PANDORY_PROFILE=1)", SDL_NumJoysticks());
	TIMER_AddTickHandler(tick);
}

/* ------------------------------------------------------------------ events -- */

static bool swallow[SDLK_LAST];		/* keys still down from a menu */

static bool is_typing_key(SDLKey k) {	/* keys the cabinet cannot send: a real keyboard */
	if (k >= SDLK_a && k <= SDLK_z) return !((k >= SDLK_a && k <= SDLK_f) || k == SDLK_i || (k >= SDLK_k && k <= SDLK_p));
	if (k >= SDLK_0 && k <= SDLK_8) return k != SDLK_1 && k != SDLK_2;
	return k == SDLK_SPACE || k == SDLK_RETURN || k == SDLK_BACKSPACE || k == SDLK_LSHIFT || k == SDLK_RSHIFT;
}

bool PANDORY_Event(SDL_Event * e) {
	if (e->type != SDL_KEYDOWN && e->type != SDL_KEYUP) return false;
	const SDLKey k = e->key.keysym.sym;
	const bool down = e->type == SDL_KEYDOWN;
	if ((int)k < SDLK_LAST && swallow[k]) {
		if (!down) swallow[k] = false;
		return true;
	}
	static int logged = 0;
	if (down && logged < 24) {
		logged++;
		fprintf(stderr, "key: scancode %d, sym %d (%s)\n", e->key.keysym.scancode, (int)k, SDL_GetKeyName(k));
	}
	const int player = k == SDLK_1 ? 0 : k == SDLK_2 ? 1 : -1;
	if (player >= 0) start_physical[player] = down;

	if (k == SDLK_SCROLLOCK) {
		if (down) { usb_mode = !usb_mode; release_all(); fprintf(stderr, "pandory: USB keyboard typing %s\n", usb_mode ? "on" : "off"); }
		return true;
	}
	if (!usb_mode && down && is_typing_key(k)) {
		usb_mode = true;
		release_all();
		fprintf(stderr, "pandory: a USB keyboard is typing; cabinet mapping off (Scroll Lock or the menu turns it on)\n");
	}
	if (usb_mode) {
		/* everything goes to DOS as typed; holding 1 and 2 still opens the menu */
		chord_armed = start_physical[0] && start_physical[1];
		if (chord_armed) chord_since = SDL_GetTicks();
		return false;
	}
	if (k == SDLK_i || k == SDLK_9) {		/* Select */
		if (down) want_menu = true;
		return true;
	}
	if (player >= 0) {
		if (!down) { start_filter[player].Up(); return true; }
		start_filter[player].Down(SDL_GetTicks());
		if (start_physical[1 - player]) {	/* 1+2: the menu */
			start_filter[0].Cancel();
			start_filter[1].Cancel();
			want_menu = true;
		}
		return true;
	}
	for (int s = 0; s < NSLOTS; s++)
		if (slot_key[s] == k) { slot_set(s, down); return true; }
	return false;		/* any other key of a USB keyboard */
}

/* ------------------------------------------------------ the on-screen keys -- */

struct OskKey { const char * label; int key; };
static const int OSK_MOVE = -1;	/* puts the keys at the other end of the screen */
static const OskKey osk_rows[][13] = {
	{ {"Esc",KBD_esc},{"F1",KBD_f1},{"F2",KBD_f2},{"F3",KBD_f3},{"F4",KBD_f4},{"F5",KBD_f5},{"F6",KBD_f6},{"F7",KBD_f7},{"F8",KBD_f8},{"F9",KBD_f9},{"F10",KBD_f10} },
	{ {"1",KBD_1},{"2",KBD_2},{"3",KBD_3},{"4",KBD_4},{"5",KBD_5},{"6",KBD_6},{"7",KBD_7},{"8",KBD_8},{"9",KBD_9},{"0",KBD_0},{"-",KBD_minus},{"=",KBD_equals} },
	{ {"Q",KBD_q},{"W",KBD_w},{"E",KBD_e},{"R",KBD_r},{"T",KBD_t},{"Y",KBD_y},{"U",KBD_u},{"I",KBD_i},{"O",KBD_o},{"P",KBD_p},{"\\",KBD_backslash} },
	{ {"A",KBD_a},{"S",KBD_s},{"D",KBD_d},{"F",KBD_f},{"G",KBD_g},{"H",KBD_h},{"J",KBD_j},{"K",KBD_k},{"L",KBD_l},{";",KBD_semicolon},{"'",KBD_quote} },
	{ {"Z",KBD_z},{"X",KBD_x},{"C",KBD_c},{"V",KBD_v},{"B",KBD_b},{"N",KBD_n},{"M",KBD_m},{",",KBD_comma},{".",KBD_period},{"/",KBD_slash} },
	{ {"Shift",KBD_leftshift},{"Space",KBD_space},{"Bksp",KBD_backspace},{"Tab",KBD_tab},{"Enter",KBD_enter},{"Up",KBD_up},{"Down",KBD_down},{"Left",KBD_left},{"Right",KBD_right},{"Move",OSK_MOVE} },
};
static const int OSK_ROWS = 6;

static void type_key(int key, bool shift) {
	if (shift) typing.push_back(std::make_pair((int)KBD_leftshift, true));
	typing.push_back(std::make_pair(key, true));
	typing.push_back(std::make_pair(key, false));
	if (shift) typing.push_back(std::make_pair((int)KBD_leftshift, false));
}

/* back: the game's picture, to be shown behind the keys */
static void run_osk(SDL_Surface * back) {
	static int row = 2, col = 5;
	static bool at_top = false;
	vector<std::pair<int, bool> > word;	/* key, shifted */
	vector<string> shown;
	bool shift = false;
	for (;;) {
		int len[OSK_ROWS];
		for (int r = 0; r < OSK_ROWS; r++) { len[r] = 0; while (len[r] < 13 && osk_rows[r][len[r]].label) len[r]++; }
		row = (row + OSK_ROWS) % OSK_ROWS;
		col = (col + len[row]) % len[row];
		box(0, 0, 640, 480, 0);
		if (back) {
			SDL_Rect dst; dst.x = 0; dst.y = 0;
			SDL_BlitSurface(back, NULL, ui, &dst);
		}
		const int base = at_top ? 0 : 232;
		box(0, base, 640, 248, rgb(20, 24, 60));
		for (int r = 0; r < OSK_ROWS; r++) {
			int w = 640 / len[r];
			for (int c = 0; c < len[r]; c++) {
				bool on = r == row && c == col;
				bool lit = shift && osk_rows[r][c].key == KBD_leftshift;
				box(c * w + 2, base + 30 + r * 31, w - 4, 29, on ? rgb(200, 170, 40) : lit ? rgb(60, 130, 60) : rgb(50, 60, 120));
				int scale = (int)strlen(osk_rows[r][c].label) * 16 <= w - 6 ? 2 : 1;
				text(c * w + (w - (int)strlen(osk_rows[r][c].label) * 8 * scale) / 2, base + 30 + r * 31 + (scale == 2 ? 0 : 7),
				     osk_rows[r][c].label, on ? rgb(0, 0, 0) : rgb(255, 255, 255), scale);
			}
		}
		string line;
		for (size_t i = 0; i < shown.size(); i++) line += shown[i];
		if (line.size() > 36) line = line.substr(line.size() - 36);
		text(8, base, "> " + line + "_", rgb(255, 255, 255));
		text(8, base + 223, "A add   B erase   C send+Enter   D or Start send   Select close", rgb(150, 160, 220), 1);
		SDL_Flip(ui);
		const Nav last_nav = ui_wait();
		switch (last_nav) {
		case N_UP: row--; col = col * len[(row + OSK_ROWS) % OSK_ROWS] / len[(row + 1) % OSK_ROWS]; break;
		case N_DOWN: row++; col = col * len[row % OSK_ROWS] / len[(row - 1) % OSK_ROWS]; break;
		case N_LEFT: col--; break;
		case N_RIGHT: col++; break;
		case N_OK: {
			const OskKey & key = osk_rows[row][col];
			if (key.key == OSK_MOVE) { at_top = !at_top; break; }
			if (key.key == KBD_leftshift) { shift = !shift; break; }
			word.push_back(std::make_pair(key.key, shift));
			string label = key.label;
			if (label.size() > 1) label = "[" + label + "]";
			else if (!shift && label[0] >= 'A' && label[0] <= 'Z') label[0] += 32;
			shown.push_back(label);
			shift = false;
			break;
		}
		case N_BACK:		/* B erases, and closes an empty line */
			if (word.empty()) return;
			word.pop_back();
			shown.pop_back();
			break;
		case N_X: case N_Y: case N_START: {
			bool enter = last_nav == N_X;
			for (size_t i = 0; i < word.size(); i++) type_key(word[i].first, word[i].second);
			if (enter) type_key(KBD_enter, false);
			return;
		}
		case N_SELECT: return;
		case N_QUIT: return;
		default: break;
		}
	}
}

/* ---------------------------------------------------------------- the menu -- */

static void build_actions(vector<string> & items, void *) {
	for (int i = 0; i < NACTIONS; i++) items.push_back(actions[i].label);
}

static void build_slots(vector<string> & items, void * ctx) {
	int player = *(int *)ctx;
	for (int s = 0; s < PER_PLAYER; s++) {
		char line[64];
		snprintf(line, sizeof(line), "%-11s  %s", slot_label[player][s], actions[prof.map()[player * PER_PLAYER + s]].label);
		items.push_back(line);
	}
}

static void map_buttons(int player) {
	int s = 0;
	for (;;) {
		s = ui_list(player ? "Player 2 buttons" : "Player 1 buttons", build_slots, &player, s, "A: change    B: back");
		if (s < 0) return;
		int slot = player * PER_PLAYER + s;
		int a = ui_list(slot_label[player][s], build_actions, NULL, prof.map()[slot],
		                "A: choose    left/right: page    B: back");
		if (a >= 0) prof.map()[slot] = a;
	}
}

static const char * const speeds[] = { "", "auto", "1000", "2000", "3000", "4500", "6000", "9000", "12000", "20000", "30000", "max" };
static const char * const cores[] = { "", "auto", "dynamic", "normal", "simple" };
static const char * const skips[] = { "", "0", "1", "2", "3", "4", "5" };

enum { M_RESUME, M_OSK, M_PRESET, M_P1, M_P2, M_SPEED, M_CORE, M_SKIP, M_VOLUME, M_USB, M_DISK, M_LIST, M_QUIT, M_N };

static void build_menu(vector<string> & items, void *) {
	char line[80];
	items.push_back("Resume");
	items.push_back("On-screen keyboard");
	snprintf(line, sizeof(line), "Controls      < %s >", presets[prof.preset].label); items.push_back(line);
	items.push_back("Change player 1 buttons");
	items.push_back("Change player 2 buttons");
	snprintf(line, sizeof(line), "CPU speed     < %s >", prof.cycles.empty() ? "default" : prof.cycles.c_str()); items.push_back(line);
	snprintf(line, sizeof(line), "CPU core      < %s >", prof.core.empty() ? "default" : prof.core.c_str()); items.push_back(line);
	snprintf(line, sizeof(line), "Frame skip    < %s >", prof.frameskip.empty() ? "default" : prof.frameskip.c_str()); items.push_back(line);
	snprintf(line, sizeof(line), "Volume        < %d%% >", volume); items.push_back(line);
	snprintf(line, sizeof(line), "USB keyboard  < %s >", usb_mode ? "typing" : "cabinet"); items.push_back(line);
	items.push_back("Next disk / CD");
	items.push_back(back_to_list ? "Back to the game list" : "Close DOSBox");
	items.push_back("Quit DOSBox");
}

static string step(const char * const * list, int n, const string & now, int dir) {
	int i = 0;
	for (int j = 0; j < n; j++) if (now == list[j]) i = j;
	return list[(i + dir + n) % n];
}

static void change_menu(int item, int dir, void *) {
	switch (item) {
	case M_PRESET: prof.preset = (prof.preset + dir + NPRESETS) % NPRESETS; break;
	case M_SPEED: prof.cycles = step(speeds, 12, prof.cycles, dir); break;
	case M_CORE: prof.core = step(cores, 5, prof.core, dir); break;
	case M_SKIP: prof.frameskip = step(skips, 7, prof.frameskip, dir); break;
	case M_VOLUME: volume = std::max(0, std::min(100, volume + dir * 5)); break;
	case M_USB: usb_mode = !usb_mode; break;
	}
}

/* the game's picture, scaled to 640x480 */
static SDL_Surface * snapshot(void) {
	SDL_Surface * screen = SDL_GetVideoSurface();
	if (!screen || (screen->flags & SDL_OPENGL)) return NULL;
	SDL_Surface * out = SDL_CreateRGBSurface(SDL_SWSURFACE, 640, 480, 32, 0xff0000, 0xff00, 0xff, 0);
	if (!out) return NULL;
	SDL_Surface * src = SDL_ConvertSurface(screen, out->format, SDL_SWSURFACE);
	if (!src) { SDL_FreeSurface(out); return NULL; }
	for (int y = 0; y < 480; y++) {
		const Uint32 * from = (const Uint32 *)((Uint8 *)src->pixels + (y * src->h / 480) * src->pitch);
		Uint32 * to = (Uint32 *)((Uint8 *)out->pixels + y * out->pitch);
		for (int x = 0; x < 640; x++) to[x] = from[x * src->w / 640];
	}
	SDL_FreeSurface(src);
	return out;
}

static void run_menu(bool osk_only) {
	release_all();
	start_filter[0].Cancel();
	start_filter[1].Cancel();
	chord_armed = false;
	GFX_LosingFocus();
	GFX_EndUpdate(0);
	SDL_PauseAudio(1);
	SDL_Surface * back = snapshot();
	const Profile before = prof;
	const int volume_before = volume;
	bool quit = false, close = false;
	if (ui_open()) {
		if (osk_only) run_osk(back);
		else for (int item = 0;;) {
			item = ui_list("DOSBox", build_menu, NULL, item, "A: choose    left/right: change    B or Select: resume", change_menu);
			if (item < 0 || item == M_RESUME) break;
			if (item == M_OSK) { run_osk(back); break; }
			if (item == M_PRESET) change_menu(item, 1, NULL);
			else if (item == M_P1) map_buttons(0);
			else if (item == M_P2) map_buttons(1);
			else if (item == M_DISK) { swapInNextDisk(true); break; }
			else if (item == M_LIST) { close = true; break; }
			else if (item == M_QUIT) { quit = close = true; break; }
			else change_menu(item, 1, NULL);
		}
		ui_close();
	}
	if (back) SDL_FreeSurface(back);
	save_profile(profile_path, prof);
	if (volume != volume_before) { save_volume(); MIXER_SetMaster(volume / 100.0f); }
	joystick_setup();

	/* anything still held was meant for the menu */
	SDL_PumpEvents();
	int n = 0;
	Uint8 * state = SDL_GetKeyState(&n);
	for (int k = 0; k < n && k < SDLK_LAST; k++) swallow[k] = state[k] != 0;
	start_physical[0] = start_physical[1] = false;
	start_filter[0] = pandory::StartFilter();
	start_filter[1] = pandory::StartFilter();

	if (close) {
		if (quit) back_to_list = false;
		throw(1);		/* what DOSBox's own Ctrl-F9 does */
	}
	if (prof.cycles != before.cycles) apply_section("cpu", "cycles=" + (prof.cycles.empty() ? string("auto") : prof.cycles));
	if (prof.core != before.core) apply_section("cpu", "core=" + (prof.core.empty() ? string("auto") : prof.core));
	if (prof.frameskip != before.frameskip) apply_section("render", "frameskip=" + (prof.frameskip.empty() ? string("1") : prof.frameskip));
	GFX_ResetScreen();
	CPU_Reset_AutoAdjust();
	profile_restart();		/* the time in the menu is not the game's */
	SDL_PauseAudio(0);
}

void PANDORY_AfterEvents(void) {
	if (!want_menu && !want_osk) return;
	bool osk_only = !want_menu;
	want_menu = want_osk = false;
	run_menu(osk_only);
}
