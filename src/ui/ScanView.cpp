/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "ScanView.h"

#include <GradientLinear.h>
#include <GradientRadial.h>
#include <Region.h>
#include <Window.h>

#include <algorithm>
#include <cmath>

#include "Cases.h"
#include "Messages.h"
#include "ScanWindow.h"
#include "Skin.h"
#include "Touch.h"

namespace aircase {

using skin::S;


ScanView::ScanView(ScanWindow& window)
	:
	BView("scan", B_WILL_DRAW | B_FRAME_EVENTS),
	fWindow(window),
	fClarity(0),
	fNeedle(0),
	fProgress(0),
	fSteady(false),
	fLive(false),
	fFrozen(nullptr),
	fHasCard(false),
	fCardCover(nullptr),
	fFlashUntil(0)
{
	SetViewColor(B_TRANSPARENT_COLOR);
}


ScanView::~ScanView()
{
	delete fFrozen;
}


void
ScanView::AttachedToWindow()
{
	BView::AttachedToWindow();
	BMessage tick(kMsgTick);
	fTicker.reset(new BMessageRunner(BMessenger(this), &tick, 33000));
}


void
ScanView::SetReading(float clarity, float progress, bool steady)
{
	fClarity = clarity;
	fProgress = progress;
	fSteady = steady;
}


void
ScanView::SetStatus(const char* status, const char* detail)
{
	fStatus = status;
	fDetail = detail != nullptr ? detail : "";
	Invalidate(PanelFrame());
}


void
ScanView::SetFrozen(BBitmap* bitmap)
{
	delete fFrozen;
	fFrozen = bitmap;
	Invalidate(ViewfinderFrame());
}


void
ScanView::SetMessage(const char* message)
{
	fMessage = message != nullptr ? message : "";
	Invalidate();
}


void
ScanView::SetCard(const MediaItem* item, BBitmap* cover, const char* note)
{
	fHasCard = item != nullptr;
	if (item != nullptr)
		fCardItem = *item;
	fCardCover = cover;
	fCardNote = note != nullptr ? note : "";
	Invalidate(PanelFrame());
}


void
ScanView::Flash()
{
	fFlashUntil = system_time() + 250000;
	Invalidate(ViewfinderFrame());
}


BRect
ScanView::PanelFrame() const
{
	BRect bounds = Bounds();
	float height = std::max(S(170), 3 * ButtonHeight() + 2 * S(6) + S(34));
	return BRect(bounds.left, bounds.bottom - height, bounds.right, bounds.bottom);
}


float
ScanView::ButtonHeight() const
{
	return fTouch ? std::max(S(30), touch::Target()) : S(30);
}


void
ScanView::SetTouch(bool touch)
{
	if (touch == fTouch)
		return;
	fTouch = touch;
	Invalidate();
}


BRect
ScanView::ViewfinderFrame() const
{
	BRect bounds = Bounds();
	BRect area(bounds.left + S(18), bounds.top + S(16), bounds.right - S(18),
		PanelFrame().top - S(14));
	// 16:9, centred.
	float width = std::min(area.Width(), area.Height() * 16 / 9);
	float height = width * 9 / 16;
	return BRect(floorf(area.left + (area.Width() - width) / 2),
		floorf(area.top + (area.Height() - height) / 2),
		floorf(area.left + (area.Width() + width) / 2),
		floorf(area.top + (area.Height() + height) / 2));
}


BRect
ScanView::ButtonColumn() const
{
	BRect panel = PanelFrame();
	return BRect(panel.right - S(18) - S(170), panel.top + S(18),
		panel.right - S(18), panel.bottom - S(16));
}


BRect
ScanView::CardFrame() const
{
	BRect panel = PanelFrame();
	float left = panel.left + S(18) + S(190);
	return BRect(left, panel.top + S(16), ButtonColumn().left - S(18),
		panel.bottom - S(16));
}


void
ScanView::_DrawViewfinder(BView* v, BRect frame)
{
	// The bezel.
	skin::DrawSoftShadow(v, frame, S(10), S(8), 140, BPoint(0, S(3)));
	v->SetHighColor(make_color(14, 14, 16));
	v->FillRoundRect(frame.InsetByCopy(-S(6), -S(6)), S(12), S(12));
	v->SetDrawingMode(B_OP_ALPHA);
	v->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	v->SetHighColor(make_color(255, 255, 255, 40));
	v->StrokeRoundRect(frame.InsetByCopy(-S(6), -S(6)), S(12), S(12));
	v->SetDrawingMode(B_OP_COPY);

	v->PushState();
	BRegion clip(frame);
	v->ConstrainClippingRegion(&clip);
	v->SetHighColor(make_color(24, 24, 28));
	v->FillRect(frame);
	BBitmap* picture = fFrozen;
	std::unique_lock<std::mutex> lock(fWindow.PreviewLock());
	if (picture == nullptr && fLive)
		picture = fWindow.Preview();
	if (picture != nullptr) {
		BRect source = picture->Bounds();
		// Fill the frame, cropping the picture's edges if needed.
		float want = (frame.Width() + 1) / (frame.Height() + 1);
		float have = (source.Width() + 1) / (source.Height() + 1);
		if (have > want) {
			float keep = (source.Height() + 1) * want;
			source.left += floorf((source.Width() + 1 - keep) / 2);
			source.right = source.left + keep - 1;
		} else {
			float keep = (source.Width() + 1) / want;
			source.top += floorf((source.Height() + 1 - keep) / 2);
			source.bottom = source.top + keep - 1;
		}
		v->DrawBitmap(picture, source, frame, B_FILTER_BITMAP_BILINEAR);
	}
	lock.unlock();

	v->SetDrawingMode(B_OP_ALPHA);
	v->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	if (fMessage.Length() > 0 && picture == nullptr) {
		BFont font = skin::SerifFont(be_plain_font->Size() * 1.25f);
		v->SetFont(&font);
		v->SetHighColor(make_color(220, 214, 200));
		BRect textFrame = frame.InsetByCopy(frame.Width() * 0.15f,
			frame.Height() * 0.3f);
		skin::DrawWrapped(v, fMessage.String(), textFrame, 8, 1.3f);
	}

	// Guides: corner brackets around where the item should go.
	BRect guide = frame.InsetByCopy(frame.Width() * 0.16f, frame.Height() * 0.14f);
	float arm = S(26);
	rgb_color guideColor = fSteady ? make_color(120, 230, 140, 230)
		: make_color(255, 255, 255, 170);
	v->SetHighColor(guideColor);
	v->SetPenSize(S(3));
	BPoint corners[4] = { guide.LeftTop(), guide.RightTop(), guide.LeftBottom(),
		guide.RightBottom() };
	for (int i = 0; i < 4; i++) {
		float dx = i % 2 == 0 ? arm : -arm, dy = i < 2 ? arm : -arm;
		v->StrokeLine(corners[i], corners[i] + BPoint(dx, 0));
		v->StrokeLine(corners[i], corners[i] + BPoint(0, dy));
	}
	v->SetPenSize(1);

	// The scanning line, sweeping slowly.
	if (fLive && fFrozen == nullptr) {
		float phase = (system_time() % 2400000) / 2400000.0f;
		float y = guide.top + guide.Height() * (0.5f + 0.42f * sinf(phase * 2
			* (float)M_PI));
		BRect beam(guide.left, y - S(10), guide.right, y + S(10));
		BGradientLinear glow(beam.LeftTop(), beam.LeftBottom());
		glow.AddColor(make_color(255, 40, 30, 0), 0);
		glow.AddColor(make_color(255, 40, 30, 70), 120);
		glow.AddColor(make_color(255, 80, 60, 200), 128);
		glow.AddColor(make_color(255, 40, 30, 70), 136);
		glow.AddColor(make_color(255, 40, 30, 0), 255);
		v->FillRect(beam, glow);
	}

	// The hold-still meter along the bottom.
	if (fLive || fProgress > 0) {
		BRect track(frame.left + S(20), frame.bottom - S(18), frame.right - S(20),
			frame.bottom - S(12));
		v->SetHighColor(make_color(0, 0, 0, 120));
		v->FillRoundRect(track, S(3), S(3));
		BRect fill = track;
		fill.right = track.left + track.Width() * std::clamp(fProgress, 0.0f, 1.0f);
		if (fill.Width() > 1) {
			v->SetHighColor(fProgress >= 1 ? make_color(120, 240, 140, 240)
				: make_color(250, 200, 80, 230));
			v->FillRoundRect(fill, S(3), S(3));
		}
	}

	if (system_time() < fFlashUntil) {
		float left = (fFlashUntil - system_time()) / 250000.0f;
		v->SetHighColor(make_color(255, 255, 255, (uint8)(220 * left)));
		v->FillRect(frame);
	}
	// Glass.
	BGradientLinear glass(frame.LeftTop(), frame.LeftBottom());
	glass.AddColor(make_color(255, 255, 255, 30), 0);
	glass.AddColor(make_color(255, 255, 255, 0), 100);
	v->FillRect(frame, glass);
	v->PopState();
}


void
ScanView::_DrawGauge(BRect frame)
{
	// A meter in a brass bezel: the needle shows how sharp the picture is.
	BRect face = frame;
	skin::DrawSoftShadow(this, face, S(6), S(4), 120, BPoint(0, S(2)));
	BGradientLinear bezel(face.LeftTop(), face.LeftBottom());
	bezel.AddColor(make_color(236, 210, 140), 0);
	bezel.AddColor(make_color(160, 120, 50), 255);
	FillRoundRect(face, S(6), S(6), bezel);
	BRect dial = face.InsetByCopy(S(5), S(5));
	BGradientLinear paper(dial.LeftTop(), dial.LeftBottom());
	paper.AddColor(make_color(252, 244, 220), 0);
	paper.AddColor(make_color(226, 214, 184), 255);
	FillRoundRect(dial, S(4), S(4), paper);

	// The scale is an arc of 140 degrees above the pivot, kept inside the
	// dial: grey to the left (soft), green to the right (sharp).
	const float kStart = (float)M_PI * 0.89f, kSweep = (float)M_PI * 0.78f;
	auto angleAt = [&](float t) { return kStart - kSweep * t; };
	BPoint pivot(dial.left + dial.Width() / 2, dial.bottom - S(16));
	float radius = std::min({ dial.Width() / 2 - S(12),
		pivot.y - dial.top - S(24), S(80) });
	PushState();
	BRegion inside(dial.InsetByCopy(S(2), S(2)));
	ConstrainClippingRegion(&inside);
	for (int i = 0; i <= 20; i++) {
		float t = i / 20.0f;
		float angle = angleAt(t);
		BPoint outer = pivot + BPoint(cosf(angle) * radius, -sinf(angle) * radius);
		BPoint inner = pivot + BPoint(cosf(angle) * (radius - S(i % 5 == 0 ? 9 : 5)),
			-sinf(angle) * (radius - S(i % 5 == 0 ? 9 : 5)));
		SetHighColor(t < 0.6f ? make_color(90, 80, 70) : make_color(40, 140, 60));
		SetPenSize(i % 5 == 0 ? S(2) : 1);
		StrokeLine(inner, outer);
	}
	SetPenSize(1);
	BFont font(be_bold_font);
	font.SetSize(be_plain_font->Size() * 0.66f);
	SetFont(&font);
	// The end labels sit under the ends of the scale.
	font_height m;
	font.GetHeight(&m);
	float labelY = pivot.y - sinf(angleAt(0)) * radius + ceilf(m.ascent) + S(6);
	SetHighColor(make_color(90, 80, 70));
	DrawString("SOFT", BPoint(std::max(dial.left + S(6), pivot.x + cosf(angleAt(0))
		* radius - font.StringWidth("SOFT") / 2), labelY));
	SetHighColor(make_color(40, 120, 50));
	DrawString("SHARP", BPoint(std::min(dial.right - S(6) - font.StringWidth("SHARP"),
		pivot.x + cosf(angleAt(1)) * radius - font.StringWidth("SHARP") / 2), labelY));
	SetHighColor(make_color(110, 96, 80));
	const char* label = "CLARITY";
	DrawString(label, BPoint(pivot.x - font.StringWidth(label) / 2,
		pivot.y - radius * 0.38f));

	// The needle.
	float angle = angleAt(std::clamp(fNeedle, 0.0f, 1.0f));
	BPoint tip = pivot + BPoint(cosf(angle) * (radius - S(4)),
		-sinf(angle) * (radius - S(4)));
	SetDrawingMode(B_OP_ALPHA);
	SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	SetHighColor(make_color(0, 0, 0, 60));
	SetPenSize(S(2.5f));
	StrokeLine(pivot + BPoint(S(1.5f), S(1.5f)), tip + BPoint(S(1.5f), S(1.5f)));
	SetHighColor(make_color(170, 30, 30));
	StrokeLine(pivot, tip);
	SetPenSize(1);
	SetHighColor(make_color(60, 50, 40));
	FillEllipse(pivot, S(5), S(5));
	PopState();
	SetFont(&font);
	SetDrawingMode(B_OP_ALPHA);
	SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);

	// The steady lamp.
	BPoint lamp(dial.left + S(14), dial.top + S(14));
	rgb_color on = fSteady ? make_color(80, 230, 100) : make_color(70, 90, 70);
	BGradientRadial glow(lamp + BPoint(-S(2), -S(2)), S(7));
	glow.AddColor(skin::Shade(on, 1.4f), 0);
	glow.AddColor(on, 160);
	glow.AddColor(skin::Shade(on, 0.6f), 255);
	FillEllipse(lamp, S(6), S(6), glow);
	SetHighColor(make_color(90, 80, 70));
	DrawString("STEADY", lamp + BPoint(S(10), S(4)));
	SetDrawingMode(B_OP_COPY);
}


void
ScanView::_DrawCard(BRect frame)
{
	// Status first.
	BFont title = skin::SerifFont(be_plain_font->Size() * 1.2f, B_BOLD_FACE);
	BFont body(be_plain_font);
	body.SetSize(be_plain_font->Size() * 0.92f);
	SetDrawingMode(B_OP_ALPHA);
	SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	float textLeft = frame.left;
	if (fHasCard) {
		// A thumbnail of what was found.
		BSize size = cases::ShelfSize(fCardItem.type, fCardCover);
		float scale = std::min((frame.Height() - S(8)) / size.height, 1.0f);
		BRect thumb(frame.left, frame.top + S(4), frame.left + size.width * scale,
			frame.top + S(4) + size.height * scale);
		cases::DrawItem(this, thumb, fCardItem.type, fCardCover, false);
		textLeft = thumb.right + S(16);
	}
	BRect text(textLeft, frame.top, frame.right, frame.bottom);
	SetFont(&title);
	SetHighColor(make_color(255, 244, 228));
	float y = skin::DrawWrapped(this, fStatus.String(), text, 2, 1.1f);
	SetFont(&body);
	SetHighColor(make_color(230, 210, 190));
	if (fHasCard) {
		BString line(fCardItem.title.c_str());
		if (!fCardItem.creator.empty())
			line << " \xe2\x80\x94 " << fCardItem.creator.c_str();
		BFont italic = skin::SerifFont(be_plain_font->Size() * 1.0f, B_ITALIC_FACE);
		SetFont(&italic);
		y = skin::DrawWrapped(this, line.String(),
			BRect(text.left, y + S(4), text.right, text.bottom), 2);
		SetFont(&body);
		if (fCardNote.Length() > 0)
			y = skin::DrawWrapped(this, fCardNote.String(),
				BRect(text.left, y + S(2), text.right, text.bottom), 2);
	}
	if (fDetail.Length() > 0) {
		SetHighColor(make_color(210, 190, 170));
		skin::DrawWrapped(this, fDetail.String(),
			BRect(text.left, y + S(4), text.right, text.bottom), 3);
	}
	SetDrawingMode(B_OP_COPY);
}


void
ScanView::DrawBackdrop(BView* target, BRect area)
{
	BRect bounds = Bounds();
	target->PushState();
	skin::FillTiled(target, bounds, skin::Leather(), BPoint(0, 0));
	target->SetDrawingMode(B_OP_ALPHA);
	target->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	BRect panel = PanelFrame();
	BGradientLinear shade(bounds.LeftTop(), bounds.LeftBottom());
	shade.AddColor(make_color(255, 230, 200, 30), 0);
	shade.AddColor(make_color(0, 0, 0, 60), 255);
	target->FillRect(bounds, shade);
	// The control panel: a darker inset strip with stitching.
	target->SetHighColor(make_color(0, 0, 0, 70));
	target->FillRect(panel);
	float pen = std::max(1.0f, S(1.2f));
	target->SetPenSize(pen);
	target->SetLineMode(B_ROUND_CAP, B_ROUND_JOIN);
	float y = panel.top + S(6);
	for (float x = S(6); x < bounds.right - S(4); x += S(10)) {
		target->SetHighColor(make_color(0, 0, 0, 110));
		target->StrokeLine(BPoint(x, y + pen), BPoint(x + S(5), y + pen));
		target->SetHighColor(make_color(236, 206, 160, 150));
		target->StrokeLine(BPoint(x, y), BPoint(x + S(5), y));
	}
	target->SetPenSize(1);
	target->SetHighColor(make_color(20, 10, 4, 200));
	target->StrokeLine(panel.LeftTop(), panel.RightTop());
	target->PopState();
}


void
ScanView::Draw(BRect updateRect)
{
	// The viewfinder changes with every camera frame: it is put together
	// offscreen and copied in one go, so it never shows half drawn.
	BRect finder = ViewfinderFrame();
	BRect outer = finder.InsetByCopy(-S(20), -S(20)) & Bounds();
	outer = BRect(floorf(outer.left), floorf(outer.top), ceilf(outer.right),
		ceilf(outer.bottom));
	if (updateRect.Intersects(outer)) {
		BView* target = fOffscreen.Begin(outer.IntegerWidth() + 1,
			outer.IntegerHeight() + 1);
		target->SetOrigin(-outer.left, -outer.top);
		DrawBackdrop(target, outer);
		_DrawViewfinder(target, finder);
		fOffscreen.Finish();
		skin::DrawDense(this, fOffscreen.Canvas(), fOffscreen.Area(), outer, true);
	}
	if (outer.Contains(updateRect))
		return;

	PushState();
	BRegion rest(updateRect);
	rest.Exclude(outer);
	ConstrainClippingRegion(&rest);
	DrawBackdrop(this, Bounds());
	PopState();
	BRect panel = PanelFrame();
	_DrawGauge(BRect(panel.left + S(18), panel.top + S(20), panel.left + S(18)
		+ S(170), panel.bottom - S(18)));
	_DrawCard(CardFrame());
}


void
ScanView::FrameResized(float width, float height)
{
	Invalidate();
}


void
ScanView::MessageReceived(BMessage* message)
{
	if (message->what == kMsgTick) {
		// Ease the needle; repaint the moving parts.
		float before = fNeedle;
		fNeedle += (fClarity - fNeedle) * 0.25f;
		BRect panel = PanelFrame();
		if (fabsf(before - fNeedle) > 0.002f)
			Invalidate(BRect(panel.left, panel.top, panel.left + S(210), panel.bottom));
		if (fLive || system_time() < fFlashUntil + 100000)
			Invalidate(ViewfinderFrame());
		return;
	}
	BView::MessageReceived(message);
}

}	// namespace aircase
