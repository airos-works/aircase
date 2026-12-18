/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "ImageTools.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace aircase {


void
ToGray(const uint8_t* bgrx, int width, int height, int bytesPerRow, int step,
	GrayImage& out)
{
	if (step < 1)
		step = 1;
	int w = width / step, h = height / step;
	out.SetSize(w, h);
	for (int y = 0; y < h; y++) {
		const uint8_t* row = bgrx + (size_t)(y * step) * bytesPerRow;
		uint8_t* target = &out.pixels[(size_t)y * w];
		for (int x = 0; x < w; x++) {
			int b = 0, g = 0, r = 0;
			if (step == 1) {
				const uint8_t* p = row + x * 4;
				b = p[0]; g = p[1]; r = p[2];
			} else {
				// Average a 2x2 block of the step: less aliasing for free.
				const uint8_t* p = row + x * step * 4;
				const uint8_t* q = p + (y * step + 1 < height ? bytesPerRow : 0);
				int dx = x * step + 1 < width ? 4 : 0;
				b = (p[0] + p[dx] + q[0] + q[dx]) >> 2;
				g = (p[1] + p[dx + 1] + q[1] + q[dx + 1]) >> 2;
				r = (p[2] + p[dx + 2] + q[2] + q[dx + 2]) >> 2;
			}
			target[x] = (uint8_t)((r * 77 + g * 150 + b * 29) >> 8);
		}
	}
}


void
ToGray(const ColorImage& image, GrayImage& out)
{
	ToGray(image.pixels.data(), image.width, image.height, image.width * 4, 1,
		out);
}


double
Sharpness(const GrayImage& image)
{
	if (image.width < 8 || image.height < 8)
		return 0;
	// The middle 80%: edges of the frame are often the user's fingers.
	int x0 = std::max(1, image.width / 10), x1 = image.width - x0;
	int y0 = std::max(1, image.height / 10), y1 = image.height - y0;
	double sum = 0, sumSquares = 0;
	int64_t count = 0;
	for (int y = y0; y < y1; y++) {
		for (int x = x0; x < x1; x++) {
			int value = 4 * image.At(x, y) - image.At(x - 1, y)
				- image.At(x + 1, y) - image.At(x, y - 1) - image.At(x, y + 1);
			sum += value;
			sumSquares += (double)value * value;
			count++;
		}
	}
	if (count == 0)
		return 0;
	double mean = sum / count;
	return sumSquares / count - mean * mean;
}


double
Motion(const GrayImage& a, const GrayImage& b)
{
	if (a.width != b.width || a.height != b.height || !a.IsValid())
		return 255;
	int64_t total = 0;
	for (size_t i = 0; i < a.pixels.size(); i++)
		total += std::abs((int)a.pixels[i] - (int)b.pixels[i]);
	return (double)total / a.pixels.size();
}


double
Brightness(const GrayImage& image)
{
	if (!image.IsValid())
		return 0;
	int64_t total = 0;
	for (uint8_t value : image.pixels)
		total += value;
	return (double)total / image.pixels.size();
}


// #pragma mark - SteadyMeter


SteadyMeter::SteadyMeter()
	:
	fSharpnessThreshold(60),
	fMotionThreshold(5.0),
	fProgress(0),
	fBestSharpness(0),
	fFramesNeeded(18)
{
}


void
SteadyMeter::SetThresholds(double sharpness, double motion)
{
	fSharpnessThreshold = sharpness;
	fMotionThreshold = motion;
}


void
SteadyMeter::Reset()
{
	fPrevious = GrayImage();
	fProgress = 0;
	fBestSharpness = 0;
}


SteadyMeter::Reading
SteadyMeter::Add(const GrayImage& small)
{
	Reading reading;
	reading.sharpness = Sharpness(small);
	reading.motion = fPrevious.IsValid() ? Motion(small, fPrevious) : 255;
	fPrevious = small;

	// Cameras differ a lot in how sharp they can be at all: a frame counts
	// as sharp when it is near the best this session has seen, and above
	// an absolute floor that a blank wall or a blurred hand does not reach.
	fBestSharpness = std::max(fBestSharpness * 0.995, reading.sharpness);
	double needed = std::max(fSharpnessThreshold, fBestSharpness * 0.6);
	reading.clarity = std::min(1.0, reading.sharpness / needed);

	double brightness = Brightness(small);
	reading.steady = reading.sharpness >= needed
		&& reading.motion <= fMotionThreshold
		&& brightness > 25 && brightness < 245;
	if (reading.steady)
		fProgress = std::min(1.0, fProgress + 1.0 / fFramesNeeded);
	else if (reading.motion > fMotionThreshold * 3)
		fProgress = 0;		// the item was moved away: start again
	else
		fProgress = std::max(0.0, fProgress - 2.0 / fFramesNeeded);
	reading.progress = fProgress;
	return reading;
}


// #pragma mark - FrameStacker


void
FrameStacker::Reset()
{
	fSum.clear();
	fReference = GrayImage();
	fWidth = fHeight = fCount = 0;
}


bool
FrameStacker::Add(const ColorImage& frame, const GrayImage& small)
{
	if (fCount == 0) {
		fWidth = frame.width;
		fHeight = frame.height;
		fSum.assign((size_t)fWidth * fHeight * 4, 0);
		fReference = small;
	} else {
		if (frame.width != fWidth || frame.height != fHeight)
			return false;
		if (Motion(small, fReference) > 6.0)
			return false;
	}
	const uint8_t* source = frame.pixels.data();
	for (size_t i = 0; i < fSum.size(); i++)
		fSum[i] += source[i];
	fCount++;
	return true;
}


bool
FrameStacker::Result(ColorImage& out) const
{
	if (fCount == 0)
		return false;
	out.SetSize(fWidth, fHeight);
	uint32_t half = fCount / 2;
	for (size_t i = 0; i < fSum.size(); i++)
		out.pixels[i] = (uint8_t)std::min<uint32_t>(255, (fSum[i] + half) / fCount);
	// Opaque alpha in the X byte.
	for (size_t i = 3; i < out.pixels.size(); i += 4)
		out.pixels[i] = 255;
	return true;
}


// #pragma mark - geometry


void
Downscale(const GrayImage& in, int maxSide, GrayImage& out)
{
	int longest = std::max(in.width, in.height);
	if (longest <= maxSide) {
		out = in;
		return;
	}
	double scale = (double)longest / maxSide;
	int w = std::max(1, (int)(in.width / scale));
	int h = std::max(1, (int)(in.height / scale));
	out.SetSize(w, h);
	for (int y = 0; y < h; y++) {
		int sy0 = (int)(y * scale), sy1 = std::max(sy0 + 1, (int)((y + 1) * scale));
		sy1 = std::min(sy1, in.height);
		for (int x = 0; x < w; x++) {
			int sx0 = (int)(x * scale), sx1 = std::max(sx0 + 1, (int)((x + 1) * scale));
			sx1 = std::min(sx1, in.width);
			int total = 0, count = 0;
			for (int sy = sy0; sy < sy1; sy++) {
				for (int sx = sx0; sx < sx1; sx++) {
					total += in.At(sx, sy);
					count++;
				}
			}
			out.At(x, y) = (uint8_t)(count > 0 ? total / count : 0);
		}
	}
}


void
Rotate90(const GrayImage& in, GrayImage& out)
{
	out.SetSize(in.height, in.width);
	for (int y = 0; y < in.height; y++) {
		for (int x = 0; x < in.width; x++)
			out.At(in.height - 1 - y, x) = in.At(x, y);
	}
}

}	// namespace aircase
