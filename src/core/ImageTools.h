/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// Picture analysis for the scanner, on plain buffers (portable, tested on
// Linux): grey conversion, sharpness, motion between frames, and stacking
// steady frames into one clearer picture.
#pragma once

#include <cstdint>
#include <vector>

namespace aircase {

struct GrayImage {
	int width = 0;
	int height = 0;
	std::vector<uint8_t> pixels;	// width * height, row after row

	bool IsValid() const { return width > 0 && height > 0; }
	uint8_t At(int x, int y) const { return pixels[(size_t)y * width + x]; }
	uint8_t& At(int x, int y) { return pixels[(size_t)y * width + x]; }
	void SetSize(int w, int h)
		{ width = w; height = h; pixels.assign((size_t)w * h, 0); }
};


// A B_RGB32 picture (bytes B, G, R, X).
struct ColorImage {
	int width = 0;
	int height = 0;
	std::vector<uint8_t> pixels;	// width * height * 4

	bool IsValid() const { return width > 0 && height > 0; }
	void SetSize(int w, int h)
		{ width = w; height = h; pixels.assign((size_t)w * h * 4, 0); }
};


// Luma of a BGRX buffer, every `step`th pixel in both directions.
void ToGray(const uint8_t* bgrx, int width, int height, int bytesPerRow,
	int step, GrayImage& out);
void ToGray(const ColorImage& image, GrayImage& out);

// How sharp a picture is: the variance of the Laplacian over the centre
// part (a blurred picture has few strong edges). Roughly 0 (blank or very
// blurred) to several thousand (crisp print).
double Sharpness(const GrayImage& image);

// Mean absolute difference per pixel between two pictures of the same size
// (0 = identical); a hand moving the item gives 10 and more.
double Motion(const GrayImage& a, const GrayImage& b);

// Mean brightness 0..255.
double Brightness(const GrayImage& image);


// Tracks how steady and clear the camera's view is, frame by frame, and
// fills `progress` from 0 to 1 while it stays steady and sharp: the
// scanner's "hold it there" meter.
class SteadyMeter {
public:
	struct Reading {
		double sharpness = 0;	// Sharpness() of the frame
		double motion = 0;		// Motion() against the frame before
		double clarity = 0;		// sharpness against the threshold, 0..1
		double progress = 0;	// 0..1; 1 = a clear picture is ready
		bool steady = false;	// this frame counted towards progress
	};

	SteadyMeter();

	// The thresholds, for tests and for unusually soft cameras.
	void SetThresholds(double sharpness, double motion);
	// Time to fill the meter, in frames.
	void SetFramesNeeded(int frames) { fFramesNeeded = frames; }
	void Reset();

	Reading Add(const GrayImage& small);
	double Progress() const { return fProgress; }

private:
	GrayImage fPrevious;
	double fSharpnessThreshold;
	double fMotionThreshold;
	double fProgress;
	double fBestSharpness;		// adapts to the camera's own best
	int fFramesNeeded;
};


// Averages several frames of the same scene into one with less noise.
// Frames that moved too much against the first one are left out.
class FrameStacker {
public:
	void Reset();
	// Adds a frame; returns false (and ignores it) when it is a different
	// size from the first or moved against it.
	bool Add(const ColorImage& frame, const GrayImage& small);
	int Count() const { return fCount; }
	// The average so far.
	bool Result(ColorImage& out) const;

private:
	std::vector<uint32_t> fSum;
	GrayImage fReference;
	int fWidth = 0;
	int fHeight = 0;
	int fCount = 0;
};


// Scales a grey picture to fit `maxSide` (box filter); used before decoding
// barcodes in big still pictures.
void Downscale(const GrayImage& in, int maxSide, GrayImage& out);
// Rotates by 90 degrees clockwise.
void Rotate90(const GrayImage& in, GrayImage& out);

}	// namespace aircase
