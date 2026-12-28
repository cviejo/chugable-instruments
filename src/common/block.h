#ifndef CHUGABLE_COMMON_BLOCK_H_
#define CHUGABLE_COMMON_BLOCK_H_

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

// The Mutable Instruments code renders fixed-size blocks at a fixed sample rate. ChucK usually asks
// for one frame at a time, at whatever rate it runs. The classes below sit in between:
//
//   BlockSource     no inputs, e.g. oscillators and voices
//   BlockProcessor  inputs and outputs, adds a bit more than two blocks of latency
//
// Frames are interleaved floats. `render` is called with exactly BLOCK frames.

namespace chugable {

// Windowed sinc resampler. Push a frame at the input rate, then pull while it's ready.
// At equal rates frames pass through untouched.
template <int CHANNELS>
class Resampler {
  public:
	void Init(double in_rate, double out_rate) {
		step_ = in_rate / out_rate;
		wait_ = 1.0;
		head_ = 0;
		std::fill(&history_[0][0], &history_[0][0] + kTaps * CHANNELS, 0.0f);
		BuildKernel(std::min(1.0, out_rate / in_rate) * 0.92);
	}

	void Push(const float* frame) {
		head_ = (head_ + kTaps - 1) % kTaps;
		std::copy(frame, frame + CHANNELS, history_[head_]);
		wait_ -= 1.0;
	}

	bool ready() const { return wait_ <= 0.0; }

	void Pull(float* frame) {
		if (step_ == 1.0) {
			std::copy(history_[head_], history_[head_] + CHANNELS, frame);
		} else {
			Interpolate(std::min(-wait_, 1.0), frame);
		}
		wait_ += step_;
	}

  private:
	static const int kHalf = 24;
	static const int kTaps = 2 * kHalf + 1;
	static const int kPhases = 256;

	// One row of taps per phase, each row normalized to unity gain at DC.
	void BuildKernel(double cutoff) {
		kernel_.assign((kPhases + 1) * kTaps, 0.0f);

		for (int phase = 0; phase <= kPhases; phase++) {
			float* row = &kernel_[phase * kTaps];
			double sum = 0.0;

			for (int i = 0; i < kTaps; i++) {
				row[i] = Tap(i - double(phase) / kPhases - kHalf + 0.5, cutoff);
				sum += row[i];
			}
			for (int i = 0; i < kTaps; i++) {
				row[i] /= sum;
			}
		}
	}

	static double Tap(double x, double cutoff) {
		const double pi = 3.14159265358979323846;

		if (std::fabs(x) >= kHalf) {
			return 0.0;
		}
		const double window =
		   0.42 + 0.5 * std::cos(pi * x / kHalf) + 0.08 * std::cos(2.0 * pi * x / kHalf);
		if (std::fabs(x) < 1e-9) {
			return cutoff * window;
		}
		return std::sin(pi * cutoff * x) / (pi * x) * window;
	}

	void Interpolate(double fraction, float* frame) const {
		const double position = fraction * kPhases;
		const int phase = std::min(static_cast<int>(position), kPhases - 1);
		const float blend = position - phase;
		const float* a = &kernel_[phase * kTaps];
		const float* b = a + kTaps;

		std::fill(frame, frame + CHANNELS, 0.0f);

		for (int i = 0; i < kTaps; i++) {
			const float gain = a[i] + (b[i] - a[i]) * blend;
			const float* past = history_[(head_ + i) % kTaps];
			for (int channel = 0; channel < CHANNELS; channel++) {
				frame[channel] += past[channel] * gain;
			}
		}
	}

	double step_;
	double wait_;  // input frames missing until the next output frame
	int head_;     // newest frame in history_
	float history_[kTaps][CHANNELS];
	std::vector<float> kernel_;
};

template <int OUTS, int BLOCK>
class BlockSource {
  public:
	void Init(double host_rate, double native_rate) {
		output_.Init(native_rate, host_rate);
		next_ = BLOCK;
	}

	// render(float* out)
	template <typename Render>
	void Tick(float* out, Render render) {
		while (!output_.ready()) {
			if (next_ == BLOCK) {
				render(block_);
				next_ = 0;
			}
			output_.Push(block_ + OUTS * next_++);
		}
		output_.Pull(out);
	}

  private:
	Resampler<OUTS> output_;
	int next_;
	float block_[BLOCK * OUTS];
};

template <int INS, int OUTS, int BLOCK>
class BlockProcessor {
  public:
	void Init(double host_rate, double native_rate) {
		input_.Init(host_rate, native_rate);
		output_.Init(native_rate, host_rate);
		filled_ = 0;
		read_ = 0;
		queued_ = BLOCK + kMargin;
		std::fill(queue_, queue_ + kQueue * OUTS, 0.0f);
	}

	// render(const float* in, float* out)
	template <typename Render>
	void Tick(const float* in, float* out, Render render) {
		input_.Push(in);

		while (input_.ready()) {
			input_.Pull(in_block_ + INS * filled_++);
			if (filled_ == BLOCK) {
				render(static_cast<const float*>(in_block_), out_block_);
				Enqueue();
				filled_ = 0;
			}
		}

		while (!output_.ready()) {
			output_.Push(queue_ + OUTS * read_);
			read_ = (read_ + 1) % kQueue;
			queued_--;
		}
		output_.Pull(out);
	}

  private:
	// Native frames needed per host frame can be ahead of the ones produced by a few.
	static const int kMargin = 8;
	static const int kQueue = 2 * BLOCK + 4 * kMargin;

	void Enqueue() {
		for (int i = 0; i < BLOCK; i++) {
			const int write = (read_ + queued_ + i) % kQueue;
			std::copy(out_block_ + OUTS * i, out_block_ + OUTS * (i + 1), queue_ + OUTS * write);
		}
		queued_ += BLOCK;
	}

	Resampler<INS> input_;
	Resampler<OUTS> output_;
	int filled_;
	int read_;
	int queued_;
	float in_block_[BLOCK * INS];
	float out_block_[BLOCK * OUTS];
	float queue_[kQueue * OUTS];
};

}  // namespace chugable

#endif  // CHUGABLE_COMMON_BLOCK_H_
