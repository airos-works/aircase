/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// An item opened from the shelf. It lifts off the shelf and flies to the
// middle while the shelves fade into dark linen, then its cover swings open
// around the spine like a book (a record also slides half out of its
// sleeve, a CD out of its case) to show two pages: the cover and who made
// it on the left, tracks, details and the user's notes on the right.
// Closing plays it backwards, back to the item's place on the shelf.
#pragma once

#include <MessageRunner.h>
#include <View.h>

#include <memory>
#include <string>

#include "Offscreen.h"
#include "core/Model.h"

namespace aircase {

class App;
class PageView;

class DetailView : public BView {
public:
	DetailView(App& app, BRect frame, const MediaItem& item, BBitmap* cover,
		BBitmap* background, BRect start);
	~DetailView() override;

	// Takes ownership.
	void SetBackground(BBitmap* background);
	// Animates back to `end` (an invalid rect: fade away), then tells the
	// window kMsgDetailClosed.
	void Close(BRect end);
	bool IsClosing() const { return fState == kClosing; }

	void ItemChanged(const MediaItem& item, BBitmap* cover);
	void PlayedChanged(const MediaItem& item);
	void ImageLoaded(const std::string& path, BBitmap* cover);
	void SetTab(int32 tab);
	// A phone shows one page at a time, the cover's first.
	void SetPhone(bool phone);
	void TouchChanged();
	void TurnPage(int32 page);
	void ScrollPages(float y);
	// For tests: renders the animation at `progress` (0 closed, 1 open),
	// opening or closing, into a PNG file.
	status_t SaveFrame(float progress, bool closing, const char* path);
	json StateJson() const;

	void AttachedToWindow() override;
	void Draw(BRect updateRect) override;
	void FrameResized(float width, float height) override;
	void MouseDown(BPoint where) override;
	void KeyDown(const char* bytes, int32 count) override;
	void MessageReceived(BMessage* message) override;

private:
	enum State { kOpening, kOpen, kClosing };

	void _ComputeGeometry();
	void _RenderPages();
	void _ShowPages();
	void _HidePages();
	void _PlacePages();
	void _DrawPageTurn(BView* target, float t);
	void _Tick();
	void _DrawFrame(BView* target, float t);
	void _DrawBackdrop(BView* target, float dim);
	void _DrawDisc(BView* target, float out);
	void _DrawTurningCover(BView* target, float angle);
	BRect _ClosedRect() const;
	// The cover at the size the pages show it (the shelf's copy is
	// smaller); `fallback` while it cannot be read.
	BBitmap* _LargeCover(BBitmap* fallback);

	App& fApp;
	MediaItem fItem;
	BBitmap* fCover;			// not owned, or fLargeCover
	std::unique_ptr<BBitmap> fLargeCover;
	std::string fLargePath;
	BBitmap* fBackground;		// owned: the shelves as they were
	BBitmap* fLeftBitmap;		// owned: page pictures for the animation
	BBitmap* fRightBitmap;
	BRect fStart;				// the item on the shelf
	BRect fEnd;
	BRect fLeftPage;
	BRect fRightPage;
	float fDiscRadius;
	State fState;
	bigtime_t fStartTime;
	float fDuration;			// seconds
	float fProgress;			// 0 closed on the shelf .. 1 open
	PageView* fLeft;
	PageView* fRight;
	std::unique_ptr<BMessageRunner> fTicker;
	Offscreen fOffscreen;
	rgb_color fLabelColor;
	int32 fFrames;				// animation frames drawn (for tests)
	bool fPhone;
	int32 fPhonePage;			// 0 the cover's page, 1 the tabs
	int32 fTurnFrom;			// a phone's page turning: -1 none
	bigtime_t fTurnStart;
};

}	// namespace aircase
