# Chugable Instruments

mutable-instruments for chuck. Currently includes:

-  Clouds (Clds)
-  Clouds Parasites (CldsP)
-  OnsetDetector (OnsetDetector)
-  Rings (Rngs)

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
16 => rngs.note;
0.4 => rngs.structure;
0.5 => rngs.brightness;
0.0 => rngs.damping;
0.9 => rngs.position;

rngs.gain(0.5);  // safety first

1::eon => now;
```

See also the `examples` directory.

### Fewer partials

The modal resonator (model 0) uses up to 60 partials. Fewer is lighter on the CPU, and mostly takes brightness off the attack of low notes:

```chuck
24 => rngs.partials;  // 2 to 60, even, default 60
```

Changing it cuts off what's ringing. The other models ignore it.

## Changes to the Mutable Instruments code

The `eurorack` and `parasites` submodules point to the original repositories. Our changes to them live in `patches/` and are applied by `make`. See [patches/README.md](patches/README.md).

## Contributing

Yes please! I'm mostly adding the modules and platforms I use, feel free to open a PR to add more. See the current modules for reference.
