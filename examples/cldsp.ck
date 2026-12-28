// The two modes only CldsP has, in series: short noise hits ring the resonestor
// (four tuned combs that form a chord), and oliverb adds a shimmer reverb.
//
// The knobs mean something else in these modes:
// resonestor: pitch = transpose, size = chord, density = decay, texture = tone,
//             reverb = strum spread, feedback = detune the combs
// oliverb:    size = room, density = decay, texture = tone, position = predelay,
//             pitch = shimmer interval, reverb and feedback = modulation
//
// Density near 1.0 makes both modes howl.
//
// Try: density 0.8 to 0.88 on the resonestor, shimmer at 7 or -12, new chords.

@import "../src/cldsp/CldsP.chug"

Noise noise => ADSR hit => CldsP comb => CldsP verb => dac;
noise.gain(0.4);

comb.density(0.86);
comb.texture(0.4);
comb.reverb(0.5);
comb.feedback(0.0);
comb.blend(1.0);
comb.mode("resonestor");
comb.gain(1.5);

verb.density(0.5);
verb.size(0.8);
verb.texture(0.45);
verb.position(0.0);
verb.reverb(0.05);
verb.feedback(0.3);
verb.spread(0.8);
verb.blend(0.5);
verb.pitch(0.0);
verb.mode("oliverb");
verb.gain(1.5);

// chord numbers in the resonestor table: 8 maj7, 11 sus2, 13 minor, 14 major
[ -12, -16, -9, -14 ] @=> int roots[];
[ 13, 8, 14, 11 ] @=> int shapes[];

// Each rising edge of freeze moves the resonestor to its other voice. The old
// chord keeps ringing with its own settings. CldsP reads freeze once per block of
// 1 ms, so hold it a little longer than that.
fun void nextChord(int root, int shape) {
	comb.freeze(1);
	3::ms => now;
	comb.freeze(0);
	comb.pitch(root);
	comb.size((shape - 0.25) / 16.0);
}

fun void strike(float level, dur length) {
	hit.gain(level);
	hit.set(1::ms, length, 0.0, 1::ms);
	hit.keyOn();
}

// let the modes load before the first freeze
10::ms => now;

for (0 => int bar; true; bar++) {
	bar % roots.size() => int i;
	nextChord(roots[i], shapes[i]);
	verb.pitch((bar / 4) % 2 * 12);
	strike(1.0, 60::ms);
	500::ms => now;

	// quiet ticks keep the chord moving
	repeat (14) {
		if (Math.randomf() < 0.5) {
			strike(Math.random2f(0.1, 0.5), 8::ms);
		}
		250::ms => now;
	}
}
