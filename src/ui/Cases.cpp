/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "Cases.h"

#include <Region.h>

#include <GradientConic.h>
#include <GradientLinear.h>
#include <GradientRadial.h>
#include <View.h>

#include <algorithm>
#include <cmath>

#include "Skin.h"

namespace aircase {
namespace cases {

using skin::S;

namespace {

void
Alpha(BView* view)
{
	view->SetDrawingMode(B_OP_ALPHA);
	view->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
}


void
Gloss(BView* view, BRect rect, uint8 strength, float radius = 0)
{
	// A sheen across the top left, as on glossy plastic or print.
	BGradientLinear gloss(rect.LeftTop(),
		BPoint(rect.left + rect.Width() * 0.55f, rect.top + rect.Height() * 0.75f));
	gloss.AddColor(make_color(255, 255, 255, strength), 0);
	gloss.AddColor(make_color(255, 255, 255, (uint8)(strength / 3)), 120);
	gloss.AddColor(make_color(255, 255, 255, 0), 128);
	gloss.AddColor(make_color(255, 255, 255, 0), 255);
	if (radius > 0)
		view->FillRoundRect(rect, radius, radius, gloss);
	else
		view->FillRect(rect, gloss);
}

}	// namespace


BSize
ShelfSize(MediaType type, const BBitmap* cover)
{
	switch (type) {
		case MediaType::Vinyl:
			return BSize(S(148), S(148));
		case MediaType::CD:
			return BSize(S(126), S(111));
		case MediaType::Tape:
			return BSize(S(72), S(112));
		case MediaType::MiniDisc:
			return BSize(S(82), S(88));
		case MediaType::Book:
		default:
		{
			float aspect = 0.66f;
			if (cover != nullptr) {
				BRect bounds = cover->Bounds();
				aspect = (bounds.Width() + 1) / (bounds.Height() + 1);
				aspect = std::clamp(aspect, 0.56f, 0.86f);
			}
			float height = S(146);
			return BSize(floorf(height * aspect), height);
		}
	}
}


float
TallestItem()
{
	return S(148);
}


BRect
CoverRect(MediaType type, BRect frame)
{
	switch (type) {
		case MediaType::CD:
			return BRect(frame.left + floorf(frame.Width() * 0.075f) + 1,
				frame.top + S(2), frame.right - S(2), frame.bottom - S(2));
		case MediaType::Tape:
			return BRect(frame.left + S(7), frame.top + S(3), frame.right - S(3),
				frame.bottom - S(3));
		case MediaType::MiniDisc:
			return frame.InsetByCopy(S(4), S(4));
		case MediaType::Vinyl:
		case MediaType::Book:
		default:
			return frame;
	}
}


void
DrawCover(BView* view, const BBitmap* cover, BRect rect)
{
	if (cover == nullptr || !rect.IsValid())
		return;
	BRect source = cover->Bounds();
	float sw = source.Width() + 1, sh = source.Height() + 1;
	float wantAspect = (rect.Width() + 1) / (rect.Height() + 1);
	float haveAspect = sw / sh;
	// Crop the source to the target's aspect, keeping the middle.
	if (haveAspect > wantAspect * 1.01f) {
		float keep = sh * wantAspect;
		source.left += floorf((sw - keep) / 2);
		source.right = source.left + keep - 1;
	} else if (haveAspect < wantAspect / 1.01f) {
		float keep = sw / wantAspect;
		source.top += floorf((sh - keep) / 2);
		source.bottom = source.top + keep - 1;
	}
	view->PushState();
	view->SetDrawingMode(B_OP_COPY);
	view->DrawBitmap(cover, source, rect, B_FILTER_BITMAP_BILINEAR);
	view->PopState();
}


void
DrawItem(BView* view, BRect frame, MediaType type, const BBitmap* cover,
	bool highlighted)
{
	view->PushState();
	BRect art = CoverRect(type, frame);
	switch (type) {
		case MediaType::Vinyl:
		{
			skin::DrawSoftShadow(view, frame, S(1), S(5), 120, BPoint(S(2), S(1)));
			DrawCover(view, cover, frame);
			Alpha(view);
			// Ring wear from the record inside, and a worn edge.
			view->SetHighColor(make_color(255, 255, 255, 16));
			view->SetPenSize(S(2));
			view->StrokeEllipse(BPoint(frame.left + frame.Width() / 2,
				frame.top + frame.Height() / 2), frame.Width() * 0.43f,
				frame.Height() * 0.43f);
			view->SetPenSize(1);
			Gloss(view, frame, 34);
			view->SetHighColor(make_color(0, 0, 0, 90));
			view->StrokeRect(frame);
			view->SetHighColor(make_color(255, 255, 255, 60));
			view->StrokeLine(frame.LeftTop() + BPoint(1, 1),
				frame.RightTop() + BPoint(-1, 1));
			break;
		}
		case MediaType::CD:
		{
			float radius = S(2);
			skin::DrawSoftShadow(view, frame, radius, S(4), 120, BPoint(S(2), S(1)));
			view->SetHighColor(make_color(38, 40, 44));
			view->FillRoundRect(frame, radius, radius);
			DrawCover(view, cover, art);
			Alpha(view);
			// The hinge: dark plastic with ridges.
			BRect hinge(frame.left, frame.top, art.left - 1, frame.bottom);
			BGradientLinear hingeGradient(hinge.LeftTop(), hinge.RightTop());
			hingeGradient.AddColor(make_color(20, 22, 26, 255), 0);
			hingeGradient.AddColor(make_color(70, 74, 82, 255), 140);
			hingeGradient.AddColor(make_color(30, 32, 36, 255), 255);
			view->FillRoundRect(hinge, radius, radius, hingeGradient);
			view->SetHighColor(make_color(255, 255, 255, 28));
			for (float y = hinge.top + S(4); y < hinge.bottom - S(3); y += S(3))
				view->StrokeLine(BPoint(hinge.left + 2, y), BPoint(hinge.right - 2, y));
			// Clear front over the booklet.
			Gloss(view, frame, 78, radius);
			view->SetHighColor(make_color(255, 255, 255, 110));
			view->StrokeRoundRect(frame, radius, radius);
			view->SetHighColor(make_color(0, 0, 0, 120));
			view->StrokeLine(art.LeftTop(), art.LeftBottom());
			break;
		}
		case MediaType::Tape:
		{
			float radius = S(3);
			skin::DrawSoftShadow(view, frame, radius, S(4), 110, BPoint(S(2), S(1)));
			// Clear plastic box, a touch smoky.
			view->SetHighColor(make_color(196, 200, 206));
			view->FillRoundRect(frame, radius, radius);
			DrawCover(view, cover, art);
			Alpha(view);
			// The J-card's spine, folded round the left side.
			BRect spine(frame.left + S(2), art.top, art.left - 1, art.bottom);
			rgb_color tint = skin::AverageColor(cover);
			view->SetHighColor(skin::Shade(tint, 0.7f));
			view->FillRect(spine);
			view->SetHighColor(make_color(0, 0, 0, 60));
			view->StrokeLine(spine.RightTop(), spine.RightBottom());
			Gloss(view, frame, 90, radius);
			view->SetHighColor(make_color(255, 255, 255, 150));
			view->StrokeRoundRect(frame, radius, radius);
			view->SetHighColor(make_color(90, 96, 104, 160));
			view->StrokeRoundRect(frame.InsetByCopy(-1, -1), radius + 1, radius + 1);
			// Hinge pins at the top.
			view->SetHighColor(make_color(255, 255, 255, 120));
			view->FillRect(BRect(frame.left + S(3), frame.top + S(1),
				frame.left + S(9), frame.top + S(2)));
			view->FillRect(BRect(frame.right - S(9), frame.top + S(1),
				frame.right - S(3), frame.top + S(2)));
			break;
		}
		case MediaType::MiniDisc:
		{
			float radius = S(5);
			skin::DrawSoftShadow(view, frame, radius, S(4), 110, BPoint(S(2), S(1)));
			view->SetHighColor(make_color(210, 214, 222));
			view->FillRoundRect(frame, radius, radius);
			view->PushState();
			BRegion clip;
			clip.Set(art);
			view->ConstrainClippingRegion(&clip);
			DrawCover(view, cover, art);
			view->PopState();
			Alpha(view);
			// The finger notch in the top of the case.
			BRect notch(frame.left + frame.Width() * 0.38f, frame.top - S(2),
				frame.left + frame.Width() * 0.62f, frame.top + S(5));
			view->SetHighColor(make_color(255, 255, 255, 90));
			view->FillEllipse(notch);
			Gloss(view, frame, 100, radius);
			view->SetHighColor(make_color(255, 255, 255, 160));
			view->StrokeRoundRect(frame, radius, radius);
			view->SetHighColor(make_color(80, 86, 96, 170));
			view->StrokeRoundRect(frame.InsetByCopy(-1, -1), radius + 1, radius + 1);
			break;
		}
		case MediaType::Book:
		default:
		{
			float radius = S(2);
			skin::DrawSoftShadow(view, frame, radius, S(5), 130, BPoint(S(3), S(1)));
			// The page block shows on the right.
			BRect pages(frame.right - S(3), frame.top + S(2), frame.right,
				frame.bottom - S(1));
			view->SetHighColor(make_color(238, 230, 210));
			view->FillRect(pages);
			view->SetHighColor(make_color(200, 190, 168));
			for (float x = pages.left + 1; x < pages.right; x += 2)
				view->StrokeLine(BPoint(x, pages.top), BPoint(x, pages.bottom));
			BRect coverRect(frame.left, frame.top, frame.right - S(2), frame.bottom);
			DrawCover(view, cover, coverRect);
			Alpha(view);
			// The spine's roundness and the hinge crease.
			BRect spine(coverRect.left, coverRect.top,
				coverRect.left + coverRect.Width() * 0.1f, coverRect.bottom);
			BGradientLinear spineGradient(spine.LeftTop(), spine.RightTop());
			spineGradient.AddColor(make_color(0, 0, 0, 110), 0);
			spineGradient.AddColor(make_color(255, 255, 255, 40), 150);
			spineGradient.AddColor(make_color(0, 0, 0, 0), 255);
			view->FillRect(spine, spineGradient);
			float crease = coverRect.left + coverRect.Width() * 0.07f;
			view->SetHighColor(make_color(0, 0, 0, 70));
			view->StrokeLine(BPoint(crease, coverRect.top), BPoint(crease, coverRect.bottom));
			view->SetHighColor(make_color(255, 255, 255, 50));
			view->StrokeLine(BPoint(crease + 1, coverRect.top),
				BPoint(crease + 1, coverRect.bottom));
			Gloss(view, coverRect, 26);
			view->SetHighColor(make_color(0, 0, 0, 80));
			view->StrokeRoundRect(coverRect, radius, radius);
			break;
		}
	}
	if (highlighted) {
		Alpha(view);
		view->SetHighColor(make_color(255, 250, 230, 50));
		view->FillRect(frame);
		view->SetHighColor(make_color(255, 220, 140, 200));
		view->SetPenSize(S(2));
		view->StrokeRoundRect(frame.InsetByCopy(-S(2), -S(2)), S(3), S(3));
	}
	(void)art;
	view->PopState();
}


void
DrawRecord(BView* view, BPoint center, float radius, rgb_color label)
{
	view->PushState();
	view->SetHighColor(make_color(14, 14, 16));
	view->FillEllipse(center, radius, radius);
	Alpha(view);
	// Grooves.
	view->SetPenSize(1);
	for (float r = radius * 0.36f; r < radius * 0.97f; r += std::max(1.5f, radius / 90)) {
		uint8 shade = (uint8)(r / radius * 1000) % 3 == 0 ? 40 : 26;
		view->SetHighColor(make_color(shade, shade, shade + 2, 255));
		view->StrokeEllipse(center, r, r);
	}
	// Lead-in and run-out bands.
	view->SetHighColor(make_color(48, 48, 52, 255));
	view->StrokeEllipse(center, radius * 0.96f, radius * 0.96f);
	view->StrokeEllipse(center, radius * 0.38f, radius * 0.38f);
	// The sheen: two wedges of light across the grooves.
	BGradientConic sheen(center, 45);
	sheen.AddColor(make_color(255, 255, 255, 0), 0);
	sheen.AddColor(make_color(255, 255, 255, 46), 32);
	sheen.AddColor(make_color(255, 255, 255, 0), 64);
	sheen.AddColor(make_color(255, 255, 255, 0), 128);
	sheen.AddColor(make_color(255, 255, 255, 46), 160);
	sheen.AddColor(make_color(255, 255, 255, 0), 192);
	sheen.AddColor(make_color(255, 255, 255, 0), 255);
	view->FillEllipse(center, radius, radius, sheen);
	// Label.
	view->SetHighColor(label);
	view->FillEllipse(center, radius * 0.33f, radius * 0.33f);
	view->SetHighColor(make_color(255, 255, 255, 50));
	view->StrokeEllipse(center, radius * 0.31f, radius * 0.31f);
	view->SetHighColor(make_color(240, 236, 228));
	view->FillEllipse(center, std::max(2.0f, radius * 0.025f),
		std::max(2.0f, radius * 0.025f));
	view->PopState();
}


void
DrawCompactDisc(BView* view, BPoint center, float radius)
{
	view->PushState();
	BGradientConic rainbow(center, 30);
	rainbow.AddColor(make_color(214, 218, 226), 0);
	rainbow.AddColor(make_color(236, 214, 236), 30);
	rainbow.AddColor(make_color(206, 230, 246), 60);
	rainbow.AddColor(make_color(246, 246, 214), 90);
	rainbow.AddColor(make_color(196, 202, 212), 128);
	rainbow.AddColor(make_color(230, 210, 236), 158);
	rainbow.AddColor(make_color(206, 238, 238), 190);
	rainbow.AddColor(make_color(244, 236, 206), 222);
	rainbow.AddColor(make_color(214, 218, 226), 255);
	view->FillEllipse(center, radius, radius, rainbow);
	Alpha(view);
	view->SetHighColor(make_color(255, 255, 255, 90));
	view->StrokeEllipse(center, radius - 1, radius - 1);
	// The clear centre ring and the hole.
	view->SetHighColor(make_color(230, 232, 236, 200));
	view->FillEllipse(center, radius * 0.32f, radius * 0.32f);
	view->SetHighColor(make_color(150, 154, 160, 200));
	view->StrokeEllipse(center, radius * 0.32f, radius * 0.32f);
	view->StrokeEllipse(center, radius * 0.2f, radius * 0.2f);
	view->SetHighColor(make_color(60, 60, 64, 255));
	view->FillEllipse(center, radius * 0.11f, radius * 0.11f);
	view->PopState();
}


float
PageAspect(MediaType type)
{
	switch (type) {
		case MediaType::Book:
			return 1.42f;
		case MediaType::Tape:
			return 1.25f;
		default:
			return 1.0f;
	}
}

}	// namespace cases
}	// namespace aircase
