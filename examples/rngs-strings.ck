// The Rings easter egg: a string synth. Each instance plays one stack of
// octaves, four instances make the chord, and every voice glides to the next
// chord in its own time.
//
// Damping at 1.0 makes the synth drone, so ChucK shapes the volume and pitch.
// In this mode the parameters mean: brightness = organ registration,
// position = effect amount, model = effect (0 or 3 formant, 1 chorus,
// 2 or 5 reverb, 4 ensemble).
//
// Try: another effect, faster glides, or your own chords.

@import "../src/rngs/Rngs.chug"

Rngs voices[4];

[[48, 55, 60, 63], [44, 51, 60, 63], [46, 53, 58, 62], [43, 50, 58, 62]] @=> int chords[][];

for (0 => int i; i < voices.size(); i++) {
	voices[i] => dac;
	voices[i].gain(0.0);
	voices[i].easterEgg(1);
	voices[i].model(4);
	voices[i].damping(1.0);
	voices[i].position(0.7);
	voices[i].tonic(0);
	voices[i].note(chords[0][i]);
}

fun void glide(Rngs voice, float target, dur time) {
	voice.note() => float from;
	(time / ms) $ int => int steps;
	for (1 => int i; i <= steps; i++) {
		voice.note(from + (target - from) * i / steps);
		ms => now;
	}
}

// fade in, then let level and registration breathe, out of step per voice
fun void breathe(Rngs voice, float phase) {
	now => time start;
	while (true) {
		(now - start) / second => float t;
		Math.min(1.0, t / 4.0) => float fadeIn;
		voice.gain(fadeIn * (0.33 + 0.15 * Math.sin(t * 0.7 + phase)));
		voice.brightness(0.4 + 0.3 * Math.sin(t * 0.23 + phase));
		2::ms => now;
	}
}

for (0 => int i; i < voices.size(); i++) {
	spork ~ breathe(voices[i], i * 1.6);
}

for (1 => int bar; true; bar++) {
	6::second => now;
	for (0 => int i; i < voices.size(); i++) {
		chords[bar % chords.size()][i] => int target;
		spork ~ glide(voices[i], target, Math.random2f(0.3, 2.0)::second);
	}
}
