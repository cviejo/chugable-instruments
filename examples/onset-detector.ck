// OnsetDetector as an event: a drummer plays at random times, and a second
// shred that knows nothing about it wakes on each hit and strums Rngs. The gap
// since the last hit sets the ring: fast hits stay short, slow ones bloom.
//
// Try: replace `drum` with adc in the detector line (use headphones, a live mic
// can feed back) and play the strings with claps or speech.

@import "../src/onset-detector/OnsetDetector.chug"
@import "../src/rngs/Rngs.chug"

Noise noise => BPF filter => ADSR drum => Gain dry(0.3) => dac;
noise.gain(0.5);
filter.Q(1.0);
drum.set(1::ms, 50::ms, 0.0, 5::ms);

drum => OnsetDetector onset => blackhole;

Rngs rngs => dac;
rngs.gain(0.5);
rngs.model(1);
rngs.polyphony(2);
rngs.tonic(45);
rngs.structure(0.4);
rngs.brightness(0.5);
rngs.position(0.05);

[0, 3, 5, 7, 10, 12, 15, 17] @=> int scale[];

fun void playDrum() {
	while (true) {
		Math.random2f(400.0, 3000.0) => filter.freq;
		drum.gain(Math.random2f(0.4, 1.0));
		drum.keyOn();
		Math.random2f(150.0, 900.0)::ms => now;
	}
}
spork ~ playDrum();

now => time lastHit;

while (true) {
	onset.event => now;

	(now - lastHit) / second => float gap;
	now => lastHit;

	rngs.damping(0.2 + 0.4 * Math.min(1.0, gap));
	rngs.note(scale[Math.random2(0, scale.size() - 1)]);
	rngs.strum();
	<<< "onset after", gap, "seconds" >>>;

	// the detector can fire again 5 ms later, so ignore it for a moment
	90::ms => now;
}
