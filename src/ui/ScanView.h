/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// What the scanner window draws: a camera body in leather, the viewfinder
// (live picture, mirrored like a mirror, with guides, a sweeping red line
// and the hold-still meter along its bottom), a clarity gauge with a
// needle, the status, and a card for the item just found.
#pragma once

#include <Bitmap.h>
#include <MessageRunner.h>
#include <String.h>
#include <View.h>

#include <memory>

#include "Offscreen.h"
#include "Skin.h"
#include "core/Model.h"

namespace aircase {

class ScanWindow;

class ScanView : public BView, public skin::Backdrop {
public:
	explicit ScanView(ScanWindow& window);
	~ScanView() override;

	void SetReading(float clarity, float progress, bool steady);
	void SetStatus(const char* status, const char* detail);
	void SetLive(bool live) { fLive = live; Invalidate(); }
	// A still picture shown instead of the camera (owned).
	void SetFrozen(BBitmap* bitmap);
	void SetMessage(const char* message);	// in the viewfinder, no camera
	// The card: an item (cover not owned) and a line under it.
	void SetCard(const MediaItem* item, BBitmap* cover, const char* note);
	void Flash();

	BRect ViewfinderFrame() const;
	BRect PanelFrame() const;
	BRect CardFrame() const;
	BRect ButtonColumn() const;
	// Under MobileShell: buttons a finger high, so a taller panel.
	void SetTouch(bool touch);
	float ButtonHeight() const;

	void AttachedToWindow() override;
	void Draw(BRect updateRect) override;
	void DrawBackdrop(BView* target, BRect area) override;
	void FrameResized(float width, float height) override;
	void MessageReceived(BMessage* message) override;

private:
	bool fTouch = false;
	void _DrawViewfinder(BView* target, BRect frame);
	void _DrawGauge(BRect frame);
	void _DrawCard(BRect frame);

	ScanWindow& fWindow;
	float fClarity;
	float fNeedle;			// eased towards fClarity
	float fProgress;
	bool fSteady;
	bool fLive;
	BString fStatus;
	BString fDetail;
	BString fMessage;
	BBitmap* fFrozen;
	bool fHasCard;
	MediaItem fCardItem;
	BBitmap* fCardCover;
	BString fCardNote;
	bigtime_t fFlashUntil;
	std::unique_ptr<BMessageRunner> fTicker;
	Offscreen fOffscreen;
};

}	// namespace aircase
