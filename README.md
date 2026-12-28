# Chugable Instruments

mutable-instruments for chuck. Currently includes:

-  Clouds (Clds)
-  Clouds Parasites (CldsP)
-  OnsetDetector (OnsetDetector)
-  Rings (Rngs)
-  Plaits (Plts)
-  Elements (Lmnts)
-  Warps (Wrps)
-  Braids (Brds)

## Installation

```bash
git clone https://github.com/cviejo/chugable-instruments.git
cd chugable-instruments
git submodule update --init --recursive
make mac
make install
```

By default, this will install the Chugins to `/usr/local/lib/chuck`. You can specify a different destination by setting the `DEST` variable:

```bash
DEST=/path/to/chuck/chugins make install
```

Note: You may need to use `sudo` for the installation step if you don't have write permissions to the destination directory.

## Usage

```chuck
adc => Rngs rngs => dac;

false => rngs.internalExciter;
1 => rngs.polyphony;
3 => rngs.model;
64 => rngs.note;
0.4 => rngs.structure;
0.5 => rngs.brightness;
0.0 => rngs.damping;
0.9 => rngs.position;

rngs.gain(0.5);  // safety first

1::eon => now;
```

See also the `examples` directory. The examples load the chugins built in this repository. If you also installed them, run the examples with `chuck --chugin-load:off`, or the two copies clash.

### Latency or sound

The modules process audio in small blocks at a fixed sample rate. Rngs, Clds and CldsP do the same by default, which keeps them in tune, gives them their real decay and buffer times, and uses less CPU. It adds a short delay. Turn it off when latency matters more:

```chuck
0 => rngs.blocks;  // one frame at a time at ChucK's rate, no added latency
```

Set these switches once at the start, changing them clears what's playing.

| Switch | Chugins | Default | Other setting |
| --- | --- | --- | --- |
| `blocks` | Rngs, Clds, CldsP | 1: like the module | 0: no added latency, more CPU |
| `moduleRate` | Clds, CldsP | 1: 32 kHz, like the module | 0: ChucK's rate, brighter, shorter buffer, less CPU |
| `stereo` | Clds, CldsP | 0: mono processing, stereo out, 2 s buffer | 1: true stereo, 1 s buffer, more CPU |
| `lofi` | Clds, CldsP | 0: off | 1: 8 bit, half the rate, four times the buffer, needs `blocks` 1 |

### Upgrading Rngs patches

`tonic` now defaults to 0, so `note` is a plain MIDI note. It used to be 48. Patches that never set it need `48 => rngs.tonic;` to keep their pitch.

### Triggers

- Rngs: `strum()` plucks once per call. `autoStrum` plucks by itself: 1 on note changes, 2 on input onsets. `chord` (0 to 10) picks the chord for model 4 and the string synth.
- Clds and CldsP: `trigger()` and `gate` are the module's trigger and gate inputs. What they do depends on the mode.

### Fewer partials

The modal resonator (model 0) uses up to 60 partials. Fewer is lighter on the CPU, and mostly takes brightness off the attack of low notes:

```chuck
24 => rngs.partials;  // 2 to 60, even, default 60
```

Changing it cuts off what's ringing. The other models ignore it.

## Known issues

OnsetDetector hasn't had the same rework as the other ports yet:

- It has two outputs but only writes the left one. Use `event`, or `chan(0)` for the signal.
- It runs one sample at a time instead of in blocks like the module, so it may trigger differently from the original.
- Its makefile doesn't use the shared `src/common/port.mk` yet.

## Changes to the Mutable Instruments code

The `eurorack` and `parasites` submodules point to the original repositories. Our changes to them live in `patches/` and are applied by `make`. See [patches/README.md](patches/README.md).

## Contributing

Yes please! I'm mostly adding the modules and platforms I use, feel free to open a PR to add more. See the current modules for reference.
