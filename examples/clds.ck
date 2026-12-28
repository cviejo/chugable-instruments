// Clds granular freeze: play a chord for one second, freeze it, and keep it
// alive as a moving texture. Two instances take turns, so each frozen chord
// fades out under the next one.
//
// The buffer holds almost two seconds and position 0 is the newest sound, so
// position stays below 0.45, where the chord is.
//
// Grains read the pitch when they start. Changing it every few milliseconds
// gives each grain its own octave.
//
// Try: other intervals in `octaves`, size near 0 for dust or near 1 for long
// grains, density below 0.47 for grains at a regular rate.

@import "../src/clds/Clds.chug"

SawOsc saws[3];
LPF filter => ADSR env;
filter.freq(1200);
env.set(300::ms, 1::ms, 1.0, 600::ms);

for (0 => int i; i < saws.size(); i++) {
	saws[i] => filter;
	saws[i].gain(0.25);
}

Clds clouds[2];

[[50, 57, 65], [46, 53, 62], [53, 60, 69], [48, 55, 64]] @=> int chords[][];
[-12.0, 0.0, 0.0, 12.0] @=> float octaves[];

fun void moveGrains(Clds cloud, float phase) {
	while (true) {
		now / second * 0.6 + phase => float t;
		cloud.pitch(octaves[Math.random2(0, octaves.size() - 1)]);
		cloud.position(0.22 + 0.2 * Math.sin(t));
		cloud.texture(0.6 + 0.35 * Math.sin(t * 0.7));
		20::ms => now;
	}
}

fun void fade(Clds cloud, float target, dur time) {
	cloud.gain() => float from;
	(time / ms) $ int => int steps;
	for (1 => int i; i <= steps; i++) {
		cloud.gain(from + (target - from) * i / steps);
		ms => now;
	}
}

for (0 => int i; i < clouds.size(); i++) {
	env => clouds[i] => dac;
	clouds[i].gain(0.0);
	clouds[i].size(0.6);
	clouds[i].density(0.8);
	clouds[i].spread(1.0);
	clouds[i].reverb(0.4);
	spork ~ moveGrains(clouds[i], i * 2.0);
}

for (0 => int bar; true; bar++) {
	clouds[bar % 2] @=> Clds @ current;
	clouds[(bar + 1) % 2] @=> Clds @ previous;

	for (0 => int i; i < saws.size(); i++) {
		saws[i].freq(Std.mtof(chords[bar % chords.size()][i]));
	}

	current.freeze(0);
	spork ~ fade(current, 1.0, 1::second);
	spork ~ fade(previous, 0.0, 4::second);
	env.keyOn();
	1::second => now;

	current.freeze(1);
	env.keyOff();
	5::second => now;
}
