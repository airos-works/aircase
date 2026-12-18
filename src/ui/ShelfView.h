/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// The bookcase: items stand on wooden shelves, left to right, a new shelf
// for each group (type, decade, month added, letter) with a brass plate on
// its edge. Shelves are rendered once into bitmaps and scrolled; a press
// and drag scrolls (with momentum, for touch screens), a click opens.
#pragma once

#include <Bitmap.h>
#include <MessageRunner.h>
#include <View.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "Offscreen.h"
#include "core/Library.h"

namespace aircase {

class App;

class ShelfView : public BView {
public:
	explicit ShelfView(App& app);
	~ShelfView() override;

	void SetItems(const std::vector<MediaItem>& items, SortKey groupBy,
		int type = -1);
	int32 CountItems() const { return (int32)fItems.size(); }
	const MediaItem* ItemAt(int32 index) const;
	int32 IndexOf(const std::string& id) const;
	// The item's frame on the shelf in view coordinates (invalid if none).
	BRect FrameOf(const std::string& id) const;
	void ScrollToItem(const std::string& id);
	float ScrollPosition() const { return fScroll; }
	void SetScrollPosition(float y);

	// The visible shelves as a picture, without the item `hiddenId`.
	BBitmap* Snapshot(const std::string& hiddenId);
	// The cover of an item, or a stand-in made from its title. Never NULL.
	BBitmap* CoverFor(const MediaItem& item);
	void ImageLoaded(const std::string& path);
	void SetEmptyMessage(const char* message);

	void AttachedToWindow() override;
	void Draw(BRect updateRect) override;
	void FrameResized(float width, float height) override;
	void MouseDown(BPoint where) override;
	void MouseMoved(BPoint where, uint32 transit, const BMessage* drag) override;
	void MouseUp(BPoint where) override;
	void KeyDown(const char* bytes, int32 count) override;
	void MakeFocus(bool focus = true) override;
	void MessageReceived(BMessage* message) override;

private:
	struct Slot {
		int32 index;
		BRect frame;		// content coordinates
	};
	struct Row {
		float top = 0;
		float height = 0;
		std::vector<Slot> slots;
		BString label;
		BBitmap* cache = nullptr;
	};

	void _Layout();
	void _ClearCaches();
	float _RowHeight() const;
	float _ContentHeight() const;
	float _MaxScroll() const;
	void _DrawRowContent(BView* target, const Row* row, float top, float width,
		const std::string& hiddenId);
	BBitmap* _RowBitmap(int32 rowIndex);
	void _DrawEmptyNote(BView* target, BRect frame);
	int32 _ItemAt(BPoint where) const;		// view coordinates
	BRect _ViewFrame(int32 index) const;
	void _Select(int32 index, bool scroll = true);
	void _Open(int32 index);
	void _ShowContextMenu(int32 index, BPoint where);
	void _StartMomentum();
	void _StopMomentum();
	void _Tick();
	void _ShowScrollIndicator();
	// Items whose details are still coming show a moving bar.
	void _UpdatePendingTicker();
	BRect _PendingBar(BRect itemFrame) const;

	App& fApp;
	std::vector<MediaItem> fItems;
	SortKey fGroupBy;
	int fGroupType;			// the filter, for the groups' words
	std::vector<Row> fRows;
	std::vector<BRect> fFrames;			// per item, content coordinates
	std::map<std::string, BBitmap*> fPlaceholders;
	Offscreen fOffscreen;
	float fScroll;
	int32 fSelected;
	int32 fPressed;
	BString fEmptyMessage;

	// Dragging and momentum.
	bool fMouseDown;
	bool fDragging;
	BPoint fDownPoint;
	float fDownScroll;
	bigtime_t fLastMoveTime;
	float fLastMoveY;
	float fVelocity;					// pixels per second
	std::unique_ptr<BMessageRunner> fTicker;
	bigtime_t fLastTick;
	bigtime_t fIndicatorUntil;
	std::unique_ptr<BMessageRunner> fPendingTicker;
};

}	// namespace aircase
