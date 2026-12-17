// g++ -I../../../src/gui logic_test.cpp -o t && ./t
#include <stdio.h>
#include <vector>
#include "pandory_logic.h"
using pandory::StartFilter;
static int bad = 0;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d (n=%d): %s\n", __LINE__, n, #x); bad++; } } while (0)
// press at 1000, release after n ms: when is the game's key on?
static void run(int n) {
	StartFilter f;
	int first = -1, last = -1, edges = 0;
	bool was = false;
	f.Down(1000);
	for (int t = 1000; t < 2000; t++) {
		if (t == 1000 + n) f.Up();
		bool on = f.Step(t);
		if (on != was) { edges++; was = on; }
		if (on) { if (first < 0) first = t; last = t; }
	}
	CHECK(edges == 2);
	CHECK(first == 1000 + StartFilter::HOLD_BACK);		// held back for the chord
	int want = first + StartFilter::PULSE; if (1000 + n > want) want = 1000 + n;
	CHECK(last == want - 1);				// long enough, and as long as held
}
int main() {
	for (int n = 1; n <= 600; n++) run(n);
	int n = 0;
	// the chord: the second key 50 ms later, nothing comes through, and it works again afterwards
	StartFilter a, b;
	a.Down(0); CHECK(!a.Step(30)); b.Down(50); a.Cancel(); b.Cancel();
	for (int t = 50; t < 500; t++) { CHECK(!a.Step(t)); CHECK(!b.Step(t)); }
	a.Down(500); CHECK(!a.Step(700));		// key repeat while still held: still nothing
	a.Up(); b.Up();
	a.Down(800); CHECK(a.Step(900)); a.Up(); CHECK(!a.Step(1200));
	CHECK(pandory::IsDosName("GAME.EXE")); CHECK(pandory::IsDosName("a")); CHECK(pandory::IsDosName("setup_1.bat"));
	CHECK(!pandory::IsDosName("LONGNAMEX.EXE")); CHECK(!pandory::IsDosName("A B.EXE")); CHECK(!pandory::IsDosName(".X"));
	CHECK(!pandory::IsDosName("A.B.C")); CHECK(!pandory::IsDosName("A.ABCD")); CHECK(!pandory::IsDosName(""));
	printf(bad ? "%d failures\n" : "logic ok\n", bad);
	return bad != 0;
}
