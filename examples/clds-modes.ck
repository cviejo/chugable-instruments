// Clds mode tour: the same riff through all four modes, six seconds live and
// then three seconds frozen. The dry riff stays in the mix for comparison.
//
// The knobs change meaning with the mode:
//           position       size            density        texture
// granular  buffer place   grain size      grain rate     grain shape
// stretch   buffer place   window size     diffusion      filter
// looping   delay time     frozen loop     diffusion      filter
// spectral  buffer place   spectrum warp   smear          bin thinning
//
// Try: change one number in a section() call, or set blend to 1.0.

@import "../src/clds/Clds.chug"

TriOsc osc => ADSR env => Clds clds => dac;
osc.gain(0.7);
env.set(2::ms, 120::ms, 0.0, 10::ms);
clds.gain(0.9);
clds.blend(0.6);
clds.feedback(0.4);
clds.spread(0.8);

[57, 64, 69, 60, 67, 72, 64, 76] @=> int riff[];
150::ms => dur step;

fun void playRiff() {
	for (0 => int i; true; i++) {
		if (i % 16 != 13) {
			osc.freq(Std.mtof(riff[i % riff.size()]));
			env.keyOn();
		}
		step => now;
	}
}
spork ~ playRiff();

fun void section(string mode, float position, float size, float density, float texture, float pitch) {
	<<< "mode:", mode >>>;
	clds.mode(mode);
	clds.position(position);
	clds.size(size);
	clds.density(density);
	clds.texture(texture);
	clds.pitch(pitch);

	clds.freeze(0);
	6::second => now;
	clds.freeze(1);
	3::second => now;
	clds.freeze(0);
}

// in looping mode, position 1.0 is the whole buffer: 59328 samples at 32 kHz
(step * 3) / (59328::second / 32000) => float echo;

while (true) {
	section("granular", 0.4, 0.5, 0.85, 0.6, 12.0);
	section("stretch", 0.5, 0.6, 0.3, 0.5, -12.0);
	section("looping", echo, 0.6, 0.1, 0.5, 0.0);
	section("spectral", 0.3, 0.5, 0.5, 0.3, 7.0);
}
