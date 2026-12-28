// A short piece with all four chugins, about 50 seconds:
// Rngs strings hold the harmony, a Rngs string plucks over them, CldsP throws
// the end of each phrase back in reverse, Clds leaves a frozen trail, and
// OnsetDetector lets a Rngs bell follow the hats.
//
// Try: change the roots, the tempo in `step`, or the length of the throw.

@import "../src/rngs/Rngs.chug"
@import "../src/clds/Clds.chug"
@import "../src/cldsp/CldsP.chug"
@import "../src/onset-detector/OnsetDetector.chug"

125::ms => dur step;
step* 16 => dur bar;
[ 38, 34, 41, 36 ] @=> int roots[];
[ 0, 7, 12, 14, 19, 24 ] @=> int notes[];
roots[0] => int root;
1 => int playing;

Rngs pad[2];
for (0 => int i; i < pad.size(); i++) {
	pad[i] => dac;
	pad[i].gain(0.0);
	pad[i].easterEgg(1);
	pad[i].model(4);
	pad[i].damping(1.0);
	pad[i].tonic(12 + i * 7);
	pad[i].note(root);
}

Rngs pluck => CldsP throwback => dac;
// the filter keeps slow offsets of the string out of the frozen buffer
pluck => HPF rumble(40.0) => Clds trail => dac;
pluck.gain(1.0);
pluck.model(2);
pluck.damping(0.6);
pluck.structure(0.35);

// unfrozen, looping mode at position 0 passes the sound straight through
throwback.mode("looping");
throwback.pitch(0.0);
throwback.position(0.0);
throwback.density(0.0);
throwback.spread(0.0);
throwback.reverse(1);
// frozen, size sets the loop length: 1.0 is the whole buffer, 59328 samples at
// 32 kHz. This makes it two steps long
throwback.size(Math.sqrt(((step * 2) / (59328::second / 32000) - 0.01) / 0.99));
throwback.gain(2.0);

trail.pitch(12.0);
trail.density(0.75);
trail.size(0.7);
trail.texture(0.8);
trail.reverb(0.5);
trail.gain(3.0);

Noise noise => HPF filter(6000.0) => ADSR hat => Gain hatMix(0.3) => dac;
hat => OnsetDetector onset => blackhole;
hat.set(1::ms, 30::ms, 0.0, 5::ms);
noise.gain(0.5);

Rngs bell => dac;
bell.gain(0.4);
bell.model(3);
bell.damping(0.35);
bell.structure(0.6);
bell.tonic(24);

fun void playPluck() {
	while (playing) {
		if (Math.randomf() < 0.7) {
			pluck.tonic(root + 12);
			pluck.note(notes[Math.random2(0, notes.size() - 1)]);
			pluck.position(Math.random2f(0.1, 0.9));
			pluck.strum();
		}
		step => now;
	}
}

fun void playHat() {
	while (playing) {
		hat.gain(Math.random2f(0.5, 1.0));
		hat.keyOn();
		step* Math.random2(2, 5) => now;
	}
}

fun void followHat() {
	while (true) {
		onset.event => now;
		bell.note(root + notes[Math.random2(0, 3)]);
		bell.strum();
		90::ms => now;
	}
}

fun void freezePhrases() {
	while (true) {
		bar / 2 => now;
		trail.freeze(1);
		bar* 1.25 => now;
		throwback.freeze(1);
		step* 4 => now;
		throwback.freeze(0);
		trail.freeze(0);
	}
}

fun void fadePad(float target, dur time) {
	pad[0].gain() => float from;
	(time / ms) $ int => int steps;
	for (1 => int i; i <= steps; i++) {
		from + (target - from)* i / steps => float level;
		for (0 => int j; j < pad.size(); j++) {
			pad[j].gain(level);
			pad[j].brightness(0.2 + level * 1.7);
		}
		ms => now;
	}
}

spork ~fadePad(0.32, bar * 2);

for (0 => int i; i < 24; i++) {
	roots[(i / 2) % roots.size()] => root;
	for (0 => int j; j < pad.size(); j++) {
		pad[j].note(root);
	}
	if (i == 2)
		spork ~playPluck();
	if (i == 4)
		spork ~freezePhrases();
	if (i == 8)
		spork ~playHat();
	if (i == 8)
		spork ~followHat();
	if (i == 22) {
		0 => playing;
		spork ~fadePad(0.0, bar * 2);
	}
	bar => now;
}
