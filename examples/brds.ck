// Brds as a small lo-fi band: a bowed drone, a singer that babbles vowels, a
// flute that turns into a reed, and one crushed oscillator that plays all the
// drums by switching shapes.
//
// Try: another drone ("vowel-fof", "wave-chord"), fewer bits on the drums, or
// signature(1.0) on the singer.

@import "../src/brds/Brds.chug"

Brds drone => PoleZero droneDc => NRev hall => dac;
Brds singer => PoleZero singerDc => ADSR mouth => hall;
Brds wind => PoleZero windDc => ADSR breath => hall;
Brds drums => PoleZero drumsDc => ADSR hit => dac;

// some shapes are off center, which would thump through the envelopes
0.995 => droneDc.blockZero => singerDc.blockZero => windDc.blockZero => drumsDc.blockZero;

hall.mix(0.12);
drone.gain(0.2);
singer.gain(0.2);
wind.gain(0.2);
drums.gain(0.3);

drone.shape("bowed");
drone.note(38);

singer.shape("vowel");
singer.bits(8);
singer.rate(16000);
singer.signature(0.3);
mouth.set(5::ms, 80::ms, 0.6, 60::ms);

breath.set(60::ms, 200::ms, 0.8, 300::ms);

drums.bits(6);
drums.rate(12000);

[0, 3, 5, 7, 10, 12] @=> int scale[];
150::ms => dur step;

// every strike starts the vowel with a random consonant
fun void sing() {
	while (true) {
		singer.note(50 + scale[Math.random2(0, 3)]);
		singer.color(Math.random2f(0.3, 0.6));
		singer.strike();
		mouth.keyOn();
		Math.random2f(-0.04, 0.04) => float glide;
		for (0 => int i; i < 20; i++) {
			singer.timbre(0.5 + glide * (i - 10));
			step / 10 => now;
		}
		mouth.keyOff();
		step * 2 * Math.random2(1, 3) => now;
	}
}

fun void blow() {
	["fluted", "blown"] @=> string shapes[];
	for (0 => int i; true; i++) {
		wind.shape(shapes[(i / 4) % 2]);
		wind.note(62 + scale[Math.random2(0, 5)]);
		wind.timbre(Math.random2f(0.3, 0.7));
		wind.strike();
		breath.keyOn();
		step * 6 => now;
		breath.keyOff();
		step * 2 => now;
	}
}

fun void hitDrum(string shape, float note, dur length) {
	drums.shape(shape);
	drums.note(note);
	drums.strike();
	hit.set(1::ms, length, 0.0, 1::ms);
	hit.keyOn();
}

spork ~ sing();
spork ~ blow();

["toy", "digital-modulation", "chaotic-fm", "clocked-noise"] @=> string blips[];

for (0 => int i; true; i++) {
	drone.timbre(0.6 + 0.3 * Math.sin(i * 0.07));
	drone.color(0.4 + 0.3 * Math.sin(i * 0.03));

	if (i % 8 == 0) {
		hitDrum("kick", 36, 250::ms);
	} else if (i % 8 == 4) {
		hitDrum("snare", 55, 180::ms);
	} else if (Math.randomf() < 0.4) {
		hitDrum(blips[Math.random2(0, 3)], 50 + scale[Math.random2(0, 5)], 90::ms);
	} else if (i % 2 == 0) {
		hitDrum("cymbal", 60, 40::ms);
	}
	step => now;
}
