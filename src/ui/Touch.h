/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// airCase under MobileShell: the same leather, shelves and pages, laid out
// for fingers. The windows keep their views; the shell takes the border
// away and fits them to the screen, and the views make room for fingers
// (TargetSize()), scroll with drags and follow the phone or tablet idiom.
#pragma once

#include <MobileKit.h>

#include <functional>
#include <memory>

namespace aircase {
namespace touch {

using BMobileKit::B_MOBILE_IDIOM_CHANGED;
using BMobileKit::B_MOBILE_NAVIGATE_BACK;
using BMobileKit::B_MOBILE_VIEW_CHANGED;

// A finger's height and width (3.75 × the plain font size).
inline float
Target()
{
	return BMobileKit::TargetSize();
}


inline bool
ReduceMotion()
{
	return BMobileKit::ReduceMotion();
}


// A finger drag, which the shell sends as scrolling in pixels (the amount
// the content should move, as a wheel's), with the shell's own momentum
// after the finger lifts. False for a mouse wheel.
inline bool
PixelScroll(const BMessage* message, float& dx, float& dy, bool& ended)
{
	if (message->FindFloat("be:wheel_pixel_delta_x", &dx) != B_OK
		|| message->FindFloat("be:wheel_pixel_delta_y", &dy) != B_OK)
		return false;
	int32 phase = message->GetInt32("be:wheel_phase",
		BMobileKit::Detail::kWheelPhaseNone);
	ended = phase == BMobileKit::Detail::kWheelPhaseEnded
		|| phase == BMobileKit::Detail::kWheelPhaseNone;
	return true;
}


inline bool
IsMomentum(const BMessage* message)
{
	return message->GetBool("be:wheel_momentum", false);
}


// Answers the shell's Back gesture with `back` (true when it went back);
// at the root the shell leaves the application.
class BackFilter : public BMessageFilter {
public:
	explicit BackFilter(std::function<bool()> back)
		:
		BMessageFilter(B_ANY_DELIVERY, B_ANY_SOURCE, B_MOBILE_NAVIGATE_BACK),
		fBack(back)
	{
	}

	filter_result Filter(BMessage* message, BHandler** target) override
	{
		BMessage reply(B_REPLY);
		reply.AddBool("handled", fBack());
		message->SendReply(&reply);
		return B_SKIP_MESSAGE;
	}

private:
	std::function<bool()> fBack;
};


// Prepares a window whose views stay the same in both presentations:
// keeps the desktop frame and size limits while the shell has the window,
// and tells `change` (mobile, phone) when either changes. Call at the end
// of the constructor, before Show(); hand the window's
// B_MOBILE_VIEW_CHANGED and B_MOBILE_IDIOM_CHANGED to Handle().
class Presentation {
public:
	using Change = std::function<void(bool mobile, bool phone)>;

	Presentation(BWindow* window, Change change,
		std::function<bool()> back = nullptr)
		:
		fWindow(window),
		fFrame(window, nullptr, nullptr),
		fChange(change),
		fMobile(false),
		fPhone(false)
	{
		// Before the kit's own filter, which looks for its Back buttons.
		if (back)
			window->AddCommonFilter(new BackFilter(back));
		BMobileKit::PrepareWindow(window, [this](bool mobile) { _Set(mobile); });
		BMobileKit::WatchIdiom(window);
	}

	bool IsMobile() const { return fMobile; }
	bool IsPhone() const { return fMobile && fPhone; }
	// The frame to keep in the settings: the desktop one while mobile.
	BRect DesktopFrame() const
	{
		return fMobile && fDesktopFrame.IsValid() ? fDesktopFrame
			: fWindow->Frame();
	}

	// True when it was one of the shell's messages.
	bool Handle(BMessage* message)
	{
		switch (message->what) {
			case B_MOBILE_VIEW_CHANGED:
				_Set(message->GetBool("mobile", false));
				return true;
			case B_MOBILE_IDIOM_CHANGED:
				_Update();
				return true;
		}
		return false;
	}

	// After a resize: the idiom follows the width.
	void FrameResized() { _Update(); }

private:
	void _Set(bool mobile)
	{
		if (mobile && !fMobile)
			fDesktopFrame = fWindow->Frame();
		fFrame(mobile);
		fMobile = mobile;
		_Update(true);
	}

	void _Update(bool force = false)
	{
		// The width decides (WindowIdiom() waits for the shell's flag,
		// which comes after the first change).
		bool phone = fMobile
			&& BMobileKit::IsCompactWidth(fWindow->Bounds().Width() + 1);
		if (!force && phone == fPhone)
			return;
		fPhone = phone;
		fChange(fMobile, fPhone);
	}

	BWindow* fWindow;
	BMobileKit::TouchPresentation fFrame;	// frame and limits only
	Change fChange;
	bool fMobile;
	bool fPhone;
	BRect fDesktopFrame;
};

}	// namespace touch
}	// namespace aircase
