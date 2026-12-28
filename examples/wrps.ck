// Warps: a synthetic voice makes a chord talk through the vocoder, until the
// vocoder freezes on a vowel. Then the same two sounds sweep through the
// cross-modulation algorithms.
//
// wrps.chan(0) is the carrier input, here the chord. wrps.chan(1) is the
// modulator input, here the voice. A mono source chucked to wrps feeds both.
//
// Try: other vowels, a timbre away from 0.5 while it talks, or wrps.shape(3)
// and wrps.note(36) to use the internal oscillator instead of the chord.

@import "../src/wrps/Wrps.chug"

Wrps wrps;
wrps.chan(0) => Gain master => dac;
master.gain(0.35);
// the vocoder multiplies its inputs, so it needs them hot
wrps.carrierDrive(0.7);
wrps.modulatorDrive(0.7);

// carrier
SawOsc chord[4];
for (0 => int i; i < chord.size(); i++) {
	chord[i] => wrps.chan(0);
	chord[i].gain(0.2);
}
[[45, 57, 60, 64], [41, 57, 60, 65], [48, 55, 60, 64], [43, 55, 59, 62]] @=> int chords[][];

// modulator: a buzz through three formants, and a hiss for the consonants
SawOsc buzz => ADSR vowel;
BPF formants[3];
for (0 => int i; i < formants.size(); i++) {
	vowel => formants[i] => wrps.chan(1);
	formants[i].gain(1.5 + i);
}
Noise noise => HPF hiss => ADSR consonant => wrps.chan(1);
hiss.set(4000, 1);
noise.gain(0.25);
vowel.set(30::ms, 50::ms, 0.7, 80::ms);
consonant.set(5::ms, 60::ms, 0.0, 5::ms);

// a, e, i, o, u
[[730, 1090, 2440], [530, 1840, 2480], [270, 2290, 3010], [570, 840, 2410], [300, 870, 2240]]
	@=> int vowels[][];

fun void speak() {
	while (true) {
		vowels[Math.random2(0, vowels.size() - 1)] @=> int shape[];
		for (0 => int i; i < formants.size(); i++) {
			formants[i].set(shape[i], 6);
		}
		buzz.freq(Math.random2f(100, 140));
		consonant.keyOn();
		40::ms => now;
		vowel.keyOn();
		Math.random2(1, 2) * 130::ms => now;
		vowel.keyOff();
		80::ms => now;
	}
}

fun void playChords() {
	for (0 => int bar; true; bar++) {
		for (0 => int i; i < chord.size(); i++) {
			chord[i].freq(Std.mtof(chords[bar % chords.size()][i]));
		}
		2::second => now;
	}
}

fun void sweep(float from, float to, dur time) {
	now => time start;
	while (now < start + time) {
		wrps.algorithm(from + (to - from) * ((now - start) / time));
		5::ms => now;
	}
	wrps.algorithm(to);
}

spork ~ speak();
spork ~ playChords();

while (true) {
	<<< "vocoder", "" >>>;
	wrps.algorithm("vocoder");
	8::second => now;

	<<< "longer release, then freeze", "" >>>;
	sweep(6, 8, 6::second);
	6::second => now;

	<<< "crossfade > fold > diode > ring > xor > compare", "" >>>;
	sweep(0, 5, 20::second);
}
