/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "Skin.h"

#include <GradientLinear.h>
#include <Screen.h>
#include <Shape.h>
#include <Region.h>
#include <View.h>

#include <map>
#include <mutex>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <dlfcn.h>

#include "core/Model.h"
#include "core/Textures.h"

namespace aircase {
namespace skin {

float Density();

namespace {

BBitmap*
ToBitmap(const Texture& texture)
{
	BBitmap* bitmap = new BBitmap(BRect(0, 0, texture.width - 1,
		texture.height - 1), B_RGBA32);
	uint8* bits = (uint8*)bitmap->Bits();
	int32 bpr = bitmap->BytesPerRow();
	for (int y = 0; y < texture.height; y++)
		memcpy(bits + y * bpr, &texture.pixels[(size_t)y * texture.width * 4],
			texture.width * 4);
	return bitmap;
}


uint32
HashString(const char* text)
{
	uint32 hash = 2166136261u;
	for (const char* p = text; p != nullptr && *p != '\0'; p++)
		hash = (hash ^ (uint8)*p) * 16777619u;
	return hash;
}


rgb_color
FromHsv(float hue, float saturation, float value)
{
	float h = fmodf(hue, 1.0f) * 6;
	int i = (int)h;
	float f = h - i;
	float p = value * (1 - saturation), q = value * (1 - saturation * f);
	float t = value * (1 - saturation * (1 - f));
	float r, g, b;
	switch (i) {
		case 0: r = value; g = t; b = p; break;
		case 1: r = q; g = value; b = p; break;
		case 2: r = p; g = value; b = t; break;
		case 3: r = p; g = q; b = value; break;
		case 4: r = t; g = p; b = value; break;
		default: r = value; g = p; b = q; break;
	}
	return make_color((uint8)(r * 255), (uint8)(g * 255), (uint8)(b * 255));
}

int
Dense(int logical)
{
	return (int)roundf(logical * Density());
}

}	// namespace


namespace {

std::mutex sCanvasLock;
std::map<const BView*, float> sCanvases;

}	// namespace


void
RegisterScaledCanvas(BView* view, float scale)
{
	std::lock_guard<std::mutex> lock(sCanvasLock);
	if (scale <= 1.0f)
		sCanvases.erase(view);
	else
		sCanvases[view] = scale;
}


float
CanvasScale(const BView* view)
{
	std::lock_guard<std::mutex> lock(sCanvasLock);
	auto found = sCanvases.find(view);
	return found != sCanvases.end() ? found->second : 1.0f;
}


// The shape in a state of its own that carries the canvas's scale (and
// none for the other primitives, which never see it).
template<typename Draw>
static void
WithShapeScale(BView* view, Draw draw)
{
	float scale = CanvasScale(view);
	if (scale <= 1.0f) {
		draw();
		return;
	}
	view->PushState();
	view->SetScale(scale);
	draw();
	view->PopState();
}


void
FillShape(BView* view, BShape* shape)
{
	WithShapeScale(view, [&] { view->FillShape(shape); });
}


void
FillShape(BView* view, BShape* shape, const BGradient& gradient)
{
	WithShapeScale(view, [&] { view->FillShape(shape, gradient); });
}


void
StrokeShape(BView* view, BShape* shape)
{
	WithShapeScale(view, [&] { view->StrokeShape(shape); });
}


static bool sTouch = false;


void
SetTouch(bool touch)
{
	sTouch = touch;
}


bool
IsTouch()
{
	return sTouch;
}


float
TouchSize(float size)
{
	// TargetSize(): 3.75 times the plain font's size.
	return sTouch ? std::max(size, ceilf(be_plain_font->Size() * 3.75f)) : size;
}


float
Density()
{
	static float density = [] {
		// BScreen::DeviceScale() came with air/OS's scaled desktops; Haiku
		// and older air/OS releases do not have it.
		typedef float (*DeviceScaleFunction)(BScreen*);
		DeviceScaleFunction function = (DeviceScaleFunction)dlsym(RTLD_DEFAULT,
			"_ZN7BScreen11DeviceScaleEv");
		if (function == nullptr)
			return 1.0f;
		BScreen screen;
		float value = screen.IsValid() ? function(&screen) : 1.0f;
		return std::clamp(value, 1.0f, 4.0f);
	}();
	return density;
}


void
DrawDense(BView* view, const BBitmap* bitmap, BRect source, BRect destination,
	bool onScreen)
{
	if (bitmap == nullptr)
		return;
	view->DrawBitmap(bitmap, source, destination,
		onScreen && Density() > 1 ? B_DEVICE_PIXEL_BITMAP : 0);
}


void
DrawDense(BView* view, const BBitmap* bitmap, BPoint where, bool onScreen)
{
	if (bitmap == nullptr)
		return;
	BRect bounds = bitmap->Bounds();
	float density = Density();
	BRect destination(where.x, where.y,
		where.x + (bounds.Width() + 1) / density - 1,
		where.y + (bounds.Height() + 1) / density - 1);
	DrawDense(view, bitmap, bounds, destination, onScreen);
}


void
DrawParentBackdrop(BView* child)
{
	Backdrop* backdrop = dynamic_cast<Backdrop*>(child->Parent());
	if (backdrop == nullptr)
		return;
	BRect frame = child->Frame();
	child->PushState();
	child->SetOrigin(-frame.left, -frame.top);
	backdrop->DrawBackdrop(child, frame);
	child->PopState();
}


float
Scale()
{
	static float scale = std::max(1.0f, be_plain_font->Size() / 12.0f);
	return scale;
}


BBitmap*
WoodBack()
{
	static BBitmap* bitmap = nullptr;
	if (bitmap == nullptr) {
		Texture texture;
		MakeWoodBack(texture, Dense(512), Dense(512));
		bitmap = ToBitmap(texture);
	}
	return bitmap;
}


BBitmap*
WoodPlank()
{
	static BBitmap* bitmap = nullptr;
	if (bitmap == nullptr) {
		Texture texture;
		MakeWoodPlank(texture, Dense(512), Dense(64));
		bitmap = ToBitmap(texture);
	}
	return bitmap;
}


BBitmap*
Leather()
{
	static BBitmap* bitmap = nullptr;
	if (bitmap == nullptr) {
		Texture texture;
		MakeLeather(texture, Dense(256), Dense(256));
		bitmap = ToBitmap(texture);
	}
	return bitmap;
}


BBitmap*
Paper()
{
	static BBitmap* bitmap = nullptr;
	if (bitmap == nullptr) {
		Texture texture;
		MakePaper(texture, Dense(256), Dense(256));
		bitmap = ToBitmap(texture);
	}
	return bitmap;
}


BBitmap*
Linen()
{
	static BBitmap* bitmap = nullptr;
	if (bitmap == nullptr) {
		Texture texture;
		MakeLinen(texture, Dense(256), Dense(256));
		bitmap = ToBitmap(texture);
	}
	return bitmap;
}


void
FillTiled(BView* view, BRect rect, BBitmap* texture, BPoint origin, bool blend)
{
	if (texture == nullptr || !rect.IsValid())
		return;
	// Textures are made at Density(): a tile covers fewer units.
	BRect bounds = texture->Bounds();
	float tw = roundf((bounds.Width() + 1) / Density());
	float th = roundf((bounds.Height() + 1) / Density());
	// The first tile at or before the rect's top left, aligned to origin.
	float startX = origin.x + floorf((rect.left - origin.x) / tw) * tw;
	float startY = origin.y + floorf((rect.top - origin.y) / th) * th;
	view->PushState();
	BRegion clip(rect);
	view->ConstrainClippingRegion(&clip);
	if (!blend)
		view->SetDrawingMode(B_OP_COPY);
	for (float y = startY; y <= rect.bottom; y += th) {
		for (float x = startX; x <= rect.right; x += tw)
			view->DrawBitmap(texture, bounds, BRect(x, y, x + tw - 1, y + th - 1));
	}
	view->PopState();
}


rgb_color
Mix(rgb_color a, rgb_color b, float amount)
{
	amount = std::clamp(amount, 0.0f, 1.0f);
	return make_color((uint8)(a.red + (b.red - a.red) * amount),
		(uint8)(a.green + (b.green - a.green) * amount),
		(uint8)(a.blue + (b.blue - a.blue) * amount),
		(uint8)(a.alpha + (b.alpha - a.alpha) * amount));
}


rgb_color
Shade(rgb_color color, float amount)
{
	auto channel = [amount](uint8 value) {
		return (uint8)std::clamp(value * amount, 0.0f, 255.0f);
	};
	return make_color(channel(color.red), channel(color.green),
		channel(color.blue), color.alpha);
}


rgb_color
WithAlpha(rgb_color color, uint8 alpha)
{
	color.alpha = alpha;
	return color;
}


void
FillGradient(BView* view, BRect rect, rgb_color top, rgb_color bottom,
	float radius)
{
	BGradientLinear gradient(rect.LeftTop(), rect.LeftBottom());
	gradient.AddColor(top, 0);
	gradient.AddColor(bottom, 255);
	view->PushState();
	if (top.alpha < 255 || bottom.alpha < 255) {
		view->SetDrawingMode(B_OP_ALPHA);
		view->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	}
	if (radius > 0)
		view->FillRoundRect(rect, radius, radius, gradient);
	else
		view->FillRect(rect, gradient);
	view->PopState();
}


void
DrawSoftShadow(BView* view, BRect rect, float radius, float spread,
	uint8 alpha, BPoint offset)
{
	view->PushState();
	view->SetDrawingMode(B_OP_ALPHA);
	view->SetBlendingMode(B_CONSTANT_ALPHA, B_ALPHA_OVERLAY);
	rect.OffsetBy(offset);
	int steps = std::max(3, (int)spread);
	for (int i = steps; i >= 1; i--) {
		float grow = spread * i / steps;
		float fraction = 1.0f - (float)i / (steps + 1);
		view->SetHighColor(make_color(0, 0, 0,
			(uint8)(alpha * fraction * fraction / steps * 3.0f)));
		BRect r = rect.InsetByCopy(-grow, -grow);
		view->FillRoundRect(r, radius + grow, radius + grow);
	}
	view->PopState();
}


void
DrawEmbossedString(BView* view, const char* text, BPoint where,
	rgb_color color, rgb_color emboss)
{
	view->PushState();
	view->SetDrawingMode(B_OP_ALPHA);
	view->SetBlendingMode(B_CONSTANT_ALPHA, B_ALPHA_OVERLAY);
	view->SetHighColor(emboss);
	float offset = std::max(1.0f, floorf(Scale()));
	// Light surfaces get a light shadow below; dark ones a dark one above.
	bool light = emboss.red + emboss.green + emboss.blue > 384;
	view->DrawString(text, where + BPoint(0, light ? offset : -offset));
	view->SetHighColor(color);
	view->DrawString(text, where);
	view->PopState();
}


int
WrapText(const BFont& font, const char* text, float width, int maxLines,
	BString* lines)
{
	if (text == nullptr || maxLines <= 0)
		return 0;
	int count = 0;
	const char* p = text;
	while (*p != '\0' && count < maxLines) {
		// A hard line break ends a line.
		const char* end = p;
		const char* lastSpace = nullptr;
		BString line;
		while (*end != '\0' && *end != '\n') {
			// Advance one UTF-8 character.
			const char* next = end + 1;
			while ((*next & 0xc0) == 0x80)
				next++;
			BString candidate(p, next - p);
			if (font.StringWidth(candidate.String()) > width && end != p)
				break;
			if (*end == ' ')
				lastSpace = end;
			end = next;
		}
		const char* lineEnd = end;
		const char* nextStart = end;
		if (*end != '\0' && *end != '\n' && lastSpace != nullptr) {
			lineEnd = lastSpace;
			nextStart = lastSpace + 1;
		} else if (*end == '\n')
			nextStart = end + 1;
		line.SetTo(p, lineEnd - p);
		count++;
		if (count == maxLines && *nextStart != '\0') {
			BString rest(p);
			rest.ReplaceAll('\n', ' ');
			font.TruncateString(&rest, B_TRUNCATE_END, width);
			line = rest;
		}
		lines[count - 1] = line;
		p = nextStart;
		if (p == end && *p != '\0' && *p != '\n' && lineEnd == end) {
			// Nothing fitted (a very narrow width): force progress.
			p++;
		}
	}
	return count;
}


float
DrawWrapped(BView* view, const char* text, BRect frame, int maxLines,
	float lineSpacing)
{
	BFont font;
	view->GetFont(&font);
	font_height metrics;
	font.GetHeight(&metrics);
	float lineHeight = ceilf((metrics.ascent + metrics.descent + metrics.leading)
		* lineSpacing);
	float y = frame.top + metrics.ascent;
	// Paragraph by paragraph, so long texts do not need one huge array.
	BString all(text);
	int32 start = 0;
	int drawn = 0;
	while (start <= all.Length() && drawn < maxLines) {
		int32 newline = all.FindFirst('\n', start);
		BString paragraph;
		all.CopyInto(paragraph, start, (newline < 0 ? all.Length() : newline) - start);
		start = newline < 0 ? all.Length() + 1 : newline + 1;
		if (paragraph.IsEmpty()) {
			y += lineHeight * 0.5f;
			continue;
		}
		int budget = std::min(maxLines - drawn, 400);
		BString* lines = new BString[budget];
		int count = WrapText(font, paragraph.String(), frame.Width(), budget, lines);
		for (int i = 0; i < count; i++) {
			if (y - metrics.ascent > frame.bottom)
				break;
			view->DrawString(lines[i].String(), BPoint(frame.left, y));
			y += lineHeight;
			drawn++;
		}
		delete[] lines;
	}
	return y - metrics.ascent;
}


BFont
SerifFont(float size, uint16 face)
{
	static const char* kFamilies[] = { "Noto Serif", "Noto Serif Display",
		"DejaVu Serif", "Liberation Serif", "Bitstream Charter", nullptr };
	static BString chosen;
	static bool searched = false;
	if (!searched) {
		searched = true;
		int32 count = count_font_families();
		for (int i = 0; kFamilies[i] != nullptr && chosen.IsEmpty(); i++) {
			for (int32 f = 0; f < count; f++) {
				font_family family;
				uint32 flags;
				if (get_font_family(f, &family, &flags) == B_OK
					&& strcmp(family, kFamilies[i]) == 0) {
					chosen = family;
					break;
				}
			}
		}
	}
	BFont font(be_plain_font);
	if (!chosen.IsEmpty())
		font.SetFamilyAndFace(chosen.String(), face);
	else
		font.SetFace(face);
	font.SetSize(size);
	return font;
}


void
DrawShelf(BView* view, BRect plank)
{
	// plank: the full height of the shelf (top surface + front lip).
	float s = Scale();
	float topHeight = floorf(plank.Height() * 0.38f);
	BRect top(plank.left, plank.top, plank.right, plank.top + topHeight);
	BRect lip(plank.left, top.bottom + 1, plank.right, plank.bottom);

	// The shadow the shelf casts on the back panel below it.
	view->PushState();
	view->SetDrawingMode(B_OP_ALPHA);
	view->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	BRect shadow(plank.left, plank.bottom + 1, plank.right,
		plank.bottom + S(22));
	BGradientLinear gradient(shadow.LeftTop(), shadow.LeftBottom());
	gradient.AddColor(make_color(40, 20, 5, 150), 0);
	gradient.AddColor(make_color(40, 20, 5, 0), 255);
	view->FillRect(shadow, gradient);
	view->PopState();

	// Top surface: the plank texture seen at an angle, darker at the back.
	FillTiled(view, top, WoodPlank(), BPoint(0, top.top));
	view->PushState();
	view->SetDrawingMode(B_OP_ALPHA);
	view->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	BGradientLinear depth(top.LeftTop(), top.LeftBottom());
	depth.AddColor(make_color(30, 15, 0, 120), 0);
	depth.AddColor(make_color(30, 15, 0, 0), 255);
	view->FillRect(top, depth);

	// The lip: lighter, lit from above, a highlight along its top edge.
	FillTiled(view, lip, WoodPlank(), BPoint(37, lip.top));
	BGradientLinear light(lip.LeftTop(), lip.LeftBottom());
	light.AddColor(make_color(255, 240, 210, 70), 0);
	light.AddColor(make_color(60, 30, 5, 90), 255);
	view->FillRect(lip, light);
	view->SetHighColor(make_color(255, 245, 225, 170));
	view->StrokeLine(lip.LeftTop(), lip.RightTop());
	view->SetHighColor(make_color(60, 30, 5, 160));
	view->StrokeLine(lip.LeftBottom(), lip.RightBottom());
	view->SetHighColor(make_color(90, 50, 15, 120));
	view->StrokeLine(BPoint(top.left, top.bottom), BPoint(top.right, top.bottom));
	view->PopState();
	(void)s;
}


void
DrawBrassPlate(BView* view, BRect frame, const char* text)
{
	float radius = S(3);
	DrawSoftShadow(view, frame, radius, S(2), 90, BPoint(0, S(1)));
	BGradientLinear gradient(frame.LeftTop(), frame.LeftBottom());
	gradient.AddColor(make_color(246, 222, 150), 0);
	gradient.AddColor(make_color(206, 166, 82), 110);
	gradient.AddColor(make_color(176, 132, 56), 200);
	gradient.AddColor(make_color(214, 178, 96), 255);
	view->FillRoundRect(frame, radius, radius, gradient);
	view->SetHighColor(make_color(120, 84, 30));
	view->StrokeRoundRect(frame, radius, radius);
	view->SetHighColor(make_color(255, 245, 200, 255));
	view->StrokeLine(frame.LeftTop() + BPoint(radius, 1),
		frame.RightTop() + BPoint(-radius, 1));
	// Two screws.
	float screw = S(2.5f);
	for (float x : { frame.left + S(6), frame.right - S(6) }) {
		BPoint center(x, frame.top + frame.Height() / 2);
		view->SetHighColor(make_color(140, 100, 40));
		view->FillEllipse(center, screw, screw);
		view->SetHighColor(make_color(250, 230, 170));
		view->StrokeLine(center + BPoint(-screw * 0.7f, -screw * 0.2f),
			center + BPoint(screw * 0.7f, screw * 0.2f));
	}
	BFont font(be_bold_font);
	font.SetSize(std::min(be_plain_font->Size() * 0.92f, frame.Height() * 0.62f));
	view->SetFont(&font);
	font_height metrics;
	font.GetHeight(&metrics);
	BString label(text);
	font.TruncateString(&label, B_TRUNCATE_END, frame.Width() - S(22));
	float width = font.StringWidth(label.String());
	BPoint where(frame.left + (frame.Width() - width) / 2,
		frame.top + (frame.Height() + metrics.ascent - metrics.descent) / 2);
	DrawEmbossedString(view, label.String(), where, make_color(78, 52, 14),
		make_color(255, 240, 190, 200));
}


void
DrawBarberPole(BView* view, BRect bar, float phase)
{
	float radius = floorf(bar.Height() / 2);
	view->PushState();
	view->SetDrawingMode(B_OP_ALPHA);
	view->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	// Sunk into the cover a little: a shadow above, a highlight below.
	view->SetHighColor(make_color(0, 0, 0, 110));
	BRect sunk = bar.InsetByCopy(-S(1), -S(1));
	float sunkRadius = sunk.Height() / 2;
	view->FillRect(BRect(sunk.left + sunkRadius, sunk.top,
		sunk.right - sunkRadius, sunk.bottom));
	view->FillArc(BRect(sunk.left, sunk.top, sunk.left + 2 * sunkRadius,
		sunk.bottom), 90, 180);
	view->FillArc(BRect(sunk.right - 2 * sunkRadius, sunk.top, sunk.right,
		sunk.bottom), 270, 180);
	view->SetHighColor(make_color(255, 255, 255, 60));
	view->StrokeLine(BPoint(bar.left + radius, bar.bottom + S(1)),
		BPoint(bar.right - radius, bar.bottom + S(1)));

	// The rounded track as a region, a row at a time.
	BRegion track;
	float middle = (bar.top + bar.bottom) / 2;
	for (float y = bar.top; y <= bar.bottom; y++) {
		float dy = std::min(radius, fabsf(y + 0.5f - middle - 0.5f));
		float indent = radius - sqrtf(std::max(0.0f, radius * radius - dy * dy));
		track.Include(BRect(roundf(bar.left + indent), y,
			roundf(bar.right - indent), y));
	}
	view->PushState();
	view->ConstrainClippingRegion(&track);
	view->SetHighColor(make_color(246, 234, 206));
	view->FillRect(bar);
	// Stripes leaning right, a stripe and a gap per period.
	float stripe = std::max(S(4), bar.Height() * 0.8f);
	float period = stripe * 2;
	float lean = bar.Height();
	float offset = fmodf(phase, 1.0f) * period;
	view->SetHighColor(make_color(196, 132, 62));
	for (float x = bar.left - lean - period + offset; x < bar.right + period;
			x += period) {
		BPoint points[4] = {
			BPoint(x + lean, bar.top), BPoint(x + lean + stripe, bar.top),
			BPoint(x + stripe, bar.bottom + 1), BPoint(x, bar.bottom + 1) };
		view->FillPolygon(points, 4);
	}
	// Gloss on the upper half, shade at the bottom.
	BRect upper(bar.left, bar.top, bar.right, bar.top + bar.Height() / 2);
	BGradientLinear gloss(upper.LeftTop(), upper.LeftBottom());
	gloss.AddColor(make_color(255, 255, 255, 150), 0);
	gloss.AddColor(make_color(255, 255, 255, 30), 255);
	view->FillRect(upper, gloss);
	BRect lower(bar.left, bar.top + bar.Height() * 0.6f, bar.right, bar.bottom);
	BGradientLinear shade(lower.LeftTop(), lower.LeftBottom());
	shade.AddColor(make_color(90, 50, 10, 0), 0);
	shade.AddColor(make_color(90, 50, 10, 70), 255);
	view->FillRect(lower, shade);
	view->PopState();

	// The rim (StrokeRoundRect fills its corners at this radius).
	view->SetHighColor(make_color(92, 56, 24, 220));
	view->StrokeLine(BPoint(bar.left + radius, bar.top),
		BPoint(bar.right - radius, bar.top));
	view->StrokeLine(BPoint(bar.left + radius, bar.bottom),
		BPoint(bar.right - radius, bar.bottom));
	view->StrokeArc(BRect(bar.left, bar.top, bar.left + 2 * radius, bar.bottom),
		90, 180);
	view->StrokeArc(BRect(bar.right - 2 * radius, bar.top, bar.right, bar.bottom),
		270, 180);
	view->PopState();
}


void
DrawLeatherButton(BView* view, BRect frame, const char* label, bool pressed,
	bool toggled, bool enabled, bool first, bool last)
{
	float radius = S(5);
	view->PushState();
	// Clip the rounding to the outer ends of a segmented group.
	BRect body = frame;
	if (!first)
		body.left -= radius;
	if (!last)
		body.right += radius;
	BRegion clip(frame);
	view->ConstrainClippingRegion(&clip);

	bool down = pressed || toggled;
	rgb_color topColor = down ? make_color(48, 28, 16) : make_color(132, 88, 58);
	rgb_color bottomColor = down ? make_color(78, 48, 30) : make_color(84, 50, 30);
	FillGradient(view, body, topColor, bottomColor, radius);
	view->SetDrawingMode(B_OP_ALPHA);
	view->SetBlendingMode(B_CONSTANT_ALPHA, B_ALPHA_OVERLAY);
	// Stitching-like inner highlight, dark outline.
	view->SetHighColor(down ? make_color(0, 0, 0, 90) : make_color(255, 230, 200, 70));
	view->StrokeRoundRect(body.InsetByCopy(1, 1), radius - 1, radius - 1);
	view->SetHighColor(make_color(28, 14, 6, 230));
	view->StrokeRoundRect(body, radius, radius);
	if (!first) {
		view->SetHighColor(make_color(28, 14, 6, 200));
		view->StrokeLine(frame.LeftTop(), frame.LeftBottom());
	}
	view->ConstrainClippingRegion(nullptr);

	if (label != nullptr && label[0] != '\0') {
		BFont font(be_bold_font);
		font.SetSize(be_plain_font->Size() * 0.95f);
		view->SetFont(&font);
		font_height metrics;
		font.GetHeight(&metrics);
		BString text(label);
		font.TruncateString(&text, B_TRUNCATE_END, frame.Width() - S(8));
		float width = font.StringWidth(text.String());
		BPoint where(frame.left + (frame.Width() - width) / 2,
			frame.top + (frame.Height() + metrics.ascent - metrics.descent) / 2
				+ (down ? 1 : 0));
		rgb_color color = enabled ? make_color(255, 244, 228)
			: make_color(170, 140, 120);
		DrawEmbossedString(view, text.String(), where, color,
			make_color(0, 0, 0, 160));
	}
	view->PopState();
}


BBitmap*
MakePlaceholderCover(const char* title, const char* creator, MediaType type,
	float width, float height)
{
	BRect bounds(0, 0, width - 1, height - 1);
	BBitmap* bitmap = new BBitmap(bounds, B_RGBA32, true);
	BView* view = new BView(bounds, "cover", B_FOLLOW_NONE, B_WILL_DRAW);
	bitmap->AddChild(view);
	if (!bitmap->Lock()) {
		delete bitmap;
		return nullptr;
	}
	uint32 hash = HashString(title) ^ (HashString(creator) * 31);
	float hue = (hash % 360) / 360.0f;
	rgb_color base = FromHsv(hue, 0.45f + (hash >> 9) % 30 / 100.0f,
		0.45f + (hash >> 17) % 25 / 100.0f);
	rgb_color light = Shade(base, 1.35f);
	rgb_color dark = Shade(base, 0.6f);
	FillGradient(view, bounds, light, dark);

	view->SetDrawingMode(B_OP_ALPHA);
	view->SetBlendingMode(B_CONSTANT_ALPHA, B_ALPHA_OVERLAY);
	float unit = std::min(width, height);
	if (type == MediaType::Vinyl || type == MediaType::CD
		|| type == MediaType::MiniDisc) {
		// Concentric grooves as a motif.
		BPoint center(width * 0.72f, height * 0.72f);
		for (int i = 0; i < 14; i++) {
			float r = unit * (0.08f + i * 0.04f);
			view->SetHighColor(make_color(255, 255, 255, (uint8)(28 - i)));
			view->SetPenSize(std::max(1.0f, unit / 160));
			view->StrokeEllipse(center, r, r);
		}
	} else if (type == MediaType::Book) {
		// A gilt frame.
		view->SetHighColor(make_color(240, 210, 140, 150));
		view->SetPenSize(std::max(1.0f, unit / 120));
		view->StrokeRect(bounds.InsetByCopy(unit * 0.06f, unit * 0.06f));
		view->StrokeRect(bounds.InsetByCopy(unit * 0.08f, unit * 0.08f));
	} else {
		// Tape: stripes.
		for (int i = 0; i < 3; i++) {
			view->SetHighColor(make_color(255, 255, 255, (uint8)(40 - i * 10)));
			float y = height * (0.62f + i * 0.07f);
			view->FillRect(BRect(0, y, width, y + height * 0.035f));
		}
	}
	view->SetPenSize(1);

	float margin = unit * 0.1f;
	BRect textFrame(margin, margin * 1.2f, width - margin, height * 0.62f);
	BFont titleFont = SerifFont(unit * 0.11f, B_BOLD_FACE);
	view->SetFont(&titleFont);
	view->SetHighColor(make_color(255, 252, 240));
	float y = DrawWrapped(view, title != nullptr ? title : "", textFrame, 4, 1.05f);
	BFont creatorFont(be_plain_font);
	creatorFont.SetSize(unit * 0.07f);
	view->SetFont(&creatorFont);
	view->SetHighColor(make_color(255, 245, 225, 220));
	DrawWrapped(view, creator != nullptr ? creator : "",
		BRect(margin, y + unit * 0.03f, width - margin, height - margin), 2);
	view->Sync();
	bitmap->Unlock();
	bitmap->RemoveChild(view);
	delete view;
	return bitmap;
}


rgb_color
AverageColor(const BBitmap* bitmap)
{
	if (bitmap == nullptr)
		return make_color(120, 120, 120);
	const uint8* bits = (const uint8*)bitmap->Bits();
	int32 bpr = bitmap->BytesPerRow();
	BRect bounds = bitmap->Bounds();
	int width = bounds.IntegerWidth() + 1, height = bounds.IntegerHeight() + 1;
	uint64 r = 0, g = 0, b = 0, count = 0;
	int step = std::max(1, std::min(width, height) / 32);
	for (int y = 0; y < height; y += step) {
		for (int x = 0; x < width; x += step) {
			const uint8* p = bits + y * bpr + x * 4;
			b += p[0];
			g += p[1];
			r += p[2];
			count++;
		}
	}
	if (count == 0)
		return make_color(120, 120, 120);
	return make_color((uint8)(r / count), (uint8)(g / count), (uint8)(b / count));
}

}	// namespace skin
}	// namespace aircase
