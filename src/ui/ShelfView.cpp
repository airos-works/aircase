/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "ShelfView.h"

#include <Region.h>

#include <Alert.h>
#include <Catalog.h>
#include <GradientLinear.h>
#include <MenuItem.h>
#include <PopUpMenu.h>
#include <Window.h>

#include <algorithm>
#include <cmath>

#include "App.h"
#include "Cases.h"
#include "ImageCache.h"
#include "Messages.h"
#include "Skin.h"
#include "Touch.h"

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "Shelf"

namespace aircase {

using skin::S;

namespace {

// Shelf geometry, in design units.
const float kTopGap = 30;		// above the tallest item
const float kPlank = 26;		// plank: top surface + lip
const float kPlankTop = 9;		// the top surface's share of it
const float kSideMargin = 30;
const float kItemGap = 22;
const float kFriction = 3.2f;	// momentum decay per second (e^-k t)
const uint32 kMsgPendingTick = 'pbar';

}	// namespace


ShelfView::ShelfView(App& app)
	:
	BView("shelf", B_WILL_DRAW | B_FRAME_EVENTS | B_NAVIGABLE),
	fApp(app),
	fGroupBy(SortKey::Added),
	fGroupType(-1),
	fScroll(0),
	fSelected(-1),
	fPressed(-1),
	fMouseDown(false),
	fDragging(false),
	fDownScroll(0),
	fLastMoveTime(0),
	fLastMoveY(0),
	fVelocity(0),
	fLastTick(0),
	fIndicatorUntil(0)
{
	SetViewColor(B_TRANSPARENT_COLOR);
	fEmptyMessage = B_TRANSLATE("Your case is empty.\n\nClick Scan and hold a "
		"record, CD, tape, MiniDisc or book up to the camera, barcode first. "
		"Or click + to find it by its title.");
}


ShelfView::~ShelfView()
{
	_ClearCaches();
	for (auto& entry : fPlaceholders)
		delete entry.second;
}


void
ShelfView::AttachedToWindow()
{
	BView::AttachedToWindow();
	_Layout();
}


const MediaItem*
ShelfView::ItemAt(int32 index) const
{
	if (index < 0 || index >= (int32)fItems.size())
		return nullptr;
	return &fItems[index];
}


int32
ShelfView::IndexOf(const std::string& id) const
{
	for (int32 i = 0; i < (int32)fItems.size(); i++) {
		if (fItems[i].id == id)
			return i;
	}
	return -1;
}


void
ShelfView::SetItems(const std::vector<MediaItem>& items, SortKey groupBy,
	int type)
{
	fGroupType = type;
	std::string selectedId = fSelected >= 0 && fSelected < (int32)fItems.size()
		? fItems[fSelected].id : std::string();
	fItems = items;
	fGroupBy = groupBy;
	fSelected = selectedId.empty() ? -1 : IndexOf(selectedId);
	fPressed = -1;
	_Layout();
	SetScrollPosition(fScroll);
	_UpdatePendingTicker();
	Invalidate();
}


void
ShelfView::SetEmptyMessage(const char* message)
{
	fEmptyMessage = message;
	_ClearCaches();
	Invalidate();
}


float
ShelfView::_RowHeight() const
{
	return floorf(S(kTopGap) + cases::TallestItem() + S(kPlank));
}


void
ShelfView::_ClearCaches()
{
	for (Row& row : fRows) {
		delete row.cache;
		row.cache = nullptr;
	}
}


void
ShelfView::_Layout()
{
	_ClearCaches();
	fRows.clear();
	fFrames.assign(fItems.size(), BRect());
	float width = Bounds().Width() + 1;
	float rowHeight = _RowHeight();
	float left = S(kSideMargin), right = width - S(kSideMargin);
	Row current;
	current.height = rowHeight;
	std::string currentGroup;
	float x = left;
	auto finishRow = [&]() {
		current.top = fRows.size() * rowHeight;
		for (Slot& slot : current.slots) {
			slot.frame.OffsetBy(0, current.top);
			fFrames[slot.index] = slot.frame;
		}
		fRows.push_back(current);
		current = Row();
		current.height = rowHeight;
		x = left;
	};
	bool grouped = fItems.size() > 1;
	time_t now = time(nullptr);
	for (int32 i = 0; i < (int32)fItems.size(); i++) {
		const MediaItem& item = fItems[i];
		std::string group = grouped ? GroupLabel(item, fGroupBy, fGroupType, now) : std::string();
		bool newGroup = i == 0 || group != currentGroup;
		BSize size = cases::ShelfSize(item.type, CoverFor(item));
		if (!current.slots.empty() && (newGroup || x + size.width > right))
			finishRow();
		if (newGroup) {
			current.label = group.c_str();
			currentGroup = group;
		}
		// Items stand on the plank's top surface.
		float bottom = rowHeight - S(kPlank) + S(kPlankTop) * 0.55f;
		Slot slot;
		slot.index = i;
		slot.frame.Set(floorf(x), floorf(bottom - size.height),
			floorf(x + size.width) - 1, floorf(bottom) - 1);
		current.slots.push_back(slot);
		x += size.width + S(kItemGap);
	}
	if (!current.slots.empty())
		finishRow();
}


float
ShelfView::_ContentHeight() const
{
	return fRows.size() * _RowHeight();
}


float
ShelfView::_MaxScroll() const
{
	return std::max(0.0f, _ContentHeight() - Bounds().Height() + S(12));
}


void
ShelfView::SetScrollPosition(float y)
{
	float clamped = std::clamp(y, 0.0f, _MaxScroll());
	if (clamped == fScroll)
		return;
	fScroll = clamped;
	Invalidate();
}


BRect
ShelfView::_ViewFrame(int32 index) const
{
	if (index < 0 || index >= (int32)fFrames.size())
		return BRect();
	return fFrames[index].OffsetByCopy(0, -fScroll);
}


BRect
ShelfView::FrameOf(const std::string& id) const
{
	return _ViewFrame(IndexOf(id));
}


void
ShelfView::ScrollToItem(const std::string& id)
{
	int32 index = IndexOf(id);
	if (index < 0)
		return;
	BRect frame = fFrames[index];
	float rowHeight = _RowHeight();
	float rowTop = floorf(frame.top / rowHeight) * rowHeight;
	if (rowTop < fScroll)
		SetScrollPosition(rowTop);
	else if (rowTop + rowHeight > fScroll + Bounds().Height())
		SetScrollPosition(rowTop + rowHeight - Bounds().Height() + S(12));
}


BBitmap*
ShelfView::CoverFor(const MediaItem& item)
{
	std::string path = fApp.GetLibrary().PathFor(item.CoverPath());
	if (!path.empty()) {
		BBitmap* bitmap = fApp.Images().Get(path);
		if (bitmap != nullptr)
			return bitmap;
	}
	std::string key = item.id + "|" + item.title + "|" + item.creator + "|"
		+ MediaTypeKey(item.type);
	auto found = fPlaceholders.find(key);
	if (found != fPlaceholders.end())
		return found->second;
	BSize size = cases::ShelfSize(item.type, nullptr);
	float scale = 2.0f;
	BBitmap* placeholder = skin::MakePlaceholderCover(item.title.c_str(),
		item.creator.c_str(), item.type, floorf(size.width * scale),
		floorf(size.height * scale));
	fPlaceholders[key] = placeholder;
	return placeholder;
}


void
ShelfView::ImageLoaded(const std::string& path)
{
	bool relayout = false;
	for (int32 i = 0; i < (int32)fItems.size(); i++) {
		if (fApp.GetLibrary().PathFor(fItems[i].CoverPath()) != path)
			continue;
		// A book's width follows its cover's shape.
		if (fItems[i].type == MediaType::Book)
			relayout = true;
		for (Row& row : fRows) {
			for (const Slot& slot : row.slots) {
				if (slot.index == i) {
					delete row.cache;
					row.cache = nullptr;
				}
			}
		}
	}
	if (relayout)
		_Layout();
	Invalidate();
}


void
ShelfView::_DrawRowContent(BView* target, const Row* row, float top,
	float width, const std::string& hiddenId)
{
	float rowHeight = _RowHeight();
	BRect area(0, top, width - 1, top + rowHeight - 1);
	// The back panel, continuous from shelf to shelf.
	float contentTop = row != nullptr ? row->top : top + fScroll;
	skin::FillTiled(target, area, skin::WoodBack(),
		BPoint(0, top - contentTop));
	// Shadow of the shelf above (or of the bar at the very top).
	target->PushState();
	target->SetDrawingMode(B_OP_ALPHA);
	target->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	BRect shadow(area.left, area.top, area.right, area.top + S(22));
	BGradientLinear gradient(shadow.LeftTop(), shadow.LeftBottom());
	gradient.AddColor(make_color(40, 20, 5, 140), 0);
	gradient.AddColor(make_color(40, 20, 5, 0), 255);
	target->FillRect(shadow, gradient);
	// Darker towards the sides, as inside a cabinet.
	BRect sides(area);
	BGradientLinear vignette(sides.LeftTop(), sides.RightTop());
	vignette.AddColor(make_color(30, 15, 0, 70), 0);
	vignette.AddColor(make_color(30, 15, 0, 0), 30);
	vignette.AddColor(make_color(30, 15, 0, 0), 225);
	vignette.AddColor(make_color(30, 15, 0, 70), 255);
	target->FillRect(sides, vignette);
	target->PopState();

	BRect plank(area.left, area.bottom - S(kPlank) + 1, area.right, area.bottom);
	skin::DrawShelf(target, plank);

	if (row == nullptr)
		return;
	for (const Slot& slot : row->slots) {
		const MediaItem& item = fItems[slot.index];
		if (item.id == hiddenId)
			continue;
		BRect frame = slot.frame.OffsetByCopy(0, top - row->top);
		cases::DrawItem(target, frame, item.type, CoverFor(item), false);
	}
	if (row->label.Length() > 0) {
		BFont font(be_bold_font);
		font.SetSize(std::min(be_plain_font->Size() * 0.82f, S(11)));
		float lipTop = plank.top + S(kPlankTop);
		float plateHeight = std::min(plank.bottom - lipTop - S(2), S(15));
		float plateWidth = font.StringWidth(row->label.String()) + S(30);
		BRect plate(S(kSideMargin), lipTop + floorf((plank.bottom - lipTop
			- plateHeight) / 2), S(kSideMargin) + plateWidth,
			lipTop + floorf((plank.bottom - lipTop - plateHeight) / 2) + plateHeight);
		skin::DrawBrassPlate(target, plate, row->label.String());
	}
}


BBitmap*
ShelfView::_RowBitmap(int32 rowIndex)
{
	Row& row = fRows[rowIndex];
	if (row.cache != nullptr)
		return row.cache;
	int width = Bounds().IntegerWidth() + 1;
	int height = (int)_RowHeight();
	BView* target = fOffscreen.Begin(width, height);
	_DrawRowContent(target, &row, 0, width, std::string());
	row.cache = fOffscreen.End();
	return row.cache;
}


void
ShelfView::_DrawEmptyNote(BView* target, BRect frame)
{
	// A card pinned to the back of the case.
	skin::DrawSoftShadow(target, frame, S(2), S(6), 120, BPoint(S(2), S(3)));
	target->PushState();
	skin::FillTiled(target, frame, skin::Paper(), frame.LeftTop());
	target->SetHighColor(make_color(180, 160, 130));
	target->StrokeRect(frame);
	// A pin.
	BPoint pin(frame.left + frame.Width() / 2, frame.top + S(10));
	target->SetHighColor(make_color(170, 30, 30));
	target->FillEllipse(pin, S(5), S(5));
	target->SetDrawingMode(B_OP_ALPHA);
	target->SetHighColor(make_color(255, 255, 255, 140));
	target->FillEllipse(pin + BPoint(-S(1.5f), -S(1.5f)), S(1.5f), S(1.5f));
	BFont font = skin::SerifFont(be_plain_font->Size() * 1.1f);
	target->SetFont(&font);
	target->SetHighColor(make_color(70, 50, 30));
	skin::DrawWrapped(target, fEmptyMessage.String(),
		frame.InsetByCopy(S(22), S(26)), 12, 1.2f);
	target->PopState();
}


void
ShelfView::Draw(BRect updateRect)
{
	BRect bounds = Bounds();
	float rowHeight = _RowHeight();
	int width = bounds.IntegerWidth() + 1;
	// Shelves with items, then empty ones down to the bottom.
	int32 first = std::max(0, (int32)floorf(fScroll / rowHeight));
	int32 last = (int32)floorf((fScroll + bounds.Height()) / rowHeight);
	for (int32 i = first; i <= last; i++) {
		float top = i * rowHeight - fScroll;
		BRect rowRect(0, top, bounds.right, top + rowHeight - 1);
		if (!rowRect.Intersects(updateRect))
			continue;
		if (i < (int32)fRows.size()) {
			BBitmap* bitmap = _RowBitmap(i);
			SetDrawingMode(B_OP_COPY);
			skin::DrawDense(this, bitmap, BPoint(0, top), true);
		} else {
			// An empty shelf, drawn straight (cheap enough).
			PushState();
			BRegion clip(rowRect & updateRect);
			ConstrainClippingRegion(&clip);
			Row* none = nullptr;
			_DrawRowContent(this, none, top, width, std::string());
			PopState();
		}
	}

	if (fItems.empty() && fEmptyMessage.Length() > 0) {
		float cardWidth = std::min(S(380), bounds.Width() - S(40));
		BRect card(floorf((bounds.Width() - cardWidth) / 2), rowHeight * 0.3f,
			floorf((bounds.Width() + cardWidth) / 2), rowHeight * 0.3f + S(150));
		_DrawEmptyNote(this, card);
	}

	// Pressed and selected items, live.
	SetDrawingMode(B_OP_ALPHA);
	SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	// Items still being looked up: dimmed, with a moving bar.
	float phase = touch::ReduceMotion() ? 0.3f
		: (system_time() % 1000000) / 1e6f;
	for (int32 i = 0; i < (int32)fItems.size(); i++) {
		if (!fItems[i].pending)
			continue;
		BRect frame = _ViewFrame(i);
		if (!frame.Intersects(updateRect))
			continue;
		SetHighColor(make_color(20, 10, 0, 70));
		FillRect(frame);
		skin::DrawBarberPole(this, _PendingBar(frame), phase);
		SetDrawingMode(B_OP_ALPHA);
		SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	}
	if (fPressed >= 0) {
		SetHighColor(make_color(0, 0, 0, 70));
		FillRect(_ViewFrame(fPressed));
	}
	if (fSelected >= 0 && IsFocus()) {
		BRect frame = _ViewFrame(fSelected).InsetByCopy(-S(4), -S(4));
		SetHighColor(make_color(255, 214, 120, 220));
		SetPenSize(S(2.5f));
		StrokeRoundRect(frame, S(4), S(4));
		SetPenSize(1);
	}

	// The scroll indicator, while scrolling.
	if (system_time() < fIndicatorUntil && _MaxScroll() > 0) {
		float content = _ContentHeight();
		float visible = bounds.Height();
		float barHeight = std::max(S(30), visible * visible / content);
		float barTop = (visible - barHeight) * (fScroll / _MaxScroll());
		BRect bar(bounds.right - S(7), barTop + S(2), bounds.right - S(3),
			barTop + barHeight - S(2));
		SetHighColor(make_color(40, 20, 5, 140));
		FillRoundRect(bar, S(2), S(2));
	}
	SetDrawingMode(B_OP_COPY);
}


void
ShelfView::FrameResized(float width, float height)
{
	std::string anchor = fSelected >= 0 ? fItems[fSelected].id : std::string();
	_Layout();
	SetScrollPosition(fScroll);
	if (!anchor.empty())
		ScrollToItem(anchor);
	Invalidate();
}


BBitmap*
ShelfView::Snapshot(const std::string& hiddenId)
{
	BRect bounds = Bounds();
	int width = bounds.IntegerWidth() + 1, height = bounds.IntegerHeight() + 1;
	BView* target = fOffscreen.Begin(width, height);
	float rowHeight = _RowHeight();
	int32 first = std::max(0, (int32)floorf(fScroll / rowHeight));
	int32 last = (int32)floorf((fScroll + bounds.Height()) / rowHeight);
	for (int32 i = first; i <= last; i++) {
		float top = i * rowHeight - fScroll;
		bool hasHidden = false;
		if (i < (int32)fRows.size()) {
			for (const Slot& slot : fRows[i].slots) {
				if (fItems[slot.index].id == hiddenId)
					hasHidden = true;
			}
		}
		if (i < (int32)fRows.size() && !hasHidden) {
			skin::DrawDense(target, _RowBitmap(i), BPoint(0, top), false);
		} else {
			target->PushState();
			BRegion clip(BRect(0, top, width - 1, top + rowHeight - 1));
			target->ConstrainClippingRegion(&clip);
			_DrawRowContent(target, i < (int32)fRows.size() ? &fRows[i] : nullptr,
				top, width, hiddenId);
			target->PopState();
		}
	}
	return fOffscreen.End();
}


int32
ShelfView::_ItemAt(BPoint where) const
{
	for (int32 i = 0; i < (int32)fFrames.size(); i++) {
		if (_ViewFrame(i).Contains(where))
			return i;
	}
	return -1;
}


void
ShelfView::_Select(int32 index, bool scroll)
{
	if (index < 0 || index >= (int32)fItems.size())
		return;
	fSelected = index;
	if (scroll)
		ScrollToItem(fItems[index].id);
	Invalidate();
}


void
ShelfView::_Open(int32 index)
{
	if (index < 0 || index >= (int32)fItems.size())
		return;
	fSelected = index;
	BMessage message(kMsgOpenItem);
	message.AddString("id", fItems[index].id.c_str());
	Window()->PostMessage(&message);
}


void
ShelfView::MakeFocus(bool focus)
{
	BView::MakeFocus(focus);
	if (focus && fSelected < 0 && !fItems.empty())
		fSelected = 0;
	Invalidate();
}


void
ShelfView::MouseDown(BPoint where)
{
	_StopMomentum();
	int32 buttons = 0;
	Window()->CurrentMessage()->FindInt32("buttons", &buttons);
	int32 index = _ItemAt(where);
	if ((buttons & B_SECONDARY_MOUSE_BUTTON) != 0) {
		if (index >= 0) {
			_Select(index, false);
			_ShowContextMenu(index, where);
		}
		return;
	}
	MakeFocus(true);
	fMouseDown = true;
	fDragging = false;
	fDownPoint = where;
	fDownScroll = fScroll;
	fLastMoveTime = system_time();
	fLastMoveY = where.y;
	fVelocity = 0;
	fPressed = index;
	SetMouseEventMask(B_POINTER_EVENTS, B_LOCK_WINDOW_FOCUS | B_NO_POINTER_HISTORY);
	Invalidate();
}


void
ShelfView::MouseMoved(BPoint where, uint32 transit, const BMessage* drag)
{
	if (!fMouseDown)
		return;
	if (!fDragging && fabsf(where.y - fDownPoint.y) > S(6)) {
		fDragging = true;
		fPressed = -1;
		Invalidate();
	}
	if (fDragging) {
		bigtime_t now = system_time();
		float dt = (now - fLastMoveTime) / 1e6f;
		if (dt > 0.001f) {
			// Smoothed finger speed, for the momentum after letting go.
			float speed = -(where.y - fLastMoveY) / dt;
			fVelocity = fVelocity * 0.4f + speed * 0.6f;
			fLastMoveTime = now;
			fLastMoveY = where.y;
		}
		SetScrollPosition(fDownScroll - (where.y - fDownPoint.y));
		_ShowScrollIndicator();
	}
}


void
ShelfView::MouseUp(BPoint where)
{
	if (!fMouseDown)
		return;
	fMouseDown = false;
	if (fDragging) {
		fDragging = false;
		// A pause before letting go means no fling.
		if (system_time() - fLastMoveTime > 80000)
			fVelocity = 0;
		if (fabsf(fVelocity) > 60)
			_StartMomentum();
		return;
	}
	int32 index = _ItemAt(where);
	bool open = index >= 0 && index == fPressed;
	fPressed = -1;
	Invalidate();
	if (open)
		_Open(index);
}


void
ShelfView::_ShowContextMenu(int32 index, BPoint where)
{
	const MediaItem& item = fItems[index];
	BPopUpMenu* menu = new BPopUpMenu("item", false, false);
	BMessage* open = new BMessage(kMsgOpenItem);
	open->AddString("id", item.id.c_str());
	menu->AddItem(new BMenuItem(B_TRANSLATE("Open"), open));
	BMessage* refresh = new BMessage(kMsgRefreshItem);
	refresh->AddString("id", item.id.c_str());
	menu->AddItem(new BMenuItem(B_TRANSLATE("Look up details again"), refresh));
	menu->AddSeparatorItem();
	BMessage* remove = new BMessage(kMsgRemoveItem);
	remove->AddString("id", item.id.c_str());
	menu->AddItem(new BMenuItem(B_TRANSLATE("Remove from case" B_UTF8_ELLIPSIS),
		remove));
	menu->SetTargetForItems(Window());
	menu->SetAsyncAutoDestruct(true);
	menu->Go(ConvertToScreen(where), true, false, true);
}


void
ShelfView::KeyDown(const char* bytes, int32 count)
{
	if (count != 1) {
		BView::KeyDown(bytes, count);
		return;
	}
	int32 total = (int32)fItems.size();
	switch (bytes[0]) {
		case B_LEFT_ARROW:
			_Select(std::max(0, fSelected - 1));
			break;
		case B_RIGHT_ARROW:
			_Select(std::min(total - 1, fSelected + 1));
			break;
		case B_UP_ARROW:
		case B_DOWN_ARROW:
		{
			if (fSelected < 0) {
				_Select(0);
				break;
			}
			// The nearest item on the shelf above or below.
			BRect current = fFrames[fSelected];
			float rowHeight = _RowHeight();
			float targetY = current.top + (bytes[0] == B_UP_ARROW
				? -rowHeight : rowHeight);
			float centerX = (current.left + current.right) / 2;
			int32 best = -1;
			float bestDistance = 1e9f;
			for (int32 i = 0; i < total; i++) {
				if (floorf(fFrames[i].top / rowHeight) != floorf(targetY / rowHeight))
					continue;
				float distance = fabsf((fFrames[i].left + fFrames[i].right) / 2
					- centerX);
				if (distance < bestDistance) {
					bestDistance = distance;
					best = i;
				}
			}
			if (best >= 0)
				_Select(best);
			break;
		}
		case B_HOME:
			_Select(0);
			break;
		case B_END:
			_Select(total - 1);
			break;
		case B_PAGE_UP:
			SetScrollPosition(fScroll - Bounds().Height() * 0.9f);
			break;
		case B_PAGE_DOWN:
			SetScrollPosition(fScroll + Bounds().Height() * 0.9f);
			break;
		case B_ENTER:
		case B_SPACE:
			_Open(fSelected);
			break;
		case B_DELETE:
		case B_BACKSPACE:
			if (fSelected >= 0) {
				BMessage remove(kMsgRemoveItem);
				remove.AddString("id", fItems[fSelected].id.c_str());
				Window()->PostMessage(&remove);
			}
			break;
		default:
			BView::KeyDown(bytes, count);
	}
}


void
ShelfView::_ShowScrollIndicator()
{
	fIndicatorUntil = system_time() + 900000;
	if (fTicker == nullptr) {
		BMessage tick(kMsgTick);
		fTicker.reset(new BMessageRunner(BMessenger(this), &tick, 16000));
		fLastTick = system_time();
	}
}


BRect
ShelfView::_PendingBar(BRect frame) const
{
	float inset = std::max(S(6), floorf(frame.Width() * 0.12f));
	float height = std::clamp(floorf(frame.Height() * 0.07f), S(8), S(12));
	float bottom = frame.bottom - std::max(S(8), floorf(frame.Height() * 0.08f));
	return BRect(frame.left + inset, bottom - height, frame.right - inset, bottom);
}


void
ShelfView::_UpdatePendingTicker()
{
	bool pending = false;
	for (const MediaItem& item : fItems)
		pending = pending || item.pending;
	if (!pending || touch::ReduceMotion())
		fPendingTicker.reset();
	else if (fPendingTicker == nullptr) {
		BMessage tick(kMsgPendingTick);
		fPendingTicker.reset(new BMessageRunner(BMessenger(this), &tick, 40000));
	}
}


void
ShelfView::_StartMomentum()
{
	_ShowScrollIndicator();
	fLastTick = system_time();
}


void
ShelfView::_StopMomentum()
{
	fVelocity = 0;
}


void
ShelfView::_Tick()
{
	bigtime_t now = system_time();
	float dt = std::min(0.05f, (now - fLastTick) / 1e6f);
	fLastTick = now;
	if (!fMouseDown && fabsf(fVelocity) > 1) {
		float before = fScroll;
		SetScrollPosition(fScroll + fVelocity * dt);
		fVelocity *= expf(-kFriction * dt);
		if (fScroll == before || fabsf(fVelocity) < 20)
			fVelocity = 0;
		fIndicatorUntil = std::max(fIndicatorUntil, now + 600000);
	}
	if (fVelocity == 0 && now > fIndicatorUntil && !fMouseDown) {
		fTicker.reset();
		Invalidate();
		return;
	}
	if (fVelocity == 0) {
		// Only the indicator is fading: repaint its strip.
		BRect bounds = Bounds();
		Invalidate(BRect(bounds.right - S(10), 0, bounds.right, bounds.bottom));
	}
}


void
ShelfView::MessageReceived(BMessage* message)
{
	switch (message->what) {
		case B_MOUSE_WHEEL_CHANGED:
		{
			// A finger on a touch screen: the shelves follow it, and the
			// shell carries the fling on.
			float dx, dy;
			bool ended;
			if (touch::PixelScroll(message, dx, dy, ended)) {
				_StopMomentum();
				fPressed = -1;
				SetScrollPosition(fScroll + dy);
				_ShowScrollIndicator();
				break;
			}
			float delta = 0;
			if (message->FindFloat("be:wheel_delta_y", &delta) == B_OK) {
				_StopMomentum();
				SetScrollPosition(fScroll + delta * S(60));
				_ShowScrollIndicator();
			}
			break;
		}
		case kMsgTick:
			_Tick();
			break;
		case kMsgPendingTick:
		{
			BRect bounds = Bounds();
			for (int32 i = 0; i < (int32)fItems.size(); i++) {
				if (!fItems[i].pending)
					continue;
				BRect bar = _PendingBar(_ViewFrame(i)).InsetByCopy(-S(2), -S(2));
				if (bar.Intersects(bounds))
					Invalidate(bar);
			}
			break;
		}
		default:
			BView::MessageReceived(message);
	}
}

}	// namespace aircase
