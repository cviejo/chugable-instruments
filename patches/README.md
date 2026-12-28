# Patches

Changes to the Mutable Instruments code in the submodules, which stay on their original commits. `make` applies them, and skips the ones already in place.

## rings-partials.patch

For `eurorack` (made on `08460a6`), used by `Rngs`.

Rings sets the number of partials of its modal resonator from the polyphony alone: 60, 28, 16 or 12 for 1 to 4 voices. This adds `Part::set_max_partials()`, a limit on top of that. `Rngs` exposes it as `partials`. The default is 60, which sounds the same as the original.

## By hand

```bash
git -C eurorack apply ../patches/rings-partials.patch      # apply
git -C eurorack apply -R ../patches/rings-partials.patch   # undo
```

After editing the submodule, store the change again:

```bash
git -C eurorack diff -- rings/dsp/part.h rings/dsp/part.cc > patches/rings-partials.patch
```
