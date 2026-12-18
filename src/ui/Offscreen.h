/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// One offscreen bitmap with a view, reused to render pictures that are then
// copied into plain bitmaps (which need no offscreen window of their own).
#pragma once

#include <Bitmap.h>
#include <View.h>

namespace aircase {

class Offscreen {
public:
	Offscreen();
	~Offscreen();

	// Locks a canvas for width x height coordinate units and returns its
	// view, with its state reset and scaled to the screen's density
	// (skin::Density()). The drawing area is (0, 0, width - 1, height - 1).
	BView* Begin(int width, int height);
	// Finishes drawing and returns a new plain bitmap of the area, in frame
	// buffer pixels (draw it with skin::DrawDense()).
	BBitmap* End();
	// Finishes drawing; the canvas itself holds the picture until the next
	// Begin(): draw Area() of Canvas().
	void Finish();
	BBitmap* Canvas() const { return fBitmap; }
	// The area drawn, in the canvas's pixels.
	BRect Area() const { return BRect(0, 0, fWidth - 1, fHeight - 1); }

private:
	void _FillEdges();

	BBitmap* fBitmap;
	BView* fView;
	int fWidth;
	int fHeight;
	int fLogicalWidth;
	int fLogicalHeight;
	float fDensity;
};

}	// namespace aircase
