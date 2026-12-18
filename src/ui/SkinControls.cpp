/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "SkinControls.h"

#include <PopUpMenu.h>
#include <Window.h>

#include <algorithm>
#include <cmath>

#include "Skin.h"
#include "Touch.h"

namespace aircase {

using skin::S;


// #pragma mark - SkinButton


SkinButton::SkinButton(const char* name, const char* label, BMessage* message)
	:
	BControl(name, label, message, B_WILL_DRAW | B_NAVIGABLE | B_FULL_UPDATE_ON_RESIZE),
	fPressed(false),
	fTracking(false),
	fMenu(nullptr)
{
	SetViewColor(B_TRANSPARENT_COLOR);
}


void
SkinButton::GetPreferredSize(float* width, float* height)
{
	BFont font(be_bold_font);
	font.SetSize(be_plain_font->Size() * 0.95f);
	float w = font.StringWidth(Label()) + S(22);
	if (!fGlyph.IsEmpty())
		w += S(24);
	if (Label() == nullptr || Label()[0] == '\0')
		w = S(36);
	if (width != nullptr)
		*width = ceilf(w);
	if (height != nullptr)
		*height = ceilf(S(30));
}


void
SkinButton::_DrawGlyph(BRect frame)
{
	// Drawn on the frame buffer's pixel grid: pens of whole device pixels,
	// lines centred on pixel centres, round ends, a shadow below.
	float density = skin::Density();
	auto snap = [density](float value) { return roundf(value * density) / density; };
	auto centre = [density](float value) {
		return (floorf(value * density) + 0.5f) / density;
	};
	float size = frame.Height();
	BPoint c(centre(frame.left + frame.Width() / 2),
		centre(frame.top + frame.Height() / 2));
	float pen = std::max(1.0f / density, snap(size * 0.13f));
	PushState();
	SetDrawingMode(B_OP_ALPHA);
	SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	SetLineMode(B_ROUND_CAP, B_ROUND_JOIN);
	SetPenSize(pen);
	rgb_color ink = IsEnabled() ? make_color(255, 244, 228) : make_color(170, 140, 120);
	for (int pass = 0; pass < 2; pass++) {
		BPoint o = pass == 0 ? BPoint(0, 1.0f / density) : BPoint(0, 0);
		SetHighColor(pass == 0 ? make_color(0, 0, 0, 120) : ink);
		if (fGlyph == "camera") {
			BRect body(snap(c.x - size * 0.46f), snap(c.y - size * 0.26f),
				snap(c.x + size * 0.46f), snap(c.y + size * 0.36f));
			body.OffsetBy(o);
			StrokeRoundRect(body, size * 0.12f, size * 0.12f);
			BRect bump(snap(c.x - size * 0.16f), snap(body.top - size * 0.12f),
				snap(c.x + size * 0.16f), body.top);
			FillRoundRect(bump, size * 0.04f, size * 0.04f);
			StrokeEllipse(c + BPoint(0, size * 0.05f) + o, size * 0.17f, size * 0.17f);
		} else if (fGlyph == "plus") {
			float arm = snap(size * 0.38f);
			StrokeLine(c + BPoint(-arm, 0) + o, c + BPoint(arm, 0) + o);
			StrokeLine(c + BPoint(0, -arm) + o, c + BPoint(0, arm) + o);
		} else if (fGlyph == "back") {
			StrokeLine(c + BPoint(size * 0.12f, -size * 0.34f) + o,
				c + BPoint(-size * 0.2f, 0) + o);
			StrokeLine(c + BPoint(-size * 0.2f, 0) + o,
				c + BPoint(size * 0.12f, size * 0.34f) + o);
		} else if (fGlyph == "down" || fGlyph == "up") {
			float dir = fGlyph == "down" ? 1 : -1;
			StrokeLine(c + BPoint(0, -size * 0.36f * dir) + o,
				c + BPoint(0, size * 0.36f * dir) + o);
			StrokeLine(c + BPoint(-size * 0.26f, size * 0.1f * dir) + o,
				c + BPoint(0, size * 0.36f * dir) + o);
			StrokeLine(c + BPoint(size * 0.26f, size * 0.1f * dir) + o,
				c + BPoint(0, size * 0.36f * dir) + o);
		} else if (fGlyph == "menu") {
			float half = snap(size * 0.36f);
			float gap = snap(size * 0.29f);
			for (float dy : { -gap, 0.0f, gap })
				StrokeLine(c + BPoint(-half, dy) + o, c + BPoint(half, dy) + o);
		}
	}
	PopState();
}


void
SkinButton::Draw(BRect updateRect)
{
	skin::DrawParentBackdrop(this);
	BRect bounds = Bounds();
	bool focused = IsFocus() && Window() != nullptr && Window()->IsActive();
	BString label(Label());
	if (fMenu != nullptr && !label.IsEmpty())
		label << " \xe2\x96\xbe";
	float glyphSize = std::min(S(16), bounds.Height() - S(12));
	if (!fGlyph.IsEmpty() && !label.IsEmpty()) {
		// Room for the glyph: as many spaces as it takes.
		BFont font(be_bold_font);
		font.SetSize(be_plain_font->Size() * 0.95f);
		int spaces = (int)ceilf((glyphSize + S(6)) / std::max(1.0f,
			font.StringWidth(" ")));
		label.Prepend(' ', spaces);
	}
	skin::DrawLeatherButton(this, bounds, label.String(), fPressed,
		Value() == B_CONTROL_ON, IsEnabled());
	if (!fGlyph.IsEmpty()) {
		float size = glyphSize;
		BRect glyph;
		if (Label() == nullptr || Label()[0] == '\0') {
			glyph.Set(bounds.left + (bounds.Width() - size) / 2,
				bounds.top + (bounds.Height() - size) / 2, 0, 0);
		} else {
			BFont font(be_bold_font);
			font.SetSize(be_plain_font->Size() * 0.95f);
			float textWidth = font.StringWidth(label.String());
			glyph.Set(bounds.left + (bounds.Width() - textWidth) / 2,
				bounds.top + (bounds.Height() - size) / 2, 0, 0);
		}
		glyph.right = glyph.left + size;
		glyph.bottom = glyph.top + size;
		_DrawGlyph(glyph);
	}
	if (focused) {
		SetHighColor(ui_color(B_KEYBOARD_NAVIGATION_COLOR));
		StrokeRoundRect(bounds.InsetByCopy(S(2), S(2)), S(4), S(4));
	}
}


void
SkinButton::MouseDown(BPoint where)
{
	if (!IsEnabled())
		return;
	if (fMenu != nullptr) {
		fPressed = true;
		Invalidate();
		BPoint point = ConvertToScreen(Bounds().LeftBottom() + BPoint(0, 2));
		BMenuItem* item = fMenu->Go(point, true, false,
			ConvertToScreen(Bounds()), false);
		(void)item;
		fPressed = false;
		Invalidate();
		return;
	}
	fPressed = true;
	fTracking = true;
	SetMouseEventMask(B_POINTER_EVENTS, B_LOCK_WINDOW_FOCUS);
	Invalidate();
}


void
SkinButton::MouseMoved(BPoint where, uint32 transit, const BMessage* drag)
{
	if (!fTracking)
		return;
	bool inside = Bounds().Contains(where);
	if (inside != fPressed) {
		fPressed = inside;
		Invalidate();
	}
}


void
SkinButton::MouseUp(BPoint where)
{
	if (!fTracking)
		return;
	fTracking = false;
	bool clicked = fPressed && Bounds().Contains(where);
	fPressed = false;
	Invalidate();
	if (clicked)
		Invoke();
}


void
SkinButton::KeyDown(const char* bytes, int32 count)
{
	if (count == 1 && (bytes[0] == B_SPACE || bytes[0] == B_ENTER)) {
		if (fMenu != nullptr)
			MouseDown(BPoint(0, 0));
		else
			Invoke();
		return;
	}
	BControl::KeyDown(bytes, count);
}


// #pragma mark - SkinSegmented


SkinSegmented::SkinSegmented(const char* name, BMessage* message)
	:
	BControl(name, nullptr, message, B_WILL_DRAW | B_NAVIGABLE | B_FULL_UPDATE_ON_RESIZE)
{
	SetViewColor(B_TRANSPARENT_COLOR);
}


void
SkinSegmented::AddSegment(const char* label)
{
	fLabels.push_back(label);
	Invalidate();
}


void
SkinSegmented::SetLabel(int32 index, const char* label)
{
	if (index >= 0 && index < (int32)fLabels.size()) {
		fLabels[index] = label;
		Invalidate();
	}
}


void
SkinSegmented::SetSelected(int32 index)
{
	SetValueNoUpdate(index);
	Invalidate();
}


void
SkinSegmented::GetPreferredSize(float* width, float* height)
{
	BFont font(be_bold_font);
	font.SetSize(be_plain_font->Size() * 0.95f);
	float total = 0;
	for (const BString& label : fLabels)
		total += font.StringWidth(label.String()) + S(22);
	if (width != nullptr)
		*width = ceilf(total);
	if (height != nullptr)
		*height = ceilf(S(30));
}


BRect
SkinSegmented::_SegmentFrame(int32 index) const
{
	// Widths in proportion to the labels, filling the bounds.
	BFont font(be_bold_font);
	font.SetSize(be_plain_font->Size() * 0.95f);
	float total = 0;
	std::vector<float> widths;
	for (const BString& label : fLabels) {
		widths.push_back(font.StringWidth(label.String()) + S(14));
		total += widths.back();
	}
	BRect bounds = Bounds();
	float x = bounds.left;
	for (int32 i = 0; i < (int32)widths.size(); i++) {
		float w = floorf(widths[i] / total * (bounds.Width() + 1));
		if (i == (int32)widths.size() - 1)
			w = bounds.right - x + 1;
		if (i == index)
			return BRect(x, bounds.top, x + w - 1, bounds.bottom);
		x += w;
	}
	return BRect();
}


int32
SkinSegmented::_SegmentAt(BPoint where) const
{
	for (int32 i = 0; i < (int32)fLabels.size(); i++) {
		if (_SegmentFrame(i).Contains(where))
			return i;
	}
	return -1;
}


void
SkinSegmented::Draw(BRect updateRect)
{
	skin::DrawParentBackdrop(this);
	int32 count = (int32)fLabels.size();
	for (int32 i = 0; i < count; i++) {
		skin::DrawLeatherButton(this, _SegmentFrame(i), fLabels[i].String(),
			false, Value() == i, IsEnabled(), i == 0, i == count - 1);
	}
	if (IsFocus() && Window() != nullptr && Window()->IsActive()) {
		SetHighColor(ui_color(B_KEYBOARD_NAVIGATION_COLOR));
		StrokeRoundRect(_SegmentFrame(Value()).InsetByCopy(S(2), S(2)), S(4), S(4));
	}
}


void
SkinSegmented::MouseDown(BPoint where)
{
	if (!IsEnabled())
		return;
	int32 index = _SegmentAt(where);
	if (index >= 0 && index != Value()) {
		SetValueNoUpdate(index);
		Invalidate();
		Invoke();
	}
}


void
SkinSegmented::KeyDown(const char* bytes, int32 count)
{
	if (count == 1 && (bytes[0] == B_LEFT_ARROW || bytes[0] == B_RIGHT_ARROW)) {
		int32 next = Value() + (bytes[0] == B_LEFT_ARROW ? -1 : 1);
		if (next >= 0 && next < (int32)fLabels.size()) {
			SetValueNoUpdate(next);
			Invalidate();
			Invoke();
		}
		return;
	}
	BControl::KeyDown(bytes, count);
}


// #pragma mark - SearchField


class SearchField::Field : public BTextView {
public:
	Field(SearchField* owner)
		:
		BTextView("text"),
		fOwner(owner)
	{
		SetWordWrap(false);
		DisallowChar(B_ENTER);
		DisallowChar(B_TAB);
		SetStylable(false);
	}

	void InsertText(const char* text, int32 length, int32 offset,
		const text_run_array* runs) override
	{
		BTextView::InsertText(text, length, offset, runs);
		_Changed();
	}

	void DeleteText(int32 from, int32 to) override
	{
		BTextView::DeleteText(from, to);
		_Changed();
	}

	void KeyDown(const char* bytes, int32 count) override
	{
		if (count == 1 && bytes[0] == B_ESCAPE && TextLength() > 0) {
			SetText("");
			_Changed();
			return;
		}
		if (count == 1 && bytes[0] == B_TAB) {
			// Let the window move focus.
			BView::KeyDown(bytes, count);
			return;
		}
		BTextView::KeyDown(bytes, count);
	}

	void MakeFocus(bool focus) override
	{
		BTextView::MakeFocus(focus);
		Invalidate();
	}

	void Draw(BRect updateRect) override
	{
		BTextView::Draw(updateRect);
		if (TextLength() == 0 && !IsFocus()) {
			SetHighColor(make_color(150, 140, 130));
			font_height metrics;
			be_plain_font->GetHeight(&metrics);
			BRect text = TextRect();
			DrawString("Search", BPoint(text.left, text.top + ceilf(metrics.ascent)));
		}
	}

private:
	void _Changed()
	{
		if (fOwner->fMessage != nullptr && Window() != nullptr)
			Window()->PostMessage(fOwner->fMessage);
		Invalidate();
	}

	SearchField* fOwner;
};


SearchField::SearchField(const char* name, BMessage* message)
	:
	BView(name, B_WILL_DRAW | B_FRAME_EVENTS | B_FULL_UPDATE_ON_RESIZE),
	fField(new Field(this)),
	fMessage(message)
{
	SetViewColor(B_TRANSPARENT_COLOR);
	AddChild(fField);
	// The shell's keyboard: no capitals, a Search key.
	BMobileKit::KeyboardTraits traits;
	traits.returnKey = BMobileKit::B_RETURN_SEARCH;
	traits.capitalize = BMobileKit::B_CAPITALIZE_NONE;
	traits.autocorrect = false;
	BMobileKit::SetKeyboardTraits(fField, traits);
}


SearchField::~SearchField()
{
	delete fMessage;
}


const char*
SearchField::Text() const
{
	return fField->Text();
}


void
SearchField::SetText(const char* text)
{
	fField->SetText(text);
}


void
SearchField::MakeFocus(bool focus)
{
	fField->MakeFocus(focus);
}


void
SearchField::AttachedToWindow()
{
	fField->SetViewColor(make_color(252, 250, 246));
	fField->SetLowColor(make_color(252, 250, 246));
	BFont font(be_plain_font);
	rgb_color ink = make_color(40, 30, 20);
	fField->SetFontAndColor(&font, B_FONT_ALL, &ink);
	FrameResized(Bounds().Width(), Bounds().Height());
}


void
SearchField::FrameResized(float width, float height)
{
	BRect bounds = Bounds();
	font_height metrics;
	be_plain_font->GetHeight(&metrics);
	float lineHeight = ceilf(metrics.ascent + metrics.descent);
	float top = floorf((bounds.Height() - lineHeight) / 2);
	fField->MoveTo(S(26), top);
	fField->ResizeTo(std::max(S(10), bounds.Width() - S(26) - S(12)), lineHeight);
	// A little room on the left: glyphs such as S reach past their origin.
	fField->SetTextRect(BRect(S(3), 0, fField->Bounds().Width(), lineHeight));
	Invalidate();
}


void
SearchField::Draw(BRect updateRect)
{
	skin::DrawParentBackdrop(this);
	BRect bounds = Bounds();
	float radius = bounds.Height() / 2;
	// An inset well in the leather.
	SetDrawingMode(B_OP_ALPHA);
	SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	SetHighColor(make_color(255, 230, 200, 60));
	FillRoundRect(bounds.OffsetByCopy(0, 1), radius, radius);
	SetHighColor(make_color(20, 10, 4, 200));
	FillRoundRect(bounds, radius, radius);
	BRect field = bounds.InsetByCopy(1, 1);
	field.top += 1;
	SetHighColor(make_color(252, 250, 246));
	FillRoundRect(field, radius - 1, radius - 1);
	// Magnifier.
	float size = S(10);
	BPoint center(S(13), bounds.Height() / 2 - S(1));
	SetHighColor(make_color(120, 110, 100));
	SetPenSize(std::max(1.5f, S(1.6f)));
	StrokeEllipse(center, size * 0.38f, size * 0.38f);
	StrokeLine(center + BPoint(size * 0.28f, size * 0.28f),
		center + BPoint(size * 0.6f, size * 0.6f));
	SetPenSize(1);
}


void
SearchField::MouseDown(BPoint where)
{
	fField->MakeFocus(true);
}

}	// namespace aircase
