// Rngs as a generative plucked voice: one shred plays a random walk over a
// scale, a second shred slowly bends the string itself.
//
// Try: another model (0 modal, 1 sympathetic strings, 2 string, 3 FM voice,
// 5 string with reverb), a different scale, or a higher damping value, which
// means a longer ring.

@import "../src/rngs/Rngs.chug"

Rngs rngs => dac;
rngs.gain(0.75);
rngs.model(2);
rngs.polyphony(4);
rngs.tonic(38);

[0, 3, 5, 7, 10] @=> int scale[];
140::ms => dur step;

fun void bendString() {
	while (true) {
		now / second => float t;
		rngs.structure(0.3 + 0.25 * Math.sin(t * 0.21));
		rngs.brightness(0.5 + 0.2 * Math.sin(t * 0.34));
		rngs.damping(0.45 + 0.1 * Math.sin(t * 0.13));
		rngs.position(0.5 + 0.4 * Math.sin(t * 0.55));
		10::ms => now;
	}
}
spork ~ bendString();

// the pitch is tonic + note, so notes are offsets from the key
fun void pluck(int index) {
	rngs.note(scale[index % scale.size()] + 12 * (index / scale.size()));
	rngs.strum();
}

0 => int degree;

for (0 => int i; true; i++) {
	if (i % 16 == 0) {
		0 => degree;
		pluck(degree);
		step => now;
		continue;
	}

	Math.max(0, Math.min(14, degree + Math.random2(-2, 2))) => degree;

	// mostly single notes, some rests, now and then a fast ratchet
	Math.randomf() => float chance;
	if (chance < 0.65) {
		pluck(degree);
		step => now;
	} else if (chance < 0.75) {
		repeat (3) {
			pluck(degree);
			step / 3 => now;
		}
	} else {
		step => now;
	}
}
