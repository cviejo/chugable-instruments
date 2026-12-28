// Plts: a whole band out of one instrument. Six instances cover drums, bass,
// pad and melody, and the melody moves to another synthesis engine every two bars.
//
// Patterns are plain text: a digit is a hit with that velocity, a dot is a rest.
// The left output is the main sound and the right one a variation of it, so the
// drums and bass only use chan(0) to stay in the middle.
//
// Try: engines from the list printed by Plts.help(), or your own patterns.

@import "../src/plts/Plts.chug"

130::ms => dur step;

Plts band[4];
Plts pad => dac;
Plts lead => dac;

for (Plts plts : band) {
	plts.chan(0) => dac;
}

fun void setup(Plts plts, string engine, float note, float harmonics, float timbre, float morph, float gain) {
	plts.engine(engine);
	plts.note(note);
	plts.harmonics(harmonics);
	plts.timbre(timbre);
	plts.morph(morph);
	plts.gain(gain);
}

setup(band[0], "kick", 33, 0.3, 0.5, 0.5, 0.35);
setup(band[1], "snare", 52, 0.6, 0.5, 0.4, 0.2);
setup(band[2], "hat", 66, 0.7, 0.7, 0.25, 0.12);
setup(band[3], "vcf", 36, 0.7, 0.4, 0.2, 0.22);
setup(pad, "stringmachine", 48, 0.5, 0.4, 0.3, 0.12);
setup(lead, "modal", 72, 0.4, 0.5, 0.6, 0.15);

[
	"9.....7..9......",
	"....9..2....9.32",
	"3.7.3.723.7.3.77",
	"9..5..8.4..7..5."
] @=> string patterns[];

// root notes, and chords as numbers in the firmware's table: 5 m9, 8 maj9, 6 m11, 7 6/9
[36, 32, 41, 34] @=> int roots[];
[5, 8, 6, 7] @=> int chords[];
["modal", "phase", "string", "fm", "dx1", "additive"] @=> string leads[];
[60, 63, 65, 67, 70, 72, 75] @=> int scale[];

// no triggers here: the sound runs freely and ChucK draws its volume
fun void swell(Plts plts, dur period) {
	plts.drone(1);
	plts.follow(1);
	while (true) {
		plts.level(0.35 - 0.3 * Math.cos(2 * pi * (now / period)));
		plts.morph(0.5 + 0.4 * Math.sin(now / second));
		5::ms => now;
	}
}
spork ~ swell(pad, 16 * step);

for (0 => int i; true; i++) {
	i / 16 => int bar;
	roots[bar % roots.size()] => int root;

	if (i % 32 == 0) {
		lead.engine(leads[bar / 2 % leads.size()]);
	}
	pad.note(root + 12);
	pad.harmonics((chords[bar % chords.size()] + 0.5) / 11.22);
	band[3].note(root);

	for (0 => int k; k < band.size(); k++) {
		patterns[k].charAt(i % 16) - '0' => int hit;
		if (hit > 0) {
			band[k].level(hit / 9.0);
			band[k].trigger();
		}
	}

	if (i * 5 % 16 < 5) {
		lead.note(scale[Math.random2(0, scale.size() - 1)]);
		lead.level(Math.random2f(0.4, 0.9));
		lead.timbre(Math.random2f(0.3, 0.6));
		lead.trigger();
	}
	step => now;
}
