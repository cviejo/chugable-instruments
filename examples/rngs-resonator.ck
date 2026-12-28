// Rngs as a resonator: the internal exciter is off, and one noise drum pattern
// drives three instances tuned to a chord. The rhythm comes from the noise, the
// harmony from Rngs.
//
// Try: other models per instance, longer noise bursts (they bow the resonators
// instead of hitting them), or replace the noise with any other sound.

@import "../src/rngs/Rngs.chug"

Noise noise => ADSR hit;
noise.gain(0.4);

// a little of the raw drum, to hear what goes in
hit => Gain dry(0.12) => dac;

[0, 1, 2] @=> int models[];
Rngs rngs[3];

for (0 => int i; i < rngs.size(); i++) {
	hit => rngs[i] => dac;
	rngs[i].gain(0.8);
	rngs[i].internalExciter(0);
	rngs[i].model(models[i]);
	rngs[i].tonic(38);
	rngs[i].structure(0.3);
	rngs[i].damping(0.4);
	rngs[i].position(0.3);
}

// one row per chord, one offset from the tonic per instance
[[0, 7, 15], [-4, 8, 15], [3, 10, 19], [-2, 10, 17]] @=> int chords[][];

// accents: hits are louder and longer as the value goes up
[1.0, 0.0, 0.3, 0.5, 0.0, 0.3, 0.8, 0.0,
 0.3, 0.9, 0.0, 0.3, 0.7, 0.2, 0.4, 0.2] @=> float pattern[];

125::ms => dur step;

fun void sweepBrightness() {
	while (true) {
		for (0 => int i; i < rngs.size(); i++) {
			rngs[i].brightness(0.5 + 0.2 * Math.sin(now / second * 0.4 + i * 2));
		}
		10::ms => now;
	}
}
spork ~ sweepBrightness();

for (0 => int bar; true; bar++) {
	(bar / 2) % chords.size() => int row;
	for (0 => int i; i < rngs.size(); i++) {
		rngs[i].note(chords[row][i]);
	}

	for (0 => int i; i < pattern.size(); i++) {
		if (pattern[i] > 0.0) {
			hit.gain(pattern[i]);
			hit.set(1::ms, 4::ms + pattern[i] * 40::ms, 0.0, 1::ms);
			hit.keyOn();
		}
		step => now;
	}
}
