/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "ScanWindow.h"

#include <Beep.h>
#include <Bitmap.h>
#include <BitmapStream.h>
#include <Catalog.h>
#include <File.h>
#include <FindDirectory.h>
#include <FilePanel.h>
#include <MenuItem.h>
#include <Path.h>
#include <PopUpMenu.h>
#include <Screen.h>
#include <TranslationUtils.h>
#include <TranslatorRoster.h>

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <syslog.h>
#include <unistd.h>

#include "App.h"
#include "ImageCache.h"
#include "Librarian.h"
#include "Messages.h"
#include "ScanView.h"
#include "Skin.h"
#include "Touch.h"
#include "SkinControls.h"
#include "capture/CameraMessages.h"
#include "capture/CameraSource.h"
#include "capture/MediaNodes.h"
#include "capture/TestCamera.h"
#include "core/Library.h"

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "Scanner"

namespace aircase {

using skin::S;

namespace {

// What the scanner saw and did, for when a code will not scan: in the
// system log (and on standard error).
void
ScanLog(const char* format, ...)
{
	char line[512];
	va_list args;
	va_start(args, format);
	vsnprintf(line, sizeof(line), format, args);
	va_end(args);
	fprintf(stderr, "airCase scan: %s\n", line);
	syslog(LOG_INFO, "airCase scan: %s", line);
}

enum {
	kMsgCodeFound = 'cdfd',		// "code", "photo" (bool: a clear picture)
	kMsgCaptured = 'cptd',		// a clear picture, no barcode in it
	kMsgReading = 'rdng',		// "clarity", "progress", "steady"
	kMsgOpenPicture = 'opic',
	kMsgFindByTitle = 'fbti',
	kMsgDone = 'done',
	kMsgUndo = 'undo',
	kMsgNext = 'next',
	kMsgEdition = 'edtn',		// "index"
	kMsgOpenFound = 'opfd',
};

// The same code again within this time is the same item still in view.
const bigtime_t kRepeatTime = 8000000;


ColorImage
FromFrame(const VideoFrame& frame)
{
	ColorImage image;
	image.width = frame.width;
	image.height = frame.height;
	image.pixels.resize((size_t)frame.width * frame.height * 4);
	for (int y = 0; y < frame.height; y++) {
		memcpy(&image.pixels[(size_t)y * frame.width * 4],
			frame.pixels.data() + (size_t)y * frame.bytesPerRow, frame.width * 4);
	}
	return image;
}


bool
SaveJpeg(const ColorImage& image, const std::string& path)
{
	BBitmap* bitmap = new BBitmap(BRect(0, 0, image.width - 1, image.height - 1),
		B_RGB32);
	if (bitmap->InitCheck() != B_OK) {
		delete bitmap;
		return false;
	}
	for (int y = 0; y < image.height; y++) {
		uint8* row = (uint8*)bitmap->Bits() + y * bitmap->BytesPerRow();
		memcpy(row, &image.pixels[(size_t)y * image.width * 4], image.width * 4);
		for (int x = 0; x < image.width; x++)
			row[x * 4 + 3] = 255;
	}
	BBitmapStream stream(bitmap);
	BFile file(path.c_str(), B_WRITE_ONLY | B_CREATE_FILE | B_ERASE_FILE);
	status_t status = file.InitCheck();
	if (status == B_OK) {
		status = BTranslatorRoster::Default()->Translate(&stream, nullptr,
			nullptr, &file, B_JPEG_FORMAT);
	}
	BBitmap* back = nullptr;
	stream.DetachBitmap(&back);
	delete back;
	if (status != B_OK)
		unlink(path.c_str());
	return status == B_OK;
}


// Reads the best barcode out of a still picture: whole, then smaller (fine
// detail aliasing in big photos), with the slower, thorough settings.
BarcodeResult
DecodeStill(const GrayImage& gray)
{
	BarcodeOptions options;
	options.angleStepDegrees = 6;
	options.maxAngleDegrees = 42;
	options.linesPerAngle = 40;
	GrayImage scaled;
	const GrayImage* image = &gray;
	if (std::max(gray.width, gray.height) > 2000) {
		Downscale(gray, 2000, scaled);
		image = &scaled;
	}
	BarcodeResult result = DecodeBarcode(*image, options);
	if (!result.IsValid() && std::max(image->width, image->height) > 1000) {
		GrayImage smaller;
		Downscale(*image, 1000, smaller);
		result = DecodeBarcode(smaller, options);
	}
	return result;
}

}	// namespace


// The decoding runs on a thread of its own: it takes 50 to 250 ms a frame,
// while the meter and the preview want every frame.
struct Decoder {
	std::mutex lock;
	std::condition_variable wake;
	GrayImage next;
	bool hasNext = false;
	bool quit = false;
	thread_id thread = -1;
	BMessenger target;
	std::string lastCode;
	int agreeing = 0;
	bigtime_t lastReadTime = 0;
	std::atomic<bool> paused { false };

	static status_t Run(void* data)
	{
		Decoder* self = (Decoder*)data;
		GrayImage image;
		while (true) {
			{
				std::unique_lock<std::mutex> locker(self->lock);
				self->wake.wait(locker, [self] { return self->hasNext || self->quit; });
				if (self->quit)
					return B_OK;
				std::swap(image, self->next);
				self->hasNext = false;
			}
			if (self->paused)
				continue;
			// About a dozen tries a second is plenty, and spares the battery.
			bigtime_t started = system_time();
			BarcodeResult result = DecodeBarcode(image);
			bigtime_t spent = system_time() - started;
			if (spent < 80000)
				snooze(80000 - spent);
			if (!result.IsValid())
				continue;
			// A code read on several lines is trusted at once; one read on a
			// single line must be seen in two frames.
			std::string code = result.text;
			bigtime_t now = system_time();
			if (code == self->lastCode && now - self->lastReadTime < 1500000)
				self->agreeing++;
			else {
				self->lastCode = code;
				self->agreeing = 1;
			}
			self->lastReadTime = now;
			if (self->agreeing == 1) {
				ScanLog("read %s %s on %d line(s), %dx%d",
					BarcodeFormatName(result.format), code.c_str(), result.lines,
					image.width, image.height);
			}
			// Short codes (UPC-E, EAN-8) carry little checking, and random
			// texture passes now and then: they must be seen in three frames.
			bool shortCode = result.format == BarcodeFormat::UPCE
				|| result.format == BarcodeFormat::EAN8;
			if (shortCode ? self->agreeing >= 3
					: (result.lines >= 2 || self->agreeing >= 2)) {
				BMessage found(kMsgCodeFound);
				found.AddString("code", result.format == BarcodeFormat::UPCE
					? result.UpcA().c_str() : code.c_str());
				self->target.SendMessage(&found);
				self->lastCode.clear();
				self->agreeing = 0;
			}
		}
	}
};

static Decoder sDecoder;


ScanWindow::ScanWindow(App& app, BWindow* mainWindow)
	:
	BWindow(BRect(0, 0, 899, 699), B_TRANSLATE("Scan items"),
		B_TITLED_WINDOW, B_ASYNCHRONOUS_CONTROLS),
	fApp(app),
	fMainWindow(mainWindow),
	fEditionMenu(nullptr),
	fOpenPanel(nullptr),
	fAnalyzer(-1),
	fQuitAnalyzer(false),
	fPaused(false),
	fPreviewPending(false),
	fResetMeter(0),
	fPreview(nullptr),
	fMode(kNoCamera),
	fToken(0),
	fChosen(0),
	fLastCodeTime(0)
{
	float scale = skin::Scale();
	BRect screen = BScreen(this).Frame();
	float width = std::min(screen.Width() * 0.8f, 860 * scale);
	float height = std::min(screen.Height() * 0.85f, 690 * scale);
	ResizeTo(width, height);
	SetSizeLimits(540 * scale, 4000, 430 * scale, 4000);
	if (mainWindow != nullptr && mainWindow->Lock()) {
		BRect frame = mainWindow->Frame();
		mainWindow->Unlock();
		MoveTo(frame.left + (frame.Width() - width) / 2,
			frame.top + (frame.Height() - height) / 2);
	} else
		CenterOnScreen();

	fView = new ScanView(*this);
	fView->SetResizingMode(B_FOLLOW_ALL);
	fView->MoveTo(0, 0);
	fView->ResizeTo(Bounds().Width(), Bounds().Height());
	AddChild(fView);

	fOpenButton = new SkinButton("open", B_TRANSLATE("Open picture" B_UTF8_ELLIPSIS),
		new BMessage(kMsgOpenPicture));
	fFindButton = new SkinButton("find", B_TRANSLATE("Find by title" B_UTF8_ELLIPSIS),
		new BMessage(kMsgFindByTitle));
	fDoneButton = new SkinButton("done", B_TRANSLATE("Done"), new BMessage(kMsgDone));
	fUndoButton = new SkinButton("undo", B_TRANSLATE("Take it out"),
		new BMessage(kMsgUndo));
	fEditionButton = new SkinButton("edition", B_TRANSLATE("Other edition"), nullptr);
	fEditionButton->SetGlyph("down");
	fSkipButton = new SkinButton("next", B_TRANSLATE("Open it"),
		new BMessage(kMsgOpenFound));
	for (SkinButton* button : { fOpenButton, fFindButton, fDoneButton, fUndoButton,
			fEditionButton, fSkipButton }) {
		fView->AddChild(button);
		button->SetTarget(this);
	}
	_Layout();
	_SetMode(kNoCamera);
	_SetStatus(B_TRANSLATE("Looking for a camera" B_UTF8_ELLIPSIS));

	sDecoder.target = BMessenger(this);
	sDecoder.quit = false;
	sDecoder.thread = spawn_thread(&Decoder::Run, "airCase decoder",
		B_LOW_PRIORITY + 2, &sDecoder);
	resume_thread(sDecoder.thread);
	_StartCamera();
	_StartAnalyzer();

	// Under MobileShell the scanner fills the screen; Back closes it.
	fTouch.reset(new touch::Presentation(this,
		[this](bool mobile, bool) {
			fView->SetTouch(mobile);
			_Layout();
		},
		[this]() {
			PostMessage(B_QUIT_REQUESTED);
			return true;
		}));
}


ScanWindow::~ScanWindow()
{
	_StopAnalyzer();
	_StopCamera();
	{
		std::lock_guard<std::mutex> locker(sDecoder.lock);
		sDecoder.quit = true;
	}
	sDecoder.wake.notify_all();
	status_t result;
	wait_for_thread(sDecoder.thread, &result);
	sDecoder.thread = -1;
	delete fOpenPanel;
	delete fEditionMenu;
	delete fPreview;
}


bool
ScanWindow::QuitRequested()
{
	if (Librarian* librarian = fApp.GetLibrarian())
		librarian->CancelCurrent();
	return true;
}


void
ScanWindow::FrameResized(float width, float height)
{
	BWindow::FrameResized(width, height);
	if (fTouch != nullptr)
		fTouch->FrameResized();
	_Layout();
}


void
ScanWindow::_Layout()
{
	BRect column = fView->ButtonColumn();
	float height = fView->ButtonHeight();
	float gap = std::max(S(6), (column.Height() - 3 * height) / 2);
	SkinButton* rows[3][2] = {
		{ fOpenButton, fEditionButton },
		{ fFindButton, fUndoButton },
		{ fDoneButton, fSkipButton },
	};
	for (int i = 0; i < 3; i++) {
		for (SkinButton* button : rows[i]) {
			button->MoveTo(column.left, column.top + i * (height + gap));
			button->ResizeTo(column.Width(), height);
		}
	}
}


void
ScanWindow::_SetMode(Mode mode)
{
	fMode = mode;
	bool result = mode == kResult;
	bool added = result && !fItemId.empty();
	// Scanning: open, find, done. A result: other edition, take it out,
	// open it - and scanning goes on behind for the next item.
	// IsHidden(view): the view's own state (plain IsHidden() is also true
	// while the window has not been shown yet).
	auto show = [](BView* view, bool shown) {
		if (shown && view->IsHidden(view))
			view->Show();
		else if (!shown && !view->IsHidden(view))
			view->Hide();
	};
	show(fOpenButton, !result);
	show(fFindButton, !result);
	show(fDoneButton, !result);
	show(fEditionButton, added && fCandidates.size() > 1);
	show(fUndoButton, added);
	show(fSkipButton, result && !fItemId.empty());
	if (result && !added) {
		show(fFindButton, true);
		show(fDoneButton, true);
	}
}


void
ScanWindow::_SetStatus(const char* status, const char* detail)
{
	fView->SetStatus(status, detail);
}


// #pragma mark - camera


void
ScanWindow::_StartCamera()
{
	std::vector<std::string> pictures = TestCamera::PicturesFromEnvironment();
	if (!pictures.empty()) {
		fCameraName = "Test camera";
		fTestCamera.reset(new TestCamera(fFrames, BMessenger(this), pictures));
		fTestCamera->Start();
		return;
	}
	std::vector<InputDevice> devices;
	ListInputDevices(B_MEDIA_RAW_VIDEO, devices);
	const InputDevice* device = ChooseInputDevice(devices, nullptr);
	if (device == nullptr) {
		_SetMode(kNoCamera);
		fView->SetMessage(B_TRANSLATE("No camera was found.\n\nOpen a picture of "
			"the barcode, or find the item by its title."));
		_SetStatus(B_TRANSLATE("No camera"),
			B_TRANSLATE("Connect a camera, or use the buttons on the right."));
		return;
	}
	fCameraName = device->name.String();
	fCamera.reset(new CameraSource(fFrames, BMessenger(this)));
	fCamera->Start(device->node, device->name.String());
	fView->SetMessage(B_TRANSLATE("Starting the camera" B_UTF8_ELLIPSIS));
}


void
ScanWindow::_StopCamera()
{
	if (fCamera != nullptr)
		fCamera->Stop();
	if (fTestCamera != nullptr)
		fTestCamera->Stop();
	fCamera.reset();
	fTestCamera.reset();
}


void
ScanWindow::_StartAnalyzer()
{
	fQuitAnalyzer = false;
	fAnalyzer = spawn_thread(&_AnalyzerThread, "airCase analyzer",
		B_NORMAL_PRIORITY, this);
	if (fAnalyzer >= 0)
		resume_thread(fAnalyzer);
}


void
ScanWindow::_StopAnalyzer()
{
	if (fAnalyzer < 0)
		return;
	fQuitAnalyzer = true;
	status_t result;
	wait_for_thread(fAnalyzer, &result);
	fAnalyzer = -1;
}


status_t
ScanWindow::_AnalyzerThread(void* data)
{
	((ScanWindow*)data)->_Analyze();
	return B_OK;
}


void
ScanWindow::_UpdatePreview(const VideoFrame& frame)
{
	// A smaller copy, mirrored: the user sees it as in a mirror.
	int factor = std::max(1, frame.width / 960);
	int width = frame.width / factor, height = frame.height / factor;
	std::lock_guard<std::mutex> locker(fPreviewLock);
	if (fPreview == nullptr || fPreview->Bounds().IntegerWidth() + 1 != width
			|| fPreview->Bounds().IntegerHeight() + 1 != height) {
		delete fPreview;
		fPreview = new BBitmap(BRect(0, 0, width - 1, height - 1), B_RGB32);
	}
	uint8* bits = (uint8*)fPreview->Bits();
	int32 bpr = fPreview->BytesPerRow();
	for (int y = 0; y < height; y++) {
		const uint32* in = (const uint32*)(frame.pixels.data()
			+ (size_t)y * factor * frame.bytesPerRow);
		uint32* out = (uint32*)(bits + y * bpr);
		for (int x = 0; x < width; x++)
			out[width - 1 - x] = in[x * factor] | 0xff000000;
	}
}


void
ScanWindow::_Analyze()
{
	SteadyMeter meter;
	FrameStacker stacker;
	bigtime_t lastReading = 0;
	int32 resets = fResetMeter;
	bool wasSteady = false;
	int captures = 0;
	bool cropTurn = false;

	while (!fQuitAnalyzer) {
		const VideoFrame* frame = fFrames.TakeNewest();
		if (frame == nullptr || frame->width <= 0) {
			snooze(8000);
			continue;
		}
		_UpdatePreview(*frame);
		if (resets != fResetMeter) {
			resets = fResetMeter;
			meter.Reset();
			stacker.Reset();
			captures = 0;
		}

		// The meter works on a small picture.
		int step = std::max(1, frame->width / 320);
		GrayImage small;
		ToGray(frame->pixels.data(), frame->width, frame->height,
			frame->bytesPerRow, step, small);
		SteadyMeter::Reading reading = meter.Add(small);

		if (!fPaused) {
			// Frames worth decoding: not blurred by moving.
			if (reading.motion < 12 && reading.clarity > 0.25) {
				std::unique_lock<std::mutex> locker(sDecoder.lock, std::try_to_lock);
				if (locker.owns_lock()) {
					// Large frames: halved whole, and every other time the
					// middle at full size, where a small code (a cassette's,
					// a CD single's) has enough pixels for each bar.
					if (frame->width > 1600 && (cropTurn = !cropTurn)) {
						int left = frame->width * 12 / 100, top = frame->height / 10;
						ToGray(frame->pixels.data() + (size_t)top * frame->bytesPerRow
								+ (size_t)left * 4, frame->width - 2 * left,
							frame->height - 2 * top, frame->bytesPerRow, 1,
							sDecoder.next);
					} else {
						ToGray(frame->pixels.data(), frame->width, frame->height,
							frame->bytesPerRow, frame->width > 1600 ? 2 : 1,
							sDecoder.next);
					}
					sDecoder.hasNext = true;
					locker.unlock();
					sDecoder.wake.notify_one();
				}
			}
			if (reading.steady)
				stacker.Add(FromFrame(*frame), small);
			else if (wasSteady && reading.motion > 15)
				stacker.Reset();
			wasSteady = reading.steady;

			// Held long enough: one clear picture, read thoroughly.
			if (reading.progress >= 1 && captures == 0) {
				captures++;
				ColorImage clear;
				if (stacker.Result(clear) || (clear = FromFrame(*frame), true)) {
					GrayImage gray;
					ToGray(clear, gray);
					BarcodeResult result = DecodeStill(gray);
					if ((result.format == BarcodeFormat::UPCE
							|| result.format == BarcodeFormat::EAN8)
						&& result.lines < 3)
						result = BarcodeResult();	// too likely a false read
					ScanLog("held still: %dx%d picture, %s%s", gray.width,
						gray.height, result.IsValid() ? "read " : "no code read",
						result.IsValid() ? result.text.c_str() : "");
					std::string name = "images/scan-" + Library::NewId() + ".jpg";
					bool saved = SaveJpeg(clear, fApp.GetLibrary().PathFor(name));
					BMessage message(result.IsValid() ? kMsgCodeFound : kMsgCaptured);
					if (result.IsValid()) {
						message.AddString("code", result.format == BarcodeFormat::UPCE
							? result.UpcA().c_str() : result.text.c_str());
					}
					if (saved)
						message.AddString("photo", name.c_str());
					BMessenger(this).SendMessage(&message);
				}
			}
			// Another picture once something has moved: not again and again
			// of a still room as the camera's noise lets the meter dip.
			if (reading.progress < 0.2 && reading.motion > 15)
				captures = 0;
		}

		bigtime_t now = system_time();
		if (now - lastReading > 30000) {
			lastReading = now;
			BMessage message(kMsgReading);
			message.AddFloat("clarity", reading.clarity);
			message.AddFloat("progress", fPaused ? 0 : reading.progress);
			message.AddBool("steady", reading.steady);
			BMessenger(this).SendMessage(&message);
		}
	}
}


// #pragma mark - lookups


void
ScanWindow::_LookUp(const std::string& code)
{
	fCode = code;
	fLastCode = code;
	fLastCodeTime = system_time();
	fItemId.clear();
	fCandidates.clear();
	fPaused = true;
	sDecoder.paused = true;
	fView->Flash();
	beep();

	ScanLog("looking up %s", code.c_str());
	// Already in the case?
	MediaItem existing;
	if (fApp.GetLibrary().FindBarcode(code, existing)) {
		fItemId.clear();
		_SetMode(kResult);
		fSkipButton->Show();
		fFoundId = existing.id;
		BBitmap* cover = ImageCache::Load(
			fApp.GetLibrary().PathFor(existing.CoverPath()), 400);
		fCardCover.reset(cover);
		fView->SetCard(&existing, cover, B_TRANSLATE("It is in your case already."));
		_SetStatus(B_TRANSLATE("Already on the shelf"));
		if (!fPhoto.empty()) {
			unlink(fApp.GetLibrary().PathFor(fPhoto).c_str());
			fPhoto.clear();
		}
		_Resume();
		return;
	}

	_SetMode(kLookingUp);
	fView->SetCard(nullptr, nullptr, nullptr);
	BString detail(B_TRANSLATE("Barcode %code%"));
	detail.ReplaceFirst("%code%", code.c_str());
	_SetStatus(B_TRANSLATE("Looking it up" B_UTF8_ELLIPSIS), detail.String());
	BMessage request(kMsgFindCode);
	request.AddString("code", code.c_str());
	request.AddInt32("token", ++fToken);
	fApp.LibrarianMessenger().SendMessage(&request, this);
}


void
ScanWindow::_Candidates(BMessage* message)
{
	if (message->GetInt32("token", 0) != fToken || fMode != kLookingUp)
		return;
	json list = json::parse(message->GetString("candidates", "[]"), nullptr, false);
	fCandidates.clear();
	if (list.is_array()) {
		for (const json& entry : list) {
			MediaItem item;
			FromJson(entry.value("item", json::object()), item);
			fCandidates.push_back({ item, entry.value("summary", std::string()) });
		}
	}
	if (fCandidates.empty()) {
		const char* error = nullptr;
		message->FindString("error", &error);
		fItemId.clear();
		fFoundId.clear();
		_SetMode(kResult);
		ScanLog("nothing found for %s: %s", fCode.c_str(),
			error != nullptr && error[0] != '\0' ? error : "no match");
		bool failed = error != nullptr && error[0] != '\0';
		BString status(failed ? B_TRANSLATE("Could not look up %code%")
			: B_TRANSLATE("Nothing found for %code%"));
		status.ReplaceFirst("%code%", fCode.c_str());
		// The lookup failed rather than found nothing: let the same item
		// be scanned again at once.
		if (failed)
			fLastCode.clear();
		_SetStatus(status.String(), error != nullptr && error[0] != '\0' ? error
			: B_TRANSLATE("Find it by its title instead, or try the next item."));
		_Resume();
		return;
	}
	_ChooseEdition(0);
}


void
ScanWindow::_ChooseEdition(int32 index)
{
	if (index < 0 || index >= (int32)fCandidates.size())
		return;
	fChosen = index;
	MediaItem item = fCandidates[index].first;
	if (!fItemId.empty()) {
		// Replacing the edition added a moment ago: keep its place.
		MediaItem added;
		if (fApp.GetLibrary().Get(fItemId, added)) {
			item.id = added.id;
			item.added = added.added;
			item.photoFile = added.photoFile;
		}
	}
	_SetMode(kLookingUp);
	_SetStatus(B_TRANSLATE("Fetching the details" B_UTF8_ELLIPSIS),
		fCandidates[index].second.c_str());
	fView->SetCard(&item, nullptr, nullptr);
	BMessage request(kMsgCompleteItem);
	request.AddString("item", ToJson(item).dump().c_str());
	request.AddInt32("token", ++fToken);
	fApp.LibrarianMessenger().SendMessage(&request, this);
}


void
ScanWindow::_ItemReady(BMessage* message)
{
	if (message->GetInt32("token", 0) != fToken)
		return;
	MediaItem item;
	json value = json::parse(message->GetString("item", "{}"), nullptr, false);
	if (!value.is_object())
		return;
	FromJson(value, item);
	if (item.barcode.empty())
		item.barcode = fCode;
	if (!fPhoto.empty()) {
		if (item.photoFile.empty())
			item.photoFile = fPhoto;
		else
			unlink(fApp.GetLibrary().PathFor(fPhoto).c_str());
		fPhoto.clear();
	}
	bool replacing = !fItemId.empty();
	fItemId = item.id;
	fFoundId = item.id;
	BMessage store(kMsgStoreItem);
	store.AddString("item", ToJson(item).dump().c_str());
	be_app->PostMessage(&store);

	_BuildEditionMenu();
	_SetMode(kResult);
	BBitmap* cover = ImageCache::Load(fApp.GetLibrary().PathFor(item.CoverPath()),
		400);
	fCardCover.reset(cover);
	BString note;
	if (fCandidates.size() > 1)
		note = fCandidates[fChosen].second.c_str();
	fView->SetCard(&item, cover, note.String());
	const char* error = nullptr;
	if (message->FindString("error", &error) == B_OK && error[0] != '\0')
		_SetStatus(B_TRANSLATE("Added, without all the details"), error);
	else
		_SetStatus(replacing ? B_TRANSLATE("Changed to that edition")
			: B_TRANSLATE("Added to your case"),
			B_TRANSLATE("Hold up the next item when you are ready."));
	_Resume();
}


void
ScanWindow::_BuildEditionMenu()
{
	BPopUpMenu* old = fEditionMenu;
	fEditionMenu = new BPopUpMenu("editions", false, false);
	for (size_t i = 0; i < fCandidates.size() && i < 24; i++) {
		const MediaItem& item = fCandidates[i].first;
		BString label(fCandidates[i].second.c_str());
		if (label.Length() == 0) {
			label = item.title.c_str();
			if (!item.format.empty())
				label << " \xc2\xb7 " << item.format.c_str();
		}
		BMessage* message = new BMessage(kMsgEdition);
		message->AddInt32("index", (int32)i);
		BMenuItem* menuItem = new BMenuItem(label.String(), message);
		menuItem->SetMarked((int32)i == fChosen);
		fEditionMenu->AddItem(menuItem);
	}
	fEditionMenu->SetTargetForItems(this);
	fEditionButton->SetMenu(fEditionMenu);
	delete old;
}


void
ScanWindow::_Resume()
{
	fPaused = false;
	sDecoder.paused = false;
	fResetMeter++;
}


void
ScanWindow::_ScanFile(const char* path)
{
	BBitmap* bitmap = BTranslationUtils::GetBitmapFile(path);
	if (bitmap == nullptr) {
		_SetStatus(B_TRANSLATE("That picture could not be opened."));
		return;
	}
	BBitmap converted(bitmap->Bounds(), B_RGB32);
	converted.ImportBits(bitmap);
	fView->SetFrozen(bitmap);
	ColorImage color;
	color.width = converted.Bounds().IntegerWidth() + 1;
	color.height = converted.Bounds().IntegerHeight() + 1;
	color.pixels.resize((size_t)color.width * color.height * 4);
	for (int y = 0; y < color.height; y++) {
		memcpy(&color.pixels[(size_t)y * color.width * 4],
			(uint8*)converted.Bits() + y * converted.BytesPerRow(), color.width * 4);
	}
	GrayImage gray;
	ToGray(color, gray);
	BarcodeResult result = DecodeStill(gray);
	if (!result.IsValid()) {
		GrayImage turned;
		Rotate90(gray, turned);
		result = DecodeStill(turned);
	}
	if (!result.IsValid()) {
		fView->SetCard(nullptr, nullptr, nullptr);
		_SetMode(kResult);
		fItemId.clear();
		fFoundId.clear();
		_SetStatus(B_TRANSLATE("No barcode in that picture"),
			B_TRANSLATE("Try a sharper, closer picture, or find the item by its "
				"title."));
		return;
	}
	// Keep the picture: an item without a cover online shows it.
	std::string name = "images/scan-" + Library::NewId() + ".jpg";
	if (SaveJpeg(color, fApp.GetLibrary().PathFor(name)))
		fPhoto = name;
	_LookUp(result.format == BarcodeFormat::UPCE ? result.UpcA() : result.text);
}


void
ScanWindow::MessageReceived(BMessage* message)
{
	if (fTouch != nullptr && fTouch->Handle(message))
		return;
	switch (message->what) {
		case kMsgCameraStarted:
			fView->SetMessage(nullptr);
			fView->SetLive(true);
			fMode = kScanning;
			_SetMode(kScanning);
			_SetStatus(B_TRANSLATE("Hold the barcode up to the camera"),
				B_TRANSLATE("Keep it still until the bar fills. The back of a "
					"record, CD, tape or book has it."));
			break;
		case kMsgCameraFailed:
		{
			fView->SetLive(false);
			BString text(message->GetString("error", ""));
			fView->SetMessage(text.String());
			_SetStatus(B_TRANSLATE("The camera did not start"),
				B_TRANSLATE("Open a picture of the barcode, or find the item by "
					"its title."));
			break;
		}
		case kMsgReading:
			fView->SetReading(message->GetFloat("clarity", 0),
				message->GetFloat("progress", 0), message->GetBool("steady", false));
			break;
		case kMsgCodeFound:
		{
			if (fPaused || fMode == kLookingUp)
				break;
			std::string code = message->GetString("code", "");
			const char* photo = nullptr;
			bool hasPhoto = message->FindString("photo", &photo) == B_OK;
			if (code == fLastCode && system_time() - fLastCodeTime < kRepeatTime) {
				// Still the same item in front of the camera.
				fLastCodeTime = system_time();
				if (hasPhoto)
					unlink(fApp.GetLibrary().PathFor(photo).c_str());
				break;
			}
			if (!fPhoto.empty())
				unlink(fApp.GetLibrary().PathFor(fPhoto).c_str());
			fPhoto = hasPhoto ? photo : "";
			_LookUp(code);
			break;
		}
		case kMsgCaptured:
		{
			// A clear picture without a barcode we could read: the last few
			// are kept in the temporary folder, to see why.
			const char* photo = nullptr;
			if (message->FindString("photo", &photo) == B_OK) {
				BPath temp;
				std::string from = fApp.GetLibrary().PathFor(photo);
				if (find_directory(B_SYSTEM_TEMP_DIRECTORY, &temp) == B_OK) {
					static int sUnread = 0;
					BString name;
					name.SetToFormat("airCase-unread-%d.jpg", sUnread++ % 4);
					temp.Append(name.String());
					if (rename(from.c_str(), temp.Path()) == 0)
						ScanLog("kept the unread picture as %s", temp.Path());
					else
						unlink(from.c_str());
				} else
					unlink(from.c_str());
			}
			if (fMode == kScanning) {
				_SetStatus(B_TRANSLATE("No barcode read"),
					B_TRANSLATE("Show the barcode printed on the item (12 or 13 "
						"digits), not a shop's price sticker. Blurred? Hold it a "
						"little further away - or find it by its title."));
			}
			break;
		}
		case kMsgCandidates:
			_Candidates(message);
			break;
		case kMsgItemReady:
			_ItemReady(message);
			break;
		case kMsgEdition:
			_ChooseEdition(message->GetInt32("index", 0));
			break;
		case kMsgUndo:
			if (!fItemId.empty()) {
				BMessage remove(kMsgRemoveItem);
				remove.AddString("id", fItemId.c_str());
				be_app->PostMessage(&remove);
				fItemId.clear();
				fFoundId.clear();
				fLastCode.clear();
				fView->SetCard(nullptr, nullptr, nullptr);
				fCardCover.reset();
				_SetMode(kScanning);
				_SetStatus(B_TRANSLATE("Taken out again"),
					B_TRANSLATE("Hold up the next item when you are ready."));
			}
			break;
		case kMsgOpenFound:
			if (!fFoundId.empty() && fMainWindow != nullptr) {
				BMessage open(kMsgOpenItem);
				open.AddString("id", fFoundId.c_str());
				fMainWindow->PostMessage(&open);
				fMainWindow->Activate();
			}
			break;
		case kMsgNext:
			fView->SetCard(nullptr, nullptr, nullptr);
			_SetMode(fCamera != nullptr || fTestCamera != nullptr ? kScanning
				: kNoCamera);
			_Resume();
			break;
		case kMsgFindByTitle:
			// Pass on a code only when nothing was found for it.
			fApp.ShowAddWindow(fMode == kResult && fItemId.empty()
				&& fFoundId.empty() && !fCode.empty() ? fCode.c_str() : nullptr);
			break;
		case kMsgOpenPicture:
			if (fOpenPanel == nullptr) {
				fOpenPanel = new BFilePanel(B_OPEN_PANEL, new BMessenger(this),
					nullptr, B_FILE_NODE, false);
			}
			fOpenPanel->Show();
			break;
		case B_REFS_RECEIVED:
		{
			entry_ref ref;
			if (message->FindRef("refs", &ref) == B_OK) {
				BPath path(&ref);
				_ScanFile(path.Path());
			}
			break;
		}
		case kScriptScanFile:
			_ScanFile(message->GetString("path", ""));
			break;
		case kMsgItemRemoved:
			if (message->GetString("id", "") == fItemId) {
				fItemId.clear();
				fFoundId.clear();
				fView->SetCard(nullptr, nullptr, nullptr);
				_SetMode(kScanning);
			}
			break;
		case kMsgItemAdded:
		case kMsgItemChanged:
		{
			// The cover arrived with the item: show it on the card.
			std::string id = message->GetString("id", "");
			MediaItem item;
			if (id == fItemId && fApp.GetLibrary().Get(id, item)) {
				BBitmap* cover = ImageCache::Load(
					fApp.GetLibrary().PathFor(item.CoverPath()), 400);
				fCardCover.reset(cover);
				BString note;
				if (fCandidates.size() > 1)
					note = fCandidates[fChosen].second.c_str();
				fView->SetCard(&item, cover, note.String());
			}
			break;
		}
		case kMsgDone:
			PostMessage(B_QUIT_REQUESTED);
			break;
		default:
			BWindow::MessageReceived(message);
	}
}

}	// namespace aircase
