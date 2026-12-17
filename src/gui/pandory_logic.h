/*
 *  Pandory DX support for DOSBox: the parts with no SDL or DOSBox in them, so
 *  that they can be tested on any machine.  GPL v2 or later, as DOSBox.
 */
#ifndef PANDORY_LOGIC_H
#define PANDORY_LOGIC_H

#include <ctype.h>
#include <string.h>

namespace pandory {

/* A Start key.  A press is held back for HOLD_BACK ms, so that the first key of
 * the 1+2 menu chord does nothing in the game; a tap shorter than that still
 * reaches the game, as a pulse of at least PULSE ms.  Step() returns what the
 * game should see now. */
class StartFilter {
public:
	enum { HOLD_BACK = 100, PULSE = 80 };
	StartFilter() : phase(IDLE), held(false), since(0) {}
	void Down(unsigned now) {
		if (held) return;		/* key repeat, or cancelled and not yet let go */
		held = true;
		if (phase == IDLE) { phase = WAIT; since = now; }
	}
	void Up() { held = false; }
	/* the chord came, or a menu took over: nothing until the key is let go */
	void Cancel() { phase = IDLE; }
	bool Step(unsigned now) {
		if (phase == WAIT && now - since >= HOLD_BACK) { phase = ON; since = now; }
		if (phase == ON) {
			if (held || now - since < PULSE) return true;
			phase = IDLE;
		}
		return false;
	}
	bool Held() const { return held; }
private:
	enum Phase { IDLE, WAIT, ON };
	Phase phase;
	bool held;
	unsigned since;
};

/* a name DOS can use as it is: up to 8 characters, a dot, up to 3 */
inline bool IsDosName(const char * name) {
	int base = 0, ext = 0;
	bool dot = false;
	if (!name || !*name) return false;
	for (const char * p = name; *p; p++) {
		unsigned char c = (unsigned char)*p;
		if (c == '.') {
			if (dot || !base) return false;
			dot = true;
			continue;
		}
		if (c <= 32 || c >= 127 || strchr("\"*+,/:;<=>?[\\]|", c)) return false;
		if (dot) ext++; else base++;
		if (base > 8 || ext > 3) return false;
	}
	return true;
}

}	/* namespace */
#endif
