/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// Controls drawn in the skin's leather: a button, a segmented control and
// a search field. They behave like their Interface Kit cousins (messages,
// keyboard focus, B_NAVIGABLE) but look like the rest of the case.
#pragma once

#include <Control.h>
#include <String.h>
#include <TextView.h>

#include <vector>

class BPopUpMenu;

namespace aircase {

class SkinButton : public BControl {
public:
	SkinButton(const char* name, const char* label, BMessage* message);

	void Draw(BRect updateRect) override;
	void MouseDown(BPoint where) override;
	void MouseUp(BPoint where) override;
	void MouseMoved(BPoint where, uint32 transit, const BMessage* drag) override;
	void KeyDown(const char* bytes, int32 count) override;
	void GetPreferredSize(float* width, float* height) override;

	// A menu that pops up under the button instead of sending the message.
	void SetMenu(BPopUpMenu* menu) { fMenu = menu; }
	// A small glyph drawn before the label: "camera", "plus", "back", "sort".
	void SetGlyph(const char* glyph) { fGlyph = glyph; Invalidate(); }

private:
	void _DrawGlyph(BRect frame);

	bool fPressed;
	bool fTracking;
	BPopUpMenu* fMenu;
	BString fGlyph;
};


class SkinSegmented : public BControl {
public:
	SkinSegmented(const char* name, BMessage* message);

	void AddSegment(const char* label);
	void SetLabel(int32 index, const char* label);
	void SetSelected(int32 index);
	int32 Selected() const { return Value(); }

	void Draw(BRect updateRect) override;
	void MouseDown(BPoint where) override;
	void KeyDown(const char* bytes, int32 count) override;
	void GetPreferredSize(float* width, float* height) override;

private:
	int32 _SegmentAt(BPoint where) const;
	BRect _SegmentFrame(int32 index) const;

	std::vector<BString> fLabels;
};


// A rounded white field with a magnifier; sends its message (to the
// window) on every change.
class SearchField : public BView {
public:
	SearchField(const char* name, BMessage* message);
	~SearchField() override;

	const char* Text() const;
	void SetText(const char* text);
	void MakeFocus(bool focus = true) override;

	void Draw(BRect updateRect) override;
	void FrameResized(float width, float height) override;
	void AttachedToWindow() override;
	void MouseDown(BPoint where) override;

private:
	class Field;

	Field* fField;
	BMessage* fMessage;
};

}	// namespace aircase
