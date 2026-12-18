/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// The look of airCase: a wooden bookcase, a leather bar, paper pages and
// brass plates, in the manner of the old iPhone and iPad bookshelves. The
// textures are generated at start (no picture files) and drawn tiled.
#pragma once

#include <Bitmap.h>
#include <Font.h>
#include <Gradient.h>
#include <Shape.h>
#include <GraphicsDefs.h>
#include <Rect.h>
#include <String.h>

class BView;

namespace aircase {

enum class MediaType;

namespace skin {

// Pixels per design unit: 1 at a 12 point system font, more on HiDPI.
float Scale();
inline float S(float units) { return units * Scale(); }

// Frame buffer pixels per coordinate unit: 1.5 on a desktop drawn at 150%
// (BScreen::DeviceScale(), where the system has it). Offscreen pictures and
// textures are made at this density so they stay sharp; app_server would
// enlarge pictures of the logical size.
float Density();

// Under MobileShell: controls drawn a finger high (TouchSize()).
void SetTouch(bool touch);
bool IsTouch();
// `size` on the desktop, at least a finger (BMobileKit::TargetSize()) by touch.
float TouchSize(float size);

// Offscreen canvases scaled to Density() (see Offscreen). Their shapes need
// help: app_server scales a BShape by the current state's own scale only,
// not its parents', so inside PushState() a shape on such a canvas comes
// out at 1x. These draw shapes right on any view.
void RegisterScaledCanvas(BView* view, float scale);
float CanvasScale(const BView* view);	// 1 unless registered
void FillShape(BView* view, BShape* shape);
void FillShape(BView* view, BShape* shape, const BGradient& gradient);
void StrokeShape(BView* view, BShape* shape);
// Draws a picture made at Density() with its top left at `where`: one to one
// in frame buffer pixels on screen, or into another dense offscreen view.
void DrawDense(BView* view, const BBitmap* bitmap, BPoint where, bool onScreen);
void DrawDense(BView* view, const BBitmap* bitmap, BRect source, BRect destination,
	bool onScreen);

// A view whose children draw on its background (their corners show it):
// it draws its own background, in its own coordinates, into `target`.
class Backdrop {
public:
	virtual ~Backdrop() {}
	virtual void DrawBackdrop(BView* target, BRect area) = 0;
};
// Fills a child view with its parent's background, when the parent is a
// Backdrop.
void DrawParentBackdrop(BView* child);

// Textures, made on first use at Density().
BBitmap* WoodBack();		// the bookcase's back panel (vertical boards)
BBitmap* WoodPlank();		// shelves (horizontal grain)
BBitmap* Leather();			// the bar at the top
BBitmap* Paper();			// book pages
BBitmap* Linen();			// the cloth behind an open item

// With blend, the view's drawing mode is kept (to fade a texture in).
void FillTiled(BView* view, BRect rect, BBitmap* texture, BPoint origin,
	bool blend = false);

// Colours.
rgb_color Mix(rgb_color a, rgb_color b, float amount);
rgb_color Shade(rgb_color color, float amount);	// <1 darker, >1 lighter
rgb_color WithAlpha(rgb_color color, uint8 alpha);

// A vertical gradient fill of a rect or a rounded rect.
void FillGradient(BView* view, BRect rect, rgb_color top, rgb_color bottom,
	float radius = 0);
// A soft shadow: rounded rects of falling alpha around `rect`.
void DrawSoftShadow(BView* view, BRect rect, float radius, float spread,
	uint8 alpha, BPoint offset = BPoint(0, 0));

// Text with a one-pixel emboss: light below on dark surfaces (`engraved`
// false) or dark above on light ones.
void DrawEmbossedString(BView* view, const char* text, BPoint where,
	rgb_color color, rgb_color emboss);
// Wraps `text` into `width`, at most `maxLines` lines (the last ends in an
// ellipsis when cut). Returns the lines.
int WrapText(const BFont& font, const char* text, float width, int maxLines,
	BString* lines);
// Draws wrapped text from `top`; returns the y below the last line.
float DrawWrapped(BView* view, const char* text, BRect frame, int maxLines = 1000,
	float lineSpacing = 1.15f);

// A serif face for pages (Noto Serif, DejaVu Serif...), else the plain font.
BFont SerifFont(float size, uint16 face = B_REGULAR_FACE);

// Bookcase parts.
void DrawShelf(BView* view, BRect plank);		// plank and its lip and shadow
void DrawBrassPlate(BView* view, BRect frame, const char* text);
// A leather-look push button (`pressed`, `toggled` light it differently).
void DrawLeatherButton(BView* view, BRect frame, const char* label,
	bool pressed, bool toggled, bool enabled = true, bool first = true,
	bool last = true);

// An indeterminate progress bar: a rounded, glossy track with cream and
// caramel stripes; `phase` (0..1) moves the stripes along by one period.
// For on-screen views (it constrains the clipping region).
void DrawBarberPole(BView* view, BRect bar, float phase);

// A stand-in cover when there is no picture: colour from the title, title
// and creator in big letters. Size is the bitmap's.
BBitmap* MakePlaceholderCover(const char* title, const char* creator,
	MediaType type, float width, float height);

// The average colour of a bitmap (for record labels, page tints).
rgb_color AverageColor(const BBitmap* bitmap);

}	// namespace skin
}	// namespace aircase
