/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "DetailView.h"

#include <BitmapStream.h>
#include <Catalog.h>
#include <File.h>
#include <GradientLinear.h>
#include <TranslatorFormats.h>
#include <TranslatorRoster.h>
#include <Window.h>

#include <algorithm>
#include <cstdlib>
#include <cmath>

#include "App.h"
#include "Cases.h"
#include "ImageCache.h"
#include "Messages.h"
#include "PageView.h"
#include "Skin.h"
#include "Touch.h"

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "DetailView"

namespace aircase {

using skin::S;

namespace {

// AIRCASE_ANIMATION_SLOWDOWN=20 runs them twenty times slower (to study).
float
Slowdown()
{
	static float factor = [] {
		const char* value = getenv("AIRCASE_ANIMATION_SLOWDOWN");
		float f = value != nullptr ? (float)atof(value) : 1.0f;
		return f >= 1 ? f : 1.0f;
	}();
	return factor;
}

const float kOpenSeconds = 1.05f * Slowdown();
const float kCloseSeconds = 0.8f * Slowdown();
// The share of the animation spent flying; the rest opens the cover.
const float kFlight = 0.42f;


float
EaseInOut(float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	return t < 0.5f ? 4 * t * t * t : 1 - powf(-2 * t + 2, 3) / 2;
}


float
EaseOut(float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	return 1 - powf(1 - t, 3);
}


BRect
Lerp(BRect a, BRect b, float t)
{
	return BRect(a.left + (b.left - a.left) * t, a.top + (b.top - a.top) * t,
		a.right + (b.right - a.right) * t, a.bottom + (b.bottom - a.bottom) * t);
}


// The part of a picture with the aspect of `target`, from its middle.
BRect
CropTo(const BBitmap* bitmap, BRect target)
{
	BRect source = bitmap->Bounds();
	float sw = source.Width() + 1, sh = source.Height() + 1;
	float want = (target.Width() + 1) / (target.Height() + 1);
	if (sw / sh > want) {
		float keep = sh * want;
		source.left += floorf((sw - keep) / 2);
		source.right = source.left + keep - 1;
	} else {
		float keep = sw / want;
		source.top += floorf((sh - keep) / 2);
		source.bottom = source.top + keep - 1;
	}
	return source;
}

}	// namespace


DetailView::DetailView(App& app, BRect frame, const MediaItem& item,
	BBitmap* cover, BBitmap* background, BRect start)
	:
	BView(frame, "detail", B_FOLLOW_NONE, B_WILL_DRAW | B_FRAME_EVENTS
		| B_NAVIGABLE),
	fApp(app),
	fItem(item),
	fCover(cover),
	fBackground(background),
	fLeftBitmap(nullptr),
	fRightBitmap(nullptr),
	fStart(start),
	fDiscRadius(0),
	fState(kOpening),
	fStartTime(0),
	fDuration(kOpenSeconds),
	fProgress(0),
	fLeft(nullptr),
	fRight(nullptr),
	fFrames(0),
	fPhone(false),
	fPhonePage(0),
	fTurnFrom(-1),
	fTurnStart(0)
{
	SetViewColor(B_TRANSPARENT_COLOR);
	cover = _LargeCover(cover);
	fCover = cover;
	fLabelColor = skin::AverageColor(cover);
	fLeft = new PageView(app, PageSide::Left, item, cover);
	fRight = new PageView(app, PageSide::Right, item, cover);
	// Opened from somewhere the shelf does not show: grow from the middle.
	if (!fStart.IsValid()) {
		BRect bounds = Bounds();
		fStart = BRect(bounds.Width() / 2 - S(40), bounds.Height() / 2 - S(40),
			bounds.Width() / 2 + S(40), bounds.Height() / 2 + S(40));
	}
	_ComputeGeometry();
}


DetailView::~DetailView()
{
	fTicker.reset();
	_HidePages();
	delete fLeft;
	delete fRight;
	delete fBackground;
	delete fLeftBitmap;
	delete fRightBitmap;
}


void
DetailView::SetBackground(BBitmap* background)
{
	delete fBackground;
	fBackground = background;
}


void
DetailView::_ComputeGeometry()
{
	BRect bounds = Bounds();
	float aspect = cases::PageAspect(fItem.type);
	// Room for the disc that slides out to the right.
	float peek = fItem.type == MediaType::Vinyl ? 0.42f
		: fItem.type == MediaType::CD ? 0.34f
		: fItem.type == MediaType::MiniDisc ? 0.26f : 0.0f;
	if (fPhone) {
		// One page, as large as the screen allows; no disc beside it.
		BRect page = bounds.InsetByCopy(S(10), S(10));
		page.left = floorf(page.left);
		page.top = floorf(page.top);
		page.right = floorf(page.right);
		page.bottom = floorf(page.bottom);
		fLeftPage = fRightPage = page;
		fDiscRadius = 0;
		return;
	}
	float availableWidth = bounds.Width() - S(48);
	float availableHeight = bounds.Height() - S(36);
	float width = std::min(availableWidth / (2 + peek), availableHeight / aspect);
	width = floorf(std::min(width, S(620)));
	float height = floorf(width * aspect);
	float spreadWidth = width * (2 + peek);
	float left = floorf(bounds.left + (bounds.Width() - spreadWidth) / 2);
	float top = floorf(bounds.top + (bounds.Height() - height) / 2);
	fLeftPage.Set(left, top, left + width - 1, top + height - 1);
	fRightPage.Set(left + width, top, left + 2 * width - 1, top + height - 1);
	fDiscRadius = fItem.type == MediaType::Vinyl ? width * 0.48f
		: fItem.type == MediaType::CD ? width * 0.42f
		: fItem.type == MediaType::MiniDisc ? width * 0.36f : 0;
}


BBitmap*
DetailView::_LargeCover(BBitmap* fallback)
{
	std::string path = fItem.CoverPath();
	if (path.empty())
		return fallback;
	if (fLargeCover != nullptr && fLargePath == path && fallback != nullptr)
		return fLargeCover.get();
	BBitmap* large = ImageCache::Load(fApp.GetLibrary().PathFor(path),
		(int)(1400 * std::min(2.0f, skin::Density())));
	if (large == nullptr)
		return fallback;
	fLargeCover.reset(large);
	fLargePath = path;
	return large;
}


BRect
DetailView::_ClosedRect() const
{
	return fRightPage;
}


void
DetailView::AttachedToWindow()
{
	BView::AttachedToWindow();
	_RenderPages();
	fStartTime = system_time();
	BMessage tick(kMsgTick);
	fTicker.reset(new BMessageRunner(BMessenger(this), &tick, 16000));
}


void
DetailView::_RenderPages()
{
	int width = fLeftPage.IntegerWidth() + 1;
	int height = fLeftPage.IntegerHeight() + 1;
	fLeft->ResizeTo(width - 1, height - 1);
	fRight->ResizeTo(width - 1, height - 1);
	BRect area(0, 0, width - 1, height - 1);
	delete fLeftBitmap;
	BView* target = fOffscreen.Begin(width, height);
	fLeft->DrawContent(target, area);
	fLeftBitmap = fOffscreen.End();
	delete fRightBitmap;
	target = fOffscreen.Begin(width, height);
	fRight->DrawContent(target, area);
	fRightBitmap = fOffscreen.End();
}


void
DetailView::_ShowPages()
{
	if (fLeft->Parent() != nullptr)
		return;
	AddChild(fLeft);
	AddChild(fRight);
	_PlacePages();
}


void
DetailView::_PlacePages()
{
	fLeft->MoveTo(fLeftPage.LeftTop());
	fLeft->ResizeTo(fLeftPage.Width(), fLeftPage.Height());
	fRight->MoveTo(fRightPage.LeftTop());
	fRight->ResizeTo(fRightPage.Width(), fRightPage.Height());
	bool turning = fTurnFrom >= 0;
	auto show = [](PageView* page, bool visible) {
		if (visible && page->IsHidden(page))
			page->Show();
		else if (!visible && !page->IsHidden(page))
			page->Hide();
	};
	show(fLeft, !turning && (!fPhone || fPhonePage == 0));
	show(fRight, !turning && (!fPhone || fPhonePage == 1));
	if (fPhone) {
		BString forward(fItem.type == MediaType::Book ? B_TRANSLATE("Contents")
			: B_TRANSLATE("Tracks"));
		forward << " \xe2\x80\xba";
		BString back("\xe2\x80\xb9 ");
		back << B_TRANSLATE("Cover");
		fLeft->SetTurn(forward.String(), 1);
		fRight->SetTurn(back.String(), 0);
	} else {
		fLeft->SetTurn("", -1);
		fRight->SetTurn("", -1);
	}
}


void
DetailView::SetPhone(bool phone)
{
	if (phone == fPhone)
		return;
	fPhone = phone;
	fTurnFrom = -1;
	_ComputeGeometry();
	if (fLeft->Parent() != nullptr)
		_PlacePages();
	else {
		// The pages' turn buttons, before their pictures are taken.
		_PlacePages();
		_RenderPages();
	}
	Invalidate();
}


void
DetailView::TouchChanged()
{
	fLeft->TouchChanged();
	fRight->TouchChanged();
	if (fLeft->Parent() == nullptr)
		_RenderPages();
	Invalidate();
}


void
DetailView::TurnPage(int32 page)
{
	page = std::clamp(page, (int32)0, (int32)1);
	if (!fPhone || fState != kOpen || page == fPhonePage || fTurnFrom >= 0)
		return;
	if (touch::ReduceMotion()) {
		fPhonePage = page;
		_PlacePages();
		Invalidate();
		return;
	}
	// The pages as they are now, then a page sliding over the other.
	_RenderPages();
	fTurnFrom = fPhonePage;
	fPhonePage = page;
	fTurnStart = system_time();
	_PlacePages();
	BMessage tick(kMsgTick);
	fTicker.reset(new BMessageRunner(BMessenger(this), &tick, 16000));
	Invalidate();
}


void
DetailView::_DrawPageTurn(BView* target, float t)
{
	// The new page comes in over the old from the side it lies on, as a
	// leaf turned; the old one darkens a little beneath it.
	_DrawBackdrop(target, 1);
	BRect page = fRightPage;
	skin::DrawSoftShadow(target, page, S(2), S(16), 160, BPoint(0, S(8)));
	BBitmap* from = fTurnFrom == 0 ? fLeftBitmap : fRightBitmap;
	BBitmap* to = fPhonePage == 0 ? fLeftBitmap : fRightBitmap;
	if (from == nullptr || to == nullptr)
		return;
	float eased = 1 - (1 - t) * (1 - t) * (1 - t);
	float direction = fPhonePage > fTurnFrom ? 1 : -1;
	float width = page.Width() + 1;
	BRect size(0, 0, page.IntegerWidth(), page.IntegerHeight());
	target->SetDrawingMode(B_OP_COPY);
	target->DrawBitmap(from, from->Bounds(), size.OffsetToCopy(page.LeftTop()));
	target->SetDrawingMode(B_OP_ALPHA);
	target->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	target->SetHighColor(make_color(0, 0, 0, (uint8)(70 * eased)));
	target->FillRect(page);
	float offset = roundf(direction * width * (1 - eased));
	BRect incoming = size.OffsetToCopy(page.left + offset, page.top);
	target->PushState();
	target->ClipToRect(page);
	skin::DrawSoftShadow(target, incoming, S(1), S(10), 120,
		BPoint(-direction * S(4), 0));
	target->SetDrawingMode(B_OP_COPY);
	target->DrawBitmap(to, to->Bounds(), incoming);
	target->PopState();
}


void
DetailView::_HidePages()
{
	if (fLeft->Parent() != nullptr)
		fLeft->RemoveSelf();
	if (fRight->Parent() != nullptr)
		fRight->RemoveSelf();
}


void
DetailView::Close(BRect end)
{
	if (fState == kClosing)
		return;
	fEnd = end;
	if (fState == kOpen) {
		_RenderPages();
		_HidePages();
	}
	fState = kClosing;
	fDuration = kCloseSeconds;
	// From wherever the opening got to.
	fStartTime = system_time() - (bigtime_t)((1 - fProgress) * kCloseSeconds * 1e6);
	if (fTicker == nullptr) {
		BMessage tick(kMsgTick);
		fTicker.reset(new BMessageRunner(BMessenger(this), &tick, 16000));
	}
	MakeFocus(true);
	Invalidate();
}


void
DetailView::_Tick()
{
	if (fTurnFrom >= 0) {
		if (system_time() - fTurnStart >= 280000) {
			fTurnFrom = -1;
			fTicker.reset();
			_PlacePages();
		}
		Invalidate();
		return;
	}
	float elapsed = (system_time() - fStartTime) / 1e6f;
	float t = std::clamp(elapsed / fDuration, 0.0f, 1.0f);
	if (fState == kOpening) {
		fProgress = t;
		if (t >= 1) {
			fState = kOpen;
			fTicker.reset();
			_ShowPages();
		}
	} else if (fState == kClosing) {
		fProgress = 1 - t;
		if (t >= 1) {
			fTicker.reset();
			Window()->PostMessage(kMsgDetailClosed);
		}
	}
	Invalidate();
}


void
DetailView::_DrawBackdrop(BView* target, float dim)
{
	BRect bounds = Bounds();
	target->SetDrawingMode(B_OP_COPY);
	if (fBackground != nullptr)
		skin::DrawDense(target, fBackground, BPoint(0, 0), target == this);
	if (dim <= 0)
		return;
	// The shelves fade into dark linen.
	target->PushState();
	target->SetDrawingMode(B_OP_ALPHA);
	target->SetBlendingMode(B_CONSTANT_ALPHA, B_ALPHA_OVERLAY);
	target->SetHighColor(make_color(0, 0, 0, (uint8)(235 * dim)));
	skin::FillTiled(target, bounds, skin::Linen(), BPoint(0, 0), true);
	// A light from above.
	target->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	BGradientLinear light(bounds.LeftTop(), bounds.LeftBottom());
	light.AddColor(make_color(255, 255, 255, (uint8)(18 * dim)), 0);
	light.AddColor(make_color(0, 0, 0, (uint8)(70 * dim)), 255);
	target->FillRect(bounds, light);
	target->PopState();
}


void
DetailView::_DrawDisc(BView* target, float out)
{
	if (fDiscRadius <= 0 || out <= 0)
		return;
	float width = fRightPage.Width();
	float slide = fItem.type == MediaType::Vinyl ? 0.42f
		: fItem.type == MediaType::CD ? 0.36f : 0.28f;
	BPoint center((fRightPage.left + fRightPage.right) / 2 + width * slide * out,
		(fRightPage.top + fRightPage.bottom) / 2);
	if (fItem.type == MediaType::Vinyl)
		cases::DrawRecord(target, center, fDiscRadius, fLabelColor);
	else
		cases::DrawCompactDisc(target, center, fDiscRadius);
}


void
DetailView::_DrawTurningCover(BView* target, float angle)
{
	// The cover turns about the spine (the right page's left edge), seen in
	// perspective: drawn as thin vertical strips, each scaled for its depth.
	float radians = angle * (float)M_PI / 180;
	float width = fRightPage.Width() + 1;
	float height = fRightPage.Height() + 1;
	float spine = fRightPage.left;
	float centerY = (fRightPage.top + fRightPage.bottom) / 2;
	float cosine = cosf(radians), sine = sinf(radians);
	float distance = width * 5.5f;
	bool front = angle <= 90;
	BBitmap* face = front ? fCover : fLeftBitmap;
	if (face == nullptr || fabsf(cosine) < 0.004f)
		return;
	BRect source = front ? CropTo(face, fRightPage) : face->Bounds();
	float sourceWidth = source.Width() + 1;

	target->PushState();
	// The turning cover's shadow on the right page.
	target->SetDrawingMode(B_OP_ALPHA);
	target->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	if (sine > 0.01f) {
		float reach = width * 0.35f * sine * (front ? 1.0f : 0.6f);
		BRect shadow(spine, fRightPage.top, spine + reach, fRightPage.bottom);
		BGradientLinear gradient(shadow.LeftTop(), shadow.RightTop());
		gradient.AddColor(make_color(0, 0, 0, (uint8)(110 * sine)), 0);
		gradient.AddColor(make_color(0, 0, 0, 0), 255);
		target->FillRect(shadow, gradient);
	}

	int strips = std::clamp((int)(width * fabsf(cosine) / 3), 10, 160);
	// In the canvas's own pixels: each strip starts where the one before
	// ended, so none overlap (an overlap was shaded twice: stripes) and
	// none leave a gap.
	float d = skin::CanvasScale(target);
	if (d > 1)
		target->SetScale(1.0f / d);
	auto edge = [&](float u) {
		float scale = distance / (distance - u * width * sine);
		return roundf((spine + u * width * cosine * scale) * d);
	};
	auto tall = [&](float u) {
		return height * distance / (distance - u * width * sine);
	};
	uint8 shadeAlpha = front ? (uint8)(150 * powf(angle / 90, 1.6f))
		: (uint8)(150 * powf((180 - angle) / 90, 1.6f));
	float previous = edge(0);
	for (int i = 0; i < strips; i++) {
		float u0 = (float)i / strips, u1 = (float)(i + 1) / strips;
		float next = edge(u1);
		float left = std::min(previous, next), right = std::max(previous, next);
		previous = next;
		if (right <= left)
			continue;
		float h = roundf((tall(u0) + tall(u1)) / 2 * d);
		float top = roundf(centerY * d - h / 2);
		BRect destination(left, top, right - 1, top + h - 1);
		// Front: the spine side is the cover's left; back: the left page's
		// right edge (its gutter) is at the spine.
		float s0 = front ? u0 : 1 - u1, s1 = front ? u1 : 1 - u0;
		BRect from(source.left + s0 * sourceWidth, source.top,
			source.left + s1 * sourceWidth - 1, source.bottom);
		if (from.right < from.left)
			from.right = from.left;
		target->SetDrawingMode(B_OP_COPY);
		target->DrawBitmap(face, from, destination, B_FILTER_BITMAP_BILINEAR);
		// Turned away from the light: darker.
		float edgeShade = shadeAlpha * (front ? 0.6f + 0.4f * u0 : 1.0f - 0.4f * u0);
		if (edgeShade > 1) {
			target->SetDrawingMode(B_OP_ALPHA);
			target->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
			target->SetHighColor(make_color(0, 0, 0, (uint8)edgeShade));
			target->FillRect(destination);
		}
	}
	target->PopState();
}


void
DetailView::_DrawFrame(BView* target, float p)
{
	float flight = EaseInOut(p / kFlight);
	float open = EaseOut((p - kFlight) / (1 - kFlight));
	if (fState == kClosing && !fEnd.IsValid()) {
		// Nowhere to go back to: just fade.
		flight = std::min(flight, p * 2);
	}
	_DrawBackdrop(target, flight);
	if (p <= kFlight) {
		// Lifting off the shelf and flying to the middle.
		BRect from = fState == kClosing && fEnd.IsValid() ? fEnd : fStart;
		if (fState == kClosing && !fEnd.IsValid()) {
			BRect center = _ClosedRect();
			float shrink = center.Width() * 0.3f;
			from = center.InsetByCopy(shrink, shrink);
		}
		BRect rect = Lerp(from, _ClosedRect(), flight);
		float lift = sinf(flight * (float)M_PI) * 0.06f;
		rect.InsetBy(-rect.Width() * lift, -rect.Height() * lift);
		skin::DrawSoftShadow(target, rect, S(2), S(6) + S(18) * flight,
			(uint8)(90 + 80 * flight), BPoint(S(4) * (1 + lift * 20), S(6) * (1 + lift * 20)));
		cases::DrawItem(target, rect, fItem.type, fCover, false);
		return;
	}
	// The open spread: shadow, disc, right page, turning cover.
	float angle = 180 * open;
	BRect spread = fRightPage;
	if (angle > 90) {
		float reach = (fRightPage.Width() + 1) * -cosf(angle * (float)M_PI / 180);
		spread.left = fRightPage.left - reach;
	}
	skin::DrawSoftShadow(target, spread, S(2), S(16), 160, BPoint(0, S(8)));
	_DrawDisc(target, open);
	target->SetDrawingMode(B_OP_COPY);
	// A phone opens onto the cover's page, and closes from the one shown.
	BBitmap* under = fPhone && fPhonePage == 0 ? fLeftBitmap : fRightBitmap;
	if (under != nullptr)
		target->DrawBitmap(under, under->Bounds(), BRect(
			fRightPage.LeftTop(), fRightPage.LeftTop() + BPoint(
				fRightPage.IntegerWidth(), fRightPage.IntegerHeight())));
	_DrawTurningCover(target, angle);
}


void
DetailView::Draw(BRect updateRect)
{
	if (fState == kOpen && fTurnFrom >= 0) {
		BRect bounds = Bounds();
		BView* target = fOffscreen.Begin(bounds.IntegerWidth() + 1,
			bounds.IntegerHeight() + 1);
		float t = std::clamp((system_time() - fTurnStart) / 280000.0f, 0.0f, 1.0f);
		_DrawPageTurn(target, t);
		fOffscreen.Finish();
		SetDrawingMode(B_OP_COPY);
		skin::DrawDense(this, fOffscreen.Canvas(), fOffscreen.Area(), bounds, true);
		return;
	}
	if (fState == kOpen) {
		_DrawBackdrop(this, 1);
		BRect spread(fLeftPage.left, fLeftPage.top, fRightPage.right,
			fRightPage.bottom);
		skin::DrawSoftShadow(this, spread, S(2), S(16), 160, BPoint(0, S(8)));
		_DrawDisc(this, 1);
		return;
	}
	// Animation frames go through an offscreen canvas: no flicker.
	BRect bounds = Bounds();
	BView* target = fOffscreen.Begin(bounds.IntegerWidth() + 1,
		bounds.IntegerHeight() + 1);
	_DrawFrame(target, fProgress);
	fOffscreen.Finish();
	SetDrawingMode(B_OP_COPY);
	skin::DrawDense(this, fOffscreen.Canvas(), fOffscreen.Area(), bounds, true);
	fFrames++;
}


status_t
DetailView::SaveFrame(float progress, bool closing, const char* path)
{
	// The pages as they are now (tab, scroll, edits), not as they opened.
	_RenderPages();
	State state = fState;
	BRect end = fEnd;
	fState = closing ? kClosing : kOpening;
	if (closing && !fEnd.IsValid())
		fEnd = fStart;
	BRect bounds = Bounds();
	BView* target = fOffscreen.Begin(bounds.IntegerWidth() + 1,
		bounds.IntegerHeight() + 1);
	_DrawFrame(target, std::clamp(progress, 0.0f, 1.0f));
	BBitmap* frame = fOffscreen.End();
	fState = state;
	fEnd = end;
	if (frame == nullptr)
		return B_NO_MEMORY;
	BBitmapStream stream(frame);
	BFile file(path, B_WRITE_ONLY | B_CREATE_FILE | B_ERASE_FILE);
	status_t status = file.InitCheck();
	if (status == B_OK) {
		status = BTranslatorRoster::Default()->Translate(&stream, nullptr,
			nullptr, &file, B_PNG_FORMAT);
	}
	BBitmap* back = nullptr;
	stream.DetachBitmap(&back);
	delete back;
	return status;
}


void
DetailView::FrameResized(float width, float height)
{
	_ComputeGeometry();
	if (fState == kOpen)
		_PlacePages();
	else
		_RenderPages();
	// The shelves behind are stale at a new size: plain linen is fine.
	Invalidate();
}


void
DetailView::MouseDown(BPoint where)
{
	BRect spread(fLeftPage.left, fLeftPage.top, fRightPage.right,
		fRightPage.bottom);
	if (fState == kOpen && !spread.Contains(where))
		Window()->PostMessage(kMsgCloseItem);
}


void
DetailView::KeyDown(const char* bytes, int32 count)
{
	if (count == 1 && (bytes[0] == B_ESCAPE || bytes[0] == B_BACKSPACE)) {
		Window()->PostMessage(kMsgCloseItem);
		return;
	}
	if (count == 1 && fState == kOpen) {
		switch (bytes[0]) {
			case B_LEFT_ARROW:
				SetTab(std::max((int32)0, fRight->Tab() - 1));
				return;
			case B_RIGHT_ARROW:
				SetTab(std::min((int32)kTabCount - 1, fRight->Tab() + 1));
				return;
			case B_UP_ARROW:
				fRight->ScrollBy(-S(40));
				return;
			case B_DOWN_ARROW:
				fRight->ScrollBy(S(40));
				return;
			case B_PAGE_UP:
				fRight->ScrollBy(-fRightPage.Height() * 0.8f);
				return;
			case B_PAGE_DOWN:
				fRight->ScrollBy(fRightPage.Height() * 0.8f);
				return;
		}
	}
	BView::KeyDown(bytes, count);
}


void
DetailView::ItemChanged(const MediaItem& item, BBitmap* cover)
{
	fItem = item;
	cover = _LargeCover(cover);
	fCover = cover;
	fLabelColor = skin::AverageColor(cover);
	fLeft->SetItem(item, cover);
	fRight->SetItem(item, cover);
	if (fState != kOpen)
		_RenderPages();
	Invalidate();
}


void
DetailView::PlayedChanged(const MediaItem& item)
{
	fItem.user.played = item.user.played;
	fLeft->SetPlayed(item.user.played);
	fRight->SetPlayed(item.user.played);
}


void
DetailView::ImageLoaded(const std::string& path, BBitmap* cover)
{
	if (cover != nullptr && path == fApp.GetLibrary().PathFor(fItem.CoverPath())) {
		fLargePath.clear();		// the file changed
		cover = _LargeCover(cover);
	}
	else
		cover = fCover;
	if (cover != fCover) {
		fCover = cover;
		fLabelColor = skin::AverageColor(cover);
		fLeft->SetCover(cover);
		fRight->SetCover(cover);
	}
	fLeft->ImageLoaded(path);
	fRight->ImageLoaded(path);
	if (fState != kOpen)
		_RenderPages();
	Invalidate();
}


void
DetailView::SetTab(int32 tab)
{
	fRight->SetTab(tab);
}


void
DetailView::ScrollPages(float y)
{
	fRight->ScrollBy(y - fRight->ScrollPosition());
	fLeft->ScrollBy(y - fLeft->ScrollPosition());
}


json
DetailView::StateJson() const
{
	const char* state = fState == kOpening ? "opening"
		: fState == kOpen ? "open" : "closing";
	return {
		{ "state", state }, { "progress", fProgress }, { "frames", fFrames },
		{ "tab", fRight->Tab() }, { "title", fItem.title },
		{ "pageWidth", fRightPage.Width() + 1 },
		{ "pageHeight", fRightPage.Height() + 1 },
	};
}


void
DetailView::MessageReceived(BMessage* message)
{
	switch (message->what) {
		case kMsgTick:
			_Tick();
			break;
		case B_MOUSE_WHEEL_CHANGED:
			if (fState == kOpen && fTurnFrom < 0)
				(fPhone && fPhonePage == 0 ? fLeft : fRight)->MessageReceived(message);
			break;
		case kMsgTurnPage:
			TurnPage(message->GetInt32("page", 0));
			break;
		default:
			BView::MessageReceived(message);
	}
}

}	// namespace aircase
