/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// The two pages of an opened item. The left one shows the cover and who
// made it (artist or author, from Wikipedia or Open Library); the right one
// has bookmarks for the track list (or contents), the details, and the
// user's own notes, which are edited in place.
//
// A page draws itself through DrawContent(target), so the opening and
// closing animations can render exactly what the live page shows into a
// bitmap.
#pragma once

#include <MessageRunner.h>
#include <String.h>
#include <View.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/Model.h"

class BMenuField;
class BPopUpMenu;
class BTextControl;
class BTextView;

namespace aircase {

class App;

enum class PageSide { Left, Right };

enum PageTab {
	kTabTracks = 0,
	kTabDetails,
	kTabNotes,
	kTabCount
};

class PageView : public BView {
public:
	PageView(App& app, PageSide side, const MediaItem& item, BBitmap* cover);
	~PageView() override;

	void SetItem(const MediaItem& item, BBitmap* cover);
	// When it was listened to or read changed (keeps what is being typed).
	void SetPlayed(const std::vector<int64_t>& played);
	void SetCover(BBitmap* cover);
	void ImageLoaded(const std::string& path);
	void SetTab(int32 tab);
	int32 Tab() const { return fTab; }
	// On a phone one page shows at a time: a button in its corner (and a
	// sideways swipe) turns to the other. An empty label: none.
	void SetTurn(const std::string& label, int32 page);
	// The touch sizes changed (skin::IsTouch()).
	void TouchChanged();
	void ScrollBy(float delta);
	float ScrollPosition() const { return fScroll; }

	// Draws the page into any view at (0, 0) - (width, height).
	void DrawContent(BView* target, BRect bounds);
	// The paper, colour band and gutter only (for backs of turning pages).
	// The paper alone (texture, stock tint, gutter shade).
	static void DrawPaperSurface(BView* target, BRect bounds, PageSide side,
		MediaType type);
	static float BandHeight();
	static void DrawPaper(BView* target, BRect bounds, PageSide side,
		MediaType type, rgb_color accent);

	void AttachedToWindow() override;
	void DetachedFromWindow() override;
	void Draw(BRect updateRect) override;
	void FrameResized(float width, float height) override;
	void MouseDown(BPoint where) override;
	void MouseMoved(BPoint where, uint32 transit, const BMessage* drag) override;
	void MouseUp(BPoint where) override;
	void MessageReceived(BMessage* message) override;

private:
	struct HitArea {
		BRect rect;					// content coordinates (scrolled)
		std::function<void()> action;
	};

	float _DrawLeft(BView* target, BRect bounds, float top);
	float _DrawPlayed(BView* target, BRect bounds, float top);
	float _DrawTracks(BView* target, BRect bounds, float top);
	float _DrawDetails(BView* target, BRect bounds, float top);
	float _DrawNotes(BView* target, BRect bounds, float top);
	void _DrawTabs(BView* target, BRect bounds);
	BRect _ContentFrame(BRect bounds) const;
	float _Heading(BView* target, const char* text, BRect frame, float y);
	void _AddLink(BRect rect, const std::string& url);
	void _EditField(const char* field, const std::string& value);
	void _BuildControls();
	void _RemoveControls();
	void _LayoutControls();
	void _SyncControls();

	App& fApp;
	PageSide fSide;
	MediaItem fItem;
	BBitmap* fCover;
	rgb_color fAccent;
	int32 fTab;
	float fScroll;
	float fContentHeight;
	std::vector<HitArea> fHits;
	bool fRecordHits;
	std::string fTurnLabel;
	int32 fTurnPage;
	float fSwipeX;
	float fSwipeY;

	// Dragging to scroll.
	bool fMouseDown;
	bool fDragging;
	BPoint fDownPoint;
	float fDownScroll;

	// The notes tab's controls (live page only).
	BPopUpMenu* fTypeMenu;
	BMenuField* fTypeField;
	BPopUpMenu* fConditionMenu;
	BMenuField* fConditionField;
	BTextControl* fLocation;
	BTextControl* fAcquired;
	BTextControl* fPrice;
	BTextControl* fTags;
	BTextView* fNotes;
	BView* fNotesFrame;
	std::vector<std::pair<BString, BRect>> fFieldSlots;	// where controls go
	std::unique_ptr<BMessageRunner> fNotesSaver;
};

}	// namespace aircase
