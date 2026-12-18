/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// How each kind of item looks standing on the shelf: a record in its
// sleeve, a CD in a jewel case, a cassette box, a MiniDisc case, a book.
#pragma once

#include <Bitmap.h>
#include <Rect.h>
#include <Size.h>

#include "core/Model.h"

class BView;

namespace aircase {
namespace cases {

// The size an item takes on the shelf, in pixels.
BSize ShelfSize(MediaType type, const BBitmap* cover);
// The tallest item, for the height of a shelf.
float TallestItem();

// Draws the item in `frame` (from ShelfSize), with its shadow.
void DrawItem(BView* view, BRect frame, MediaType type, const BBitmap* cover,
	bool highlighted = false);
// Where the cover art sits inside the case (the part that opens).
BRect CoverRect(MediaType type, BRect frame);

// Draws a cover picture into `rect`, filling it (cropping to keep its
// aspect), smoothly scaled.
void DrawCover(BView* view, const BBitmap* cover, BRect rect);

// Discs for the opened views: a black record with grooves and a label in
// `label` colour, or a silver CD/MiniDisc.
void DrawRecord(BView* view, BPoint center, float radius, rgb_color label);
void DrawCompactDisc(BView* view, BPoint center, float radius);

// The aspect (height / width) of an opened item's pages.
float PageAspect(MediaType type);

}	// namespace cases
}	// namespace aircase
