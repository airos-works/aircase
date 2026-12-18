/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// The scanner: the camera's picture in a viewfinder, a clarity gauge and a
// "hold it there" meter. While the user holds an item up, frames that are
// sharp and still are averaged into one clear picture; the barcode is read
// from the frames as they come and from that picture. The code is looked
// up, the best match is added to the case, and the scanner is ready for
// the next item. No barcode: find it by its title instead, with the photo.
#pragma once

#include <Window.h>

#include <Bitmap.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "capture/FrameExchange.h"
#include "core/Barcode.h"
#include "core/ImageTools.h"
#include "core/Model.h"

class BBitmap;
class BFilePanel;
class BPopUpMenu;

namespace aircase {

namespace touch { class Presentation; }

class App;
class CameraSource;
class ScanView;
class SkinButton;
class TestCamera;

class ScanWindow : public BWindow {
public:
	ScanWindow(App& app, BWindow* mainWindow);
	~ScanWindow() override;

	void MessageReceived(BMessage* message) override;
	bool QuitRequested() override;
	void FrameResized(float width, float height) override;

	// For the view: the newest preview picture (locked while drawing).
	std::mutex& PreviewLock() { return fPreviewLock; }
	BBitmap* Preview() const { return fPreview; }

private:
	std::unique_ptr<touch::Presentation> fTouch;
	enum Mode {
		kNoCamera,
		kScanning,
		kLookingUp,
		kResult			// added (or already there, or nothing found)
	};

	void _Layout();
	void _StartCamera();
	void _StopCamera();
	void _StartAnalyzer();
	void _StopAnalyzer();
	static status_t _AnalyzerThread(void* data);
	void _Analyze();
	void _UpdatePreview(const VideoFrame& frame);
	std::string _SavePhoto(const ColorImage& image);
	void _Captured(BMessage* message);
	void _LookUp(const std::string& code);
	void _Candidates(BMessage* message);
	void _ItemReady(BMessage* message);
	void _ChooseEdition(int32 index);
	void _ScanFile(const char* path);
	void _Resume();
	void _SetMode(Mode mode);
	void _SetStatus(const char* status, const char* detail = nullptr);
	void _BuildEditionMenu();

	App& fApp;
	BWindow* fMainWindow;
	ScanView* fView;
	SkinButton* fOpenButton;
	SkinButton* fFindButton;
	SkinButton* fDoneButton;
	SkinButton* fUndoButton;
	SkinButton* fEditionButton;
	SkinButton* fSkipButton;
	BPopUpMenu* fEditionMenu;
	BFilePanel* fOpenPanel;

	// Camera and analysis.
	FrameExchange fFrames;
	std::unique_ptr<CameraSource> fCamera;
	std::unique_ptr<TestCamera> fTestCamera;
	thread_id fAnalyzer;
	std::atomic<bool> fQuitAnalyzer;
	std::atomic<bool> fPaused;		// analysis waits while looking up
	std::atomic<bool> fPreviewPending;
	std::atomic<int32> fResetMeter;
	std::mutex fPreviewLock;
	BBitmap* fPreview;
	std::string fCameraName;

	// The current lookup.
	Mode fMode;
	int32 fToken;
	std::string fCode;
	std::string fPhoto;				// relative to the library
	std::vector<std::pair<MediaItem, std::string>> fCandidates;
	int32 fChosen;
	std::string fItemId;			// the item added from this scan
	std::string fFoundId;			// the item on the card (added or found)
	std::unique_ptr<BBitmap> fCardCover;
	std::string fLastCode;
	bigtime_t fLastCodeTime;
};

}	// namespace aircase
