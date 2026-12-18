/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "MainWindow.h"

#include <Alert.h>
#include <Application.h>
#include <Catalog.h>
#include <GradientLinear.h>
#include <MenuItem.h>
#include <PopUpMenu.h>
#include <Screen.h>

#include <algorithm>
#include <cmath>

#include "App.h"
#include "DetailView.h"
#include "ImageCache.h"
#include "Messages.h"
#include "Touch.h"
#include "ShelfView.h"
#include "Skin.h"
#include "SkinControls.h"

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "MainWindow"

namespace aircase {

using skin::S;

namespace {

const char* kFilterLabels[] = { "All", "Vinyl", "CDs", "Tapes", "MiniDiscs",
	"Books" };

}	// namespace


// #pragma mark - HeaderBar


HeaderBar::HeaderBar()
	:
	BView("header", B_WILL_DRAW | B_FRAME_EVENTS | B_FULL_UPDATE_ON_RESIZE),
	fOpenMode(false),
	fTouch(false),
	fPhone(false)
{
	SetViewColor(B_TRANSPARENT_COLOR);

	fAppMenu = new BPopUpMenu("app", false, false);
	fAppMenu->AddItem(new BMenuItem(B_TRANSLATE("Scan items" B_UTF8_ELLIPSIS),
		new BMessage(kMsgScan), 'N'));
	fAppMenu->AddItem(new BMenuItem(B_TRANSLATE("Find or enter an item"
		B_UTF8_ELLIPSIS), new BMessage(kMsgAddByHand), 'F', B_SHIFT_KEY));
	fAppMenu->AddSeparatorItem();
	fAppMenu->AddItem(new BMenuItem(B_TRANSLATE("Discogs account" B_UTF8_ELLIPSIS),
		new BMessage(kMsgDiscogs)));
	fAppMenu->AddSeparatorItem();
	fAppMenu->AddItem(new BMenuItem(B_TRANSLATE("About airCase"),
		new BMessage(B_ABOUT_REQUESTED)));
	fAppMenu->AddItem(new BMenuItem(B_TRANSLATE("Quit"),
		new BMessage(B_QUIT_REQUESTED), 'Q'));

	fMenuButton = new SkinButton("menu", "", nullptr);
	fMenuButton->SetGlyph("menu");
	fMenuButton->SetMenu(fAppMenu);
	fScanButton = new SkinButton("scan", B_TRANSLATE("Scan"),
		new BMessage(kMsgScan));
	fScanButton->SetGlyph("camera");
	fAddButton = new SkinButton("add", "", new BMessage(kMsgAddByHand));
	fAddButton->SetGlyph("plus");
	fBackButton = new SkinButton("back", B_TRANSLATE("Shelf"),
		new BMessage(kMsgCloseItem));
	fBackButton->SetGlyph("back");

	fFilter = new SkinSegmented("filter", new BMessage(kMsgFilter));
	for (const char* label : kFilterLabels)
		fFilter->AddSegment(B_TRANSLATE_NOCOLLECT(label));

	fSortMenu = new BPopUpMenu("sort", false, false);
	for (int key = 0; key < (int)SortKey::Count; key++) {
		BMessage* message = new BMessage(kMsgSort);
		message->AddInt32("key", key);
		fSortMenu->AddItem(new BMenuItem(
			B_TRANSLATE_NOCOLLECT(SortKeyName((SortKey)key)), message));
	}
	fSortMenu->SetRadioMode(false);
	fSortButton = new SkinButton("sort", "", nullptr);
	fSortButton->SetMenu(fSortMenu);
	fDirectionButton = new SkinButton("direction", "",
		new BMessage(kMsgSortDirection));
	fDirectionButton->SetGlyph("down");

	fSearch = new SearchField("search", new BMessage(kMsgSearchChanged));

	for (BView* view : { (BView*)fMenuButton, (BView*)fScanButton,
			(BView*)fAddButton, (BView*)fBackButton, (BView*)fFilter,
			(BView*)fSortButton, (BView*)fDirectionButton, (BView*)fSearch })
		AddChild(view);
	fBackButton->Hide();
}


float
HeaderBar::PreferredHeight() const
{
	if (fPhone)
		return floorf(touch::Target() * 2 + S(24));
	if (fTouch)
		return floorf(touch::Target() + S(14));
	return floorf(S(50));
}


void
HeaderBar::SetTouch(bool touch, bool phone)
{
	if (fTouch == touch && fPhone == phone)
		return;
	fTouch = touch;
	fPhone = phone;
	_Layout();
	Invalidate();
}


void
HeaderBar::AttachedToWindow()
{
	BView::AttachedToWindow();
	fAppMenu->SetTargetForItems(Window());
	fSortMenu->SetTargetForItems(Window());
	_Layout();
}


void
HeaderBar::SetOpenMode(bool open)
{
	if (open == fOpenMode)
		return;
	fOpenMode = open;
	if (open) {
		fBackButton->Show();
		fMenuButton->Hide();
	} else {
		fBackButton->Hide();
		fMenuButton->Show();
	}
	fFilter->SetEnabled(!open);
	fSortButton->SetEnabled(!open);
	fDirectionButton->SetEnabled(!open);
	_Layout();
	Invalidate();
}


void
HeaderBar::UpdateSort(SortKey key, bool descending, int type)
{
	// "Recently read" with books shown, "Recently listened" with music.
	BString label(B_TRANSLATE_NOCOLLECT(SortKeyName(key, type)));
	fSortButton->SetLabel(label.String());
	fDirectionButton->SetGlyph(descending ? "down" : "up");
	for (int32 i = 0; i < fSortMenu->CountItems(); i++) {
		BMenuItem* item = fSortMenu->ItemAt(i);
		item->SetMarked(i == (int32)key);
		item->SetLabel(B_TRANSLATE_NOCOLLECT(SortKeyName((SortKey)i, type)));
	}
	_Layout();
}


void
HeaderBar::UpdateCounts(const int counts[], int total)
{
	// Counts in the labels would make the control jump; keep them plain.
	(void)counts;
	(void)total;
}


void
HeaderBar::FrameResized(float width, float height)
{
	_Layout();
	Invalidate();
}


void
HeaderBar::_Layout()
{
	if (fTouch) {
		_LayoutTouch();
		return;
	}
	BRect bounds = Bounds();
	float height = S(30);
	float top = floorf((bounds.Height() - height) / 2);
	float gap = S(8);
	float x = S(10);
	auto place = [&](BView* view, float width) {
		view->MoveTo(x, top);
		view->ResizeTo(width, height);
		x += width + gap;
	};
	float w;
	if (fOpenMode) {
		fBackButton->GetPreferredSize(&w, nullptr);
		place(fBackButton, w);
	} else
		place(fMenuButton, S(36));
	fScanButton->GetPreferredSize(&w, nullptr);
	float leftEnd = x;
	place(fScanButton, w);
	place(fAddButton, S(36));
	leftEnd = x;

	// From the right: search, direction, sort.
	float right = bounds.right - S(10);
	float searchWidth = std::min(S(200), bounds.Width() * 0.18f);
	float filterWidth;
	fFilter->GetPreferredSize(&filterWidth, nullptr);
	float sortWidth;
	fSortButton->GetPreferredSize(&sortWidth, nullptr);
	sortWidth = std::max(sortWidth, S(110));
	float needed = filterWidth + sortWidth + S(36) + searchWidth + gap * 4;
	bool showSearch = right - leftEnd >= needed;
	if (!showSearch)
		searchWidth = 0;
	if (showSearch) {
		fSearch->MoveTo(right - searchWidth, top + S(2));
		fSearch->ResizeTo(searchWidth, height - S(4));
		if (fSearch->IsHidden(fSearch))
			fSearch->Show();
		right -= searchWidth + gap * 2;
	} else if (!fSearch->IsHidden(fSearch))
		fSearch->Hide();
	fDirectionButton->MoveTo(right - S(32), top);
	fDirectionButton->ResizeTo(S(32), height);
	right -= S(32) + 1;
	fSortButton->MoveTo(right - sortWidth, top);
	fSortButton->ResizeTo(sortWidth, height);
	right -= sortWidth + gap * 2;

	// The filter in the middle of what is left, shrunk if it must be.
	float available = right - leftEnd;
	float width = std::min(filterWidth, available);
	float center = std::max(leftEnd + width / 2,
		std::min(bounds.Width() / 2, right - width / 2));
	fFilter->MoveTo(floorf(center - width / 2), top);
	fFilter->ResizeTo(std::max(S(60), width), height);
}


void
HeaderBar::_LayoutTouch()
{
	// Every button at least a finger wide and high. A phone has two rows:
	// the commands and the search, then the kinds and the order.
	BRect bounds = Bounds();
	float target = touch::Target();
	float gap = S(8);
	float margin = S(10);
	float rowTop = floorf(S(7));
	auto place = [&](BView* view, float x, float y, float width) {
		view->MoveTo(x, y);
		view->ResizeTo(width, target);
	};
	auto preferred = [&](BView* view) {
		float w;
		view->GetPreferredSize(&w, nullptr);
		return std::max(target, w + S(12));
	};
	float x = margin;
	BView* first = fOpenMode ? (BView*)fBackButton : (BView*)fMenuButton;
	float firstWidth = fOpenMode ? preferred(fBackButton) : target;
	place(first, x, rowTop, firstWidth);
	x += firstWidth + gap;
	float scanWidth = preferred(fScanButton);
	place(fScanButton, x, rowTop, scanWidth);
	x += scanWidth + gap;
	place(fAddButton, x, rowTop, target);
	x += target + gap;
	float right = bounds.right - margin;
	float sortWidth = std::max(target * 2, std::min(preferred(fSortButton),
		target * (fPhone ? 3.2f : 4.5f)));

	if (fPhone) {
		// Row one: the search fills what is left.
		fSearch->MoveTo(x + gap, rowTop + S(3));
		fSearch->ResizeTo(std::max(target, right - x - gap), target - S(6));
		if (fSearch->IsHidden(fSearch))
			fSearch->Show();
		// Row two: the kinds, then the order.
		float y = rowTop + target + S(10);
		place(fDirectionButton, right - target, y, target);
		place(fSortButton, right - target - 1 - sortWidth, y, sortWidth);
		float filterRight = right - target - 1 - sortWidth - gap;
		place(fFilter, margin, y, std::max(target, filterRight - margin));
		return;
	}

	place(fDirectionButton, right - target, rowTop, target);
	right -= target + 1;
	place(fSortButton, right - sortWidth, rowTop, sortWidth);
	right -= sortWidth + gap * 2;
	float filterWidth;
	fFilter->GetPreferredSize(&filterWidth, nullptr);
	filterWidth = std::max(filterWidth, target * kMediaTypeCount);
	float searchWidth = std::min(S(220), right - x - filterWidth - gap * 2);
	if (searchWidth >= target * 2.5f) {
		fSearch->MoveTo(right - searchWidth, rowTop + S(3));
		fSearch->ResizeTo(searchWidth, target - S(6));
		if (fSearch->IsHidden(fSearch))
			fSearch->Show();
		right -= searchWidth + gap * 2;
	} else if (!fSearch->IsHidden(fSearch))
		fSearch->Hide();
	float width = std::min(filterWidth, right - x);
	float center = std::max(x + width / 2,
		std::min(bounds.Width() / 2, right - width / 2));
	place(fFilter, floorf(center - width / 2), rowTop, std::max(target, width));
}


void
HeaderBar::Draw(BRect updateRect)
{
	DrawBackdrop(this, Bounds());
}


void
HeaderBar::DrawBackdrop(BView* target, BRect area)
{
	// Leather over a soft top light, stitched along the bottom.
	BRect bounds = Bounds();
	target->PushState();
	skin::FillTiled(target, bounds, skin::Leather(), BPoint(0, 0));
	target->SetDrawingMode(B_OP_ALPHA);
	target->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	BGradientLinear light(bounds.LeftTop(), bounds.LeftBottom());
	light.AddColor(make_color(255, 225, 190, 46), 0);
	light.AddColor(make_color(255, 225, 190, 0), 110);
	light.AddColor(make_color(0, 0, 0, 30), 200);
	light.AddColor(make_color(0, 0, 0, 90), 255);
	target->FillRect(bounds, light);
	target->SetHighColor(make_color(255, 225, 190, 60));
	target->StrokeLine(bounds.LeftTop(), bounds.RightTop());
	// Stitches: a light thread over its own shadow in the leather.
	float y = bounds.bottom - S(6);
	float pen = std::max(1.0f, S(1.2f));
	target->SetPenSize(pen);
	target->SetLineMode(B_ROUND_CAP, B_ROUND_JOIN);
	for (float x = S(6); x < bounds.right - S(4); x += S(10)) {
		target->SetHighColor(make_color(0, 0, 0, 110));
		target->StrokeLine(BPoint(x, y + pen), BPoint(x + S(5), y + pen));
		target->SetHighColor(make_color(236, 206, 160, 170));
		target->StrokeLine(BPoint(x, y), BPoint(x + S(5), y));
	}
	target->SetPenSize(1);
	target->SetHighColor(make_color(18, 9, 3, 255));
	target->StrokeLine(bounds.LeftBottom(), bounds.RightBottom());
	target->PopState();
}


// #pragma mark - MainWindow


MainWindow::MainWindow(App& app)
	:
	BWindow(BRect(80, 60, 1180, 820), "airCase", B_DOCUMENT_WINDOW,
		B_ASYNCHRONOUS_CONTROLS),
	fApp(app),
	fDetail(nullptr),
	fPhone(false)
{
	SetSizeLimits(S(480), 100000, S(360), 100000);
	json settings = app.Settings();
	if (settings.contains("frame") && settings["frame"].is_array()
		&& settings["frame"].size() == 4) {
		BRect frame(settings["frame"][0].get<float>(),
			settings["frame"][1].get<float>(), settings["frame"][2].get<float>(),
			settings["frame"][3].get<float>());
		BRect screen = BScreen(this).Frame();
		if (frame.IsValid() && screen.Contains(frame.LeftTop() + BPoint(40, 20))) {
			MoveTo(frame.LeftTop());
			ResizeTo(frame.Width(), frame.Height());
		}
	} else {
		// First start: most of the screen, centred.
		BRect screen = BScreen(this).Frame();
		float width = std::min(screen.Width() * 0.85f, S(1300));
		float height = std::min(screen.Height() * 0.85f, S(860));
		ResizeTo(width, height);
		CenterOnScreen();
	}
	if (settings.contains("filter") && settings["filter"].is_number())
		fOptions.type = std::clamp(settings["filter"].get<int>(), -1,
			kMediaTypeCount - 1);
	if (settings.contains("sort") && settings["sort"].is_number())
		fOptions.sort = (SortKey)std::clamp(settings["sort"].get<int>(), 0,
			(int)SortKey::Count - 1);
	if (settings.contains("descending") && settings["descending"].is_boolean())
		fOptions.descending = settings["descending"].get<bool>();

	fHeader = new HeaderBar();
	fShelf = new ShelfView(app);
	BView* root = new BView(Bounds(), "root", B_FOLLOW_ALL, 0);
	root->SetViewColor(B_TRANSPARENT_COLOR);
	AddChild(root);
	root->AddChild(fHeader);
	root->AddChild(fShelf);
	_Layout();
	fHeader->Filter()->SetSelected(fOptions.type + 1);
	fHeader->UpdateSort(fOptions.sort, fOptions.descending, fOptions.type);

	AddShortcut('N', B_COMMAND_KEY, new BMessage(kMsgScan));
	AddShortcut('F', B_COMMAND_KEY | B_SHIFT_KEY, new BMessage(kMsgAddByHand));
	AddShortcut('F', B_COMMAND_KEY, new BMessage('fsrc'));
	for (int i = 0; i <= kMediaTypeCount; i++) {
		BMessage* filter = new BMessage(kMsgFilter);
		filter->AddInt32("type", i - 1);
		AddShortcut('1' + i, B_COMMAND_KEY, filter);
	}
	_Requery();
	fShelf->MakeFocus(true);

	// Under MobileShell: the same window, fitted to the screen. The shell's
	// Back gesture closes an open item; on the shelves it leaves the app.
	fTouch.reset(new touch::Presentation(this,
		[this](bool mobile, bool phone) { _SetTouch(mobile, phone); },
		[this]() {
			if (fDetail == nullptr)
				return false;
			PostMessage(kMsgCloseItem);
			return true;
		}));
}


MainWindow::~MainWindow()
{
}


void
MainWindow::_SetTouch(bool mobile, bool phone)
{
	fPhone = phone;
	skin::SetTouch(mobile);
	fHeader->SetTouch(mobile, phone);
	if (fDetail != nullptr) {
		fDetail->SetPhone(phone);
		fDetail->TouchChanged();
	}
	_Layout();
}


void
MainWindow::_Layout()
{
	BRect bounds = Bounds();
	float headerHeight = fHeader->PreferredHeight();
	fHeader->MoveTo(0, 0);
	fHeader->ResizeTo(bounds.Width(), headerHeight - 1);
	fShelf->MoveTo(0, headerHeight);
	fShelf->ResizeTo(bounds.Width(), bounds.Height() - headerHeight);
	if (fDetail != nullptr) {
		fDetail->MoveTo(0, headerHeight);
		fDetail->ResizeTo(bounds.Width(), bounds.Height() - headerHeight);
	}
}


void
MainWindow::FrameResized(float width, float height)
{
	BWindow::FrameResized(width, height);
	if (fTouch != nullptr)
		fTouch->FrameResized();
	_Layout();
}


void
MainWindow::StoreSettings()
{
	// While the shell has the window, its desktop frame.
	BRect frame = fTouch != nullptr ? fTouch->DesktopFrame() : Frame();
	fApp.SetSetting("frame", { frame.left, frame.top, frame.right, frame.bottom });
	fApp.SetSetting("filter", fOptions.type);
	fApp.SetSetting("sort", (int)fOptions.sort);
	fApp.SetSetting("descending", fOptions.descending);
}


bool
MainWindow::QuitRequested()
{
	// Closing the main window quits the application, which saves the
	// settings (this window's frame among them) and then closes it.
	if (fApp.IsQuitting())
		return true;
	be_app->PostMessage(B_QUIT_REQUESTED);
	return false;
}


void
MainWindow::_Requery()
{
	fOptions.search = fHeader->Search()->Text();
	std::vector<MediaItem> items = fApp.GetLibrary().Query(fOptions);
	fShelf->SetItems(items, fOptions.sort, fOptions.type);
	if (items.empty()) {
		if (fApp.GetLibrary().Count() == 0)
			fShelf->SetEmptyMessage(B_TRANSLATE("Your case is empty.\n\nClick "
				"Scan and hold a record, CD, tape, MiniDisc or book up to the "
				"camera, barcode first. Or click + to find it by its title."));
		else if (!fOptions.search.empty())
			fShelf->SetEmptyMessage(B_TRANSLATE("Nothing on these shelves "
				"matches your search."));
		else
			fShelf->SetEmptyMessage(B_TRANSLATE("No items of this kind yet."));
	}
	BString title("airCase");
	if (fApp.GetLibrary().Count() > 0) {
		title << " \xe2\x80\x94 " << (int32)items.size();
		title << (items.size() == 1 ? B_TRANSLATE(" item") : B_TRANSLATE(" items"));
	}
	SetTitle(title.String());
}


void
MainWindow::_OpenItem(const std::string& id)
{
	if (fDetail != nullptr)
		return;
	MediaItem item;
	if (!fApp.GetLibrary().Get(id, item))
		return;
	if (fShelf->IndexOf(id) < 0) {
		// Not on the shelves shown (filtered out): show all first.
		fOptions.type = -1;
		fHeader->Filter()->SetSelected(0);
		fHeader->Search()->SetText("");
		_Requery();
	}
	fShelf->ScrollToItem(id);
	BRect start = fShelf->FrameOf(id);
	BBitmap* snapshot = fShelf->Snapshot(id);
	fDetail = new DetailView(fApp, fShelf->Frame(), item, fShelf->CoverFor(item),
		snapshot, start);
	fDetail->SetPhone(fPhone);
	fOpenId = id;
	fShelf->Hide();
	ChildAt(0)->AddChild(fDetail);
	fHeader->SetOpenMode(true);
	fDetail->MakeFocus(true);
}


void
MainWindow::_CloseItem()
{
	if (fDetail == nullptr || fDetail->IsClosing())
		return;
	BRect end = fShelf->FrameOf(fOpenId);
	if (end.IsValid()) {
		// The shelf may have moved under it (resized): keep it in view.
		fShelf->ScrollToItem(fOpenId);
		end = fShelf->FrameOf(fOpenId);
		BBitmap* snapshot = fShelf->Snapshot(fOpenId);
		fDetail->SetBackground(snapshot);
	}
	fDetail->Close(end);
}


void
MainWindow::_DetailClosed()
{
	if (fDetail == nullptr)
		return;
	fDetail->RemoveSelf();
	delete fDetail;
	fDetail = nullptr;
	fOpenId.clear();
	fShelf->Show();
	fHeader->SetOpenMode(false);
	fShelf->MakeFocus(true);
}


void
MainWindow::_ConfirmRemove(const std::string& id)
{
	MediaItem item;
	if (!fApp.GetLibrary().Get(id, item))
		return;
	BString text(B_TRANSLATE("Remove \"%title%\" from your case?\n\nYour notes "
		"about it go too."));
	text.ReplaceFirst("%title%", item.title.c_str());
	BAlert* alert = new BAlert(B_TRANSLATE("Remove item"), text.String(),
		B_TRANSLATE("Cancel"), B_TRANSLATE("Remove"), nullptr,
		B_WIDTH_AS_USUAL, B_WARNING_ALERT);
	alert->SetShortcut(0, B_ESCAPE);
	BMessage* confirmed = new BMessage('rmok');
	confirmed->AddString("id", id.c_str());
	alert->Go(new BInvoker(confirmed, this));
}


void
MainWindow::MessageReceived(BMessage* message)
{
	if (fTouch != nullptr && fTouch->Handle(message))
		return;
	if (message->WasDropped() && message->HasRef("refs")) {
		// A picture dropped on the window: scan it.
		BMessage refs(*message);
		refs.what = B_REFS_RECEIVED;
		be_app->PostMessage(&refs);
		return;
	}
	switch (message->what) {
		case kMsgFilter:
		{
			int32 type;
			if (message->FindInt32("type", &type) != B_OK)
				type = fHeader->Filter()->Selected() - 1;
			fOptions.type = type;
			fHeader->Filter()->SetSelected(type + 1);
			fHeader->UpdateSort(fOptions.sort, fOptions.descending, fOptions.type);
			_Requery();
			fShelf->SetScrollPosition(0);
			break;
		}
		case kMsgSort:
		{
			int32 key = message->GetInt32("key", 0);
			fOptions.sort = (SortKey)key;
			// Sensible directions: newest first, A to Z, and least recently
			// played with the never played first.
			fOptions.descending = fOptions.sort == SortKey::Added
				|| fOptions.sort == SortKey::Released
				|| fOptions.sort == SortKey::RecentlyPlayed;
			fHeader->UpdateSort(fOptions.sort, fOptions.descending, fOptions.type);
			_Requery();
			fShelf->SetScrollPosition(0);
			break;
		}
		case kMsgSortDirection:
			fOptions.descending = !fOptions.descending;
			fHeader->UpdateSort(fOptions.sort, fOptions.descending, fOptions.type);
			_Requery();
			break;
		case kMsgSearchChanged:
			_Requery();
			break;
		case 'fsrc':
			if (fDetail == nullptr)
				fHeader->Search()->MakeFocus(true);
			break;

		case kMsgOpenItem:
			_OpenItem(message->GetString("id", ""));
			break;
		case kMsgCloseItem:
			_CloseItem();
			break;
		case kMsgDetailClosed:
			_DetailClosed();
			break;

		case kMsgRemoveItem:
			_ConfirmRemove(message->GetString("id", ""));
			break;
		case 'rmok':
		{
			if (message->GetInt32("which", 0) != 1)
				break;
			std::string id = message->GetString("id", "");
			if (fDetail != nullptr && fOpenId == id) {
				// Closing it first: no shelf spot to fly back to.
				fDetail->Close(BRect());
			}
			BMessage remove(kMsgRemoveItem);
			remove.AddString("id", id.c_str());
			be_app->PostMessage(&remove);
			break;
		}
		case kMsgRefreshItem:
			be_app->PostMessage(message);
			break;
		case kMsgScan:
		case kMsgAddByHand:
		case kMsgDiscogs:
			be_app->PostMessage(message->what);
			break;

		case kMsgItemAdded:
		case kMsgItemChanged:
		case kMsgItemRemoved:
		{
			std::string id = message->GetString("id", "");
			std::string field = message->GetString("field", "");
			// Notes and ratings typed in the open item need no new shelves;
			// a listen does when the shelves are in that order.
			bool shelfAffected = field.empty() || field == "type"
				|| (field == "played" && IsPlayedSort(fOptions.sort));
			if (shelfAffected)
				_Requery();
			if (fDetail != nullptr && fOpenId == id
				&& message->what == kMsgItemChanged && field.empty()) {
				MediaItem item;
				if (fApp.GetLibrary().Get(id, item))
					fDetail->ItemChanged(item, fShelf->CoverFor(item));
			}
			if (fDetail != nullptr && fOpenId == id && field == "played") {
				// Both pages show it (and hey may have made the mark).
				MediaItem item;
				if (fApp.GetLibrary().Get(id, item))
					fDetail->PlayedChanged(item);
			}
			if (message->what == kMsgItemAdded && fDetail == nullptr)
				fShelf->ScrollToItem(id);
			break;
		}
		case kMsgImageLoaded:
		{
			std::string path = message->GetString("path", "");
			fShelf->ImageLoaded(path);
			if (fDetail != nullptr) {
				MediaItem item;
				if (fApp.GetLibrary().Get(fOpenId, item))
					fDetail->ImageLoaded(path, fShelf->CoverFor(item));
			}
			break;
		}

		case kScriptOpenIndex:
		case kScriptClose:
		case kScriptFilter:
		case kScriptSort:
		case kScriptState:
		case kScriptPageTab:
		case kScriptScroll:
		case kScriptRenderFrame:
			_Script(message);
			break;

		default:
			BWindow::MessageReceived(message);
	}
}


std::string
MainWindow::_StateJson() const
{
	json state = {
		{ "items", fApp.GetLibrary().Count() },
		{ "shown", fShelf->CountItems() },
		{ "filter", fOptions.type },
		{ "sort", SortKeyName(fOptions.sort) },
		{ "descending", fOptions.descending },
		{ "open", fOpenId },
		{ "scroll", fShelf->ScrollPosition() },
	};
	json shelf = json::array();
	for (int32 i = 0; i < fShelf->CountItems() && i < 60; i++) {
		const MediaItem* item = fShelf->ItemAt(i);
		shelf.push_back(std::string(MediaTypeKey(item->type)) + ": "
			+ item->creator + " - " + item->title + " (" + item->ReleaseDate()
			+ ")");
	}
	state["shelf"] = shelf;
	if (fDetail != nullptr)
		state["detail"] = fDetail->StateJson();
	return state.dump();
}


void
MainWindow::_Script(BMessage* message)
{
	BMessage reply(B_REPLY);
	switch (message->what) {
		case kScriptOpenIndex:
		{
			const MediaItem* item = fShelf->ItemAt(message->GetInt32("index", 0));
			if (item == nullptr) {
				reply.AddString("result", "no such item");
				break;
			}
			_OpenItem(item->id);
			reply.AddString("result", ("opening " + item->title).c_str());
			break;
		}
		case kScriptClose:
			_CloseItem();
			reply.AddString("result", "closing");
			break;
		case kScriptFilter:
		{
			BMessage filter(kMsgFilter);
			filter.AddInt32("type", message->GetInt32("type", -1));
			MessageReceived(&filter);
			reply.AddString("result", "ok");
			break;
		}
		case kScriptSort:
		{
			fOptions.sort = (SortKey)std::clamp(message->GetInt32("key", 0), (int32)0,
				(int32)SortKey::Count - 1);
			fOptions.descending = message->GetBool("descending", true);
			fHeader->UpdateSort(fOptions.sort, fOptions.descending, fOptions.type);
			_Requery();
			reply.AddString("result", "ok");
			break;
		}
		case kScriptPageTab:
			if (fDetail != nullptr)
				fDetail->SetTab(message->GetInt32("tab", 0));
			reply.AddString("result", fDetail != nullptr ? "ok" : "nothing open");
			break;
		case kScriptScroll:
			if (fDetail != nullptr)
				fDetail->ScrollPages(message->GetFloat("y", 0));
			else
				fShelf->SetScrollPosition(message->GetFloat("y", 0));
			reply.AddString("result", "ok");
			break;
		case kScriptRenderFrame:
		{
			if (fDetail == nullptr) {
				reply.AddString("result", "nothing open");
				break;
			}
			status_t status = fDetail->SaveFrame(message->GetFloat("progress", 0.5f),
				message->GetBool("closing", false), message->GetString("path",
					"/boot/home/airCase-frame.png"));
			reply.AddString("result", status == B_OK ? "saved" : strerror(status));
			break;
		}
		case kScriptState:
		default:
			reply.AddString("result", _StateJson().c_str());
			break;
	}
	message->SendReply(&reply);
}

}	// namespace aircase
