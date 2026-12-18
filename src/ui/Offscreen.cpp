/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "Offscreen.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "Skin.h"

namespace aircase {


Offscreen::Offscreen()
	:
	fBitmap(nullptr),
	fView(nullptr),
	fWidth(0),
	fHeight(0),
	fLogicalWidth(0),
	fLogicalHeight(0),
	fDensity(1)
{
}


Offscreen::~Offscreen()
{
	if (fView != nullptr)
		skin::RegisterScaledCanvas(fView, 1);
	delete fBitmap;
}


BView*
Offscreen::Begin(int width, int height)
{
	// The canvas is made at the screen's density, its view scaled to it:
	// callers draw in coordinate units, the picture keeps every pixel.
	fDensity = skin::Density();
	fLogicalHeight = std::max(1, height);
	fLogicalWidth = std::max(1, width);
	width = (int)ceilf(fLogicalWidth * fDensity);
	height = (int)ceilf(fLogicalHeight * fDensity);
	if (fBitmap == nullptr || fBitmap->Bounds().IntegerWidth() + 1 < width
		|| fBitmap->Bounds().IntegerHeight() + 1 < height) {
		int allocW = std::max(width, fBitmap != nullptr
			? fBitmap->Bounds().IntegerWidth() + 1 : 0);
		int allocH = std::max(height, fBitmap != nullptr
			? fBitmap->Bounds().IntegerHeight() + 1 : 0);
		if (fView != nullptr)
			skin::RegisterScaledCanvas(fView, 1);
		delete fBitmap;
		BRect bounds(0, 0, allocW - 1, allocH - 1);
		fBitmap = new BBitmap(bounds, B_RGBA32, true);
		fView = new BView(bounds, "offscreen", B_FOLLOW_NONE, B_WILL_DRAW);
		fBitmap->AddChild(fView);
		skin::RegisterScaledCanvas(fView, skin::Density());
	}
	fWidth = width;
	fHeight = height;
	fBitmap->Lock();
	fView->SetDrawingMode(B_OP_COPY);
	fView->SetHighColor(0, 0, 0);
	fView->SetLowColor(255, 255, 255);
	fView->SetPenSize(1);
	fView->SetOrigin(0, 0);
	fView->SetScale(fDensity);
	fView->ConstrainClippingRegion(nullptr);
	BFont font(be_plain_font);
	fView->SetFont(&font);
	return fView;
}


void
Offscreen::_FillEdges()
{
	// The last row and column of pixels may lie partly outside what the
	// caller drew (a fractional size times the density): repeat the ones
	// before them.
	fView->Sync();
	uint8* bits = (uint8*)fBitmap->Bits();
	int32 bpr = fBitmap->BytesPerRow();
	int fullW = (int)floorf(fLogicalWidth * fDensity + 0.01f);
	int fullH = (int)floorf(fLogicalHeight * fDensity + 0.01f);
	fullW = std::max(1, std::min(fullW, fWidth));
	fullH = std::max(1, std::min(fullH, fHeight));
	for (int y = fullH; y < fHeight; y++)
		memcpy(bits + y * bpr, bits + (fullH - 1) * bpr, fWidth * 4);
	if (fullW < fWidth) {
		for (int y = 0; y < fHeight; y++) {
			uint32* row = (uint32*)(bits + y * bpr);
			for (int x = fullW; x < fWidth; x++)
				row[x] = row[fullW - 1];
		}
	}
}


BBitmap*
Offscreen::End()
{
	_FillEdges();
	BBitmap* result = new BBitmap(BRect(0, 0, fWidth - 1, fHeight - 1), B_RGBA32);
	const uint8* in = (const uint8*)fBitmap->Bits();
	uint8* out = (uint8*)result->Bits();
	int32 inRow = fBitmap->BytesPerRow(), outRow = result->BytesPerRow();
	for (int y = 0; y < fHeight; y++)
		memcpy(out + y * outRow, in + y * inRow, fWidth * 4);
	fBitmap->Unlock();
	return result;
}

void
Offscreen::Finish()
{
	_FillEdges();
	fBitmap->Unlock();
}

}	// namespace aircase
