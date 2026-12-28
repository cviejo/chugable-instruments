// Compiles the firmware's modulator with one safe table lookup.
//
// Hot inputs, or the internal triangle with FM on it, push the fold algorithm far outside its
// table. The hardware reads whatever is next in flash, here it crashes. The function below hides
// stmlib's from the code included after it.

#include "stmlib/dsp/dsp.h"
#include "warps/resources.h"

#include <algorithm>

namespace warps {

static inline float Interpolate(const float* table, float index, float size) {
	const float* fold_center = lut_bipolar_fold + 2048;

	if (table == fold_center) {
		index = std::min(std::max(index, -2048.0f / size), 2047.0f / size);
	}
	return stmlib::Interpolate(table, index, size);
}

}  // namespace warps

#include "warps/dsp/modulator.cc"
