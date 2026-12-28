// Lmnts as a small duo: a bowed resonator plays long notes, and a blown pipe
// answers with short phrases. Code shapes each note while it sounds: the bow
// presses and lets go, the breath swells and gets vibrato near the end.
//
// Try: bow.model(2), where geometry picks chords, seed(1) and up for slightly
// different modules, or bow.space(2.0) to freeze the reverb.

@import "../src/lmnts/Lmnts.chug"

Lmnts bow => dac;
bow.gain(0.4);
bow.strikeLevel(0.0);
bow.envelope(0.7);
bow.geometry(0.3);
bow.damping(0.6);
bow.space(0.9);

Lmnts pipe => dac;
pipe.gain(0.3);
pipe.model(1);
pipe.strikeLevel(0.0);
pipe.envelope(0.8);
pipe.geometry(0.1);
pipe.brightness(0.4);
pipe.damping(0.5);
pipe.space(0.8);

[ 38, 45, 41, 36 ] @=> int roots[];
[ 0, 3, 5, 7, 10, 12 ] @=> int scale[];
6::second => dur bar;

fun void bowNote(int note, dur length) {
	bow.note(note);
	bow.gate(1);
	now => time start;

	while (now < start + length) {
		Math.sin(pi * ((now - start) / length)) => float arc;
		bow.bowLevel(0.3 + 0.5 * arc);
		bow.bowTimbre(0.3 + 0.35 * arc);
		bow.brightness(0.3 + 0.4 * arc);
		bow.position(0.2 + 0.3 * arc);
		5::ms => now;
	}
	bow.gate(0);
}

fun void blowNote(int note, dur length) {
	pipe.note(note);
	pipe.gate(1);
	now => time start;

	while (now < start + length) {
		(now - start) / length => float progress;
		pipe.blowLevel(0.6 + 0.3 * progress);
		pipe.blowTimbre(0.4 + 0.2 * progress);
		pipe.modulation(0.3 * progress * Math.sin(2 * pi * 5 * ((now - start) / second)));
		2::ms => now;
	}
	pipe.gate(0);
}

fun void phrase(int root) {
	repeat (Math.random2(3, 5)) {
		root + 24 + scale[Math.random2(0, scale.size() - 1)] => int note;
		Math.random2(1, 3)* 300::ms => dur length;
		blowNote(note, length);
		100::ms => now;
	}
}

for (0 => int i; true; i++) {
	roots[i % roots.size()] => int root;
	spork ~bowNote(root, bar - 500::ms);
	bar / 4 => now;
	spork ~phrase(root);
	bar* 3 / 4 => now;
}
