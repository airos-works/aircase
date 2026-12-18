/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "AddWindow.h"

#include <Button.h>
#include <Catalog.h>
#include <LayoutBuilder.h>
#include <ListView.h>
#include <MenuField.h>
#include <MenuItem.h>
#include <PopUpMenu.h>
#include <ScrollView.h>
#include <StringView.h>
#include <TextControl.h>

#include <cctype>

#include "App.h"
#include "Librarian.h"
#include "Messages.h"
#include "Touch.h"
#include "Skin.h"
#include "core/Barcode.h"
#include "core/Library.h"

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "Find"

namespace aircase {

using skin::S;

namespace {

enum {
	kMsgSearch = 'sear',
	kMsgChoose = 'chos',
	kMsgInvoke = 'invk',
	kMsgAdd = 'add ',
	kMsgByHand = 'hand',
	kMsgTypeChanged = 'tych',
};


// A result: what it is in bold, the details under it.
class ResultItem : public BListItem {
public:
	ResultItem(const MediaItem& item, const std::string& summary)
		:
		fItem(item),
		fSummary(summary)
	{
	}

	void Update(BView* owner, const BFont* font) override
	{
		BListItem::Update(owner, font);
		font_height metrics;
		font->GetHeight(&metrics);
		SetHeight(ceilf((metrics.ascent + metrics.descent + metrics.leading) * 2.5f));
	}

	void DrawItem(BView* owner, BRect frame, bool complete) override
	{
		rgb_color background = IsSelected()
			? ui_color(B_LIST_SELECTED_BACKGROUND_COLOR)
			: ui_color(B_LIST_BACKGROUND_COLOR);
		rgb_color text = IsSelected() ? ui_color(B_LIST_SELECTED_ITEM_TEXT_COLOR)
			: ui_color(B_LIST_ITEM_TEXT_COLOR);
		owner->SetHighColor(background);
		owner->FillRect(frame);
		font_height metrics;
		be_plain_font->GetHeight(&metrics);
		float line = ceilf(metrics.ascent + metrics.descent + metrics.leading);
		float x = frame.left + S(8);
		float y = frame.top + (frame.Height() - 2 * line) / 2 + metrics.ascent;
		BString title(fItem.title.c_str());
		if (!fItem.creator.empty())
			title << " \xe2\x80\x94 " << fItem.creator.c_str();
		owner->SetFont(be_bold_font);
		owner->SetHighColor(text);
		be_bold_font->TruncateString(&title, B_TRUNCATE_END, frame.Width() - S(16));
		owner->DrawString(title.String(), BPoint(x, y));
		// The kind, unless the summary starts by naming it ("12\" Vinyl").
		BString kind(MediaTypeName(fItem.type));
		BString first(fSummary.substr(0, fSummary.find(" \xc2\xb7 ")).c_str());
		BString detail;
		if (first.IFindFirst(kind) < 0)
			detail << kind;
		if (!fSummary.empty())
			detail << (detail.IsEmpty() ? "" : " \xc2\xb7 ") << fSummary.c_str();
		owner->SetFont(be_plain_font);
		owner->SetHighColor(tint_color(text, IsSelected() ? B_NO_TINT : 0.7f));
		be_plain_font->TruncateString(&detail, B_TRUNCATE_END, frame.Width() - S(16));
		owner->DrawString(detail.String(), BPoint(x, y + line));
		owner->SetHighColor(tint_color(background, B_DARKEN_1_TINT));
		owner->StrokeLine(frame.LeftBottom(), frame.RightBottom());
	}

private:
	MediaItem fItem;
	std::string fSummary;
};


bool
LooksLikeCode(const std::string& text)
{
	int digits = 0;
	for (char c : text) {
		if (isdigit((unsigned char)c))
			digits++;
		else if (c != ' ' && c != '-' && c != 'X' && c != 'x')
			return false;
	}
	return digits >= 8;
}

}	// namespace


AddWindow::AddWindow(App& app, BWindow* mainWindow, const char* code)
	:
	BWindow(BRect(0, 0, 559, 519), B_TRANSLATE("Find an item"),
		B_TITLED_WINDOW, B_AUTO_UPDATE_SIZE_LIMITS | B_ASYNCHRONOUS_CONTROLS
			| B_CLOSE_ON_ESCAPE),
	fApp(app),
	fMainWindow(mainWindow),
	fToken(0),
	fBusy(false)
{
	fTypeMenu = new BPopUpMenu("type");
	BMessage* any = new BMessage(kMsgTypeChanged);
	any->AddInt32("type", -1);
	BMenuItem* anyItem = new BMenuItem(B_TRANSLATE("Anything"), any);
	anyItem->SetMarked(true);
	fTypeMenu->AddItem(anyItem);
	for (int t = 0; t < kMediaTypeCount; t++) {
		BMessage* message = new BMessage(kMsgTypeChanged);
		message->AddInt32("type", t);
		fTypeMenu->AddItem(new BMenuItem(MediaTypeName((MediaType)t), message));
	}
	fTypeField = new BMenuField("type", B_TRANSLATE("Kind:"), fTypeMenu);
	fTitle = new BTextControl("title", B_TRANSLATE("Title:"), "", nullptr);
	fCreator = new BTextControl("creator", B_TRANSLATE("Artist or author:"), "",
		nullptr);
	fCode = new BTextControl("code", B_TRANSLATE("Barcode or ISBN:"),
		code != nullptr ? code : "", nullptr);
	for (BTextControl* control : { fTitle, fCreator, fCode })
		control->SetModificationMessage(new BMessage(kMsgTypeChanged));
	fSearchButton = new BButton("search", B_TRANSLATE("Search"),
		new BMessage(kMsgSearch));
	fResults = new BListView("results");
	fResults->SetSelectionMessage(new BMessage(kMsgChoose));
	fResults->SetInvocationMessage(new BMessage(kMsgInvoke));
	BScrollView* scroll = new BScrollView("scroll", fResults, 0, false, true);
	scroll->SetExplicitMinSize(BSize(S(420), S(220)));
	fStatus = new BStringView("status", B_TRANSLATE("Type a title, a name, or "
		"the number under a barcode."));
	fStatus->SetExplicitMinSize(BSize(S(200), B_SIZE_UNSET));
	fStatus->SetExplicitMaxSize(BSize(B_SIZE_UNLIMITED, B_SIZE_UNSET));
	fAddButton = new BButton("add", B_TRANSLATE("Add to case"), new BMessage(kMsgAdd));
	fHandButton = new BButton("hand", B_TRANSLATE("Enter by hand"),
		new BMessage(kMsgByHand));

	BLayoutBuilder::Group<>(this, B_VERTICAL, B_USE_DEFAULT_SPACING)
		.SetInsets(B_USE_WINDOW_INSETS)
		.AddGrid(B_USE_SMALL_SPACING, B_USE_SMALL_SPACING)
			.AddMenuField(fTypeField, 0, 0)
			.AddTextControl(fTitle, 0, 1)
			.AddTextControl(fCreator, 0, 2)
			.AddTextControl(fCode, 0, 3)
		.End()
		.AddGroup(B_HORIZONTAL)
			.Add(fStatus)
			.AddGlue()
			.Add(fSearchButton)
		.End()
		.Add(scroll)
		.AddGroup(B_HORIZONTAL)
			.Add(fHandButton)
			.AddGlue()
			.Add(fAddButton)
		.End();

	fSearchButton->MakeDefault(true);
	if (mainWindow != nullptr && mainWindow->Lock()) {
		BRect frame = mainWindow->Frame();
		mainWindow->Unlock();
		MoveTo(frame.left + S(80), frame.top + S(80));
	} else
		CenterOnScreen();
	fTitle->MakeFocus(true);
	_UpdateButtons();

	// The shell's keyboard: words for names, digits for a code; Search on
	// the last field.
	BMobileKit::KeyboardTraits words;
	words.capitalize = BMobileKit::B_CAPITALIZE_WORDS;
	words.returnKey = BMobileKit::B_RETURN_NEXT;
	BMobileKit::SetKeyboardTraits(fTitle->TextView(), words);
	BMobileKit::SetKeyboardTraits(fCreator->TextView(), words);
	BMobileKit::KeyboardTraits digits;
	digits.type = BMobileKit::B_KEYBOARD_NUMBERS;
	digits.returnKey = BMobileKit::B_RETURN_SEARCH;
	digits.autocorrect = false;
	BMobileKit::SetKeyboardTraits(fCode->TextView(), digits);

	// Under MobileShell it fills the screen, with buttons a finger high;
	// Back closes it.
	fTouch.reset(new touch::Presentation(this,
		[this](bool mobile, bool) {
			for (BView* view : { (BView*)fSearchButton, (BView*)fAddButton,
					(BView*)fHandButton, (BView*)fTypeField }) {
				if (mobile)
					BMobileKit::TouchTarget(view);
				else {
					view->SetExplicitMinSize(BSize(B_SIZE_UNSET, B_SIZE_UNSET));
					view->SetExplicitMaxSize(BSize(B_SIZE_UNSET, B_SIZE_UNSET));
				}
			}
		},
		[this]() {
			PostMessage(B_QUIT_REQUESTED);
			return true;
		}));
	if (code != nullptr && code[0] != '\0') {
		fStatus->SetText(B_TRANSLATE("Nothing is known about that barcode: try "
			"its title."));
	}
}


AddWindow::~AddWindow()
{
}


bool
AddWindow::QuitRequested()
{
	return true;
}


int32
AddWindow::_Type() const
{
	BMenuItem* item = fTypeMenu->FindMarked();
	if (item == nullptr || item->Message() == nullptr)
		return -1;
	return item->Message()->GetInt32("type", -1);
}


void
AddWindow::_UpdateButtons()
{
	bool hasText = fTitle->Text()[0] != '\0' || fCreator->Text()[0] != '\0'
		|| fCode->Text()[0] != '\0';
	fSearchButton->SetEnabled(hasText && !fBusy);
	fAddButton->SetEnabled(fResults->CurrentSelection() >= 0 && !fBusy);
	fHandButton->SetEnabled(fTitle->Text()[0] != '\0' && !fBusy);
}


void
AddWindow::_Search()
{
	std::string code = Trim(fCode->Text());
	std::string title = Trim(fTitle->Text());
	std::string creator = Trim(fCreator->Text());
	BMessage request;
	if (!code.empty() && LooksLikeCode(code)) {
		request.what = kMsgFindCode;
		request.AddString("code", code.c_str());
	} else if (!title.empty() || !creator.empty()) {
		request.what = kMsgFindText;
		request.AddString("title", title.c_str());
		request.AddString("creator", creator.c_str());
		request.AddInt32("type", _Type());
	} else
		return;
	request.AddInt32("token", ++fToken);
	fBusy = true;
	fResults->MakeEmpty();
	fCandidates.clear();
	fStatus->SetText(B_TRANSLATE("Searching" B_UTF8_ELLIPSIS));
	_UpdateButtons();
	fApp.LibrarianMessenger().SendMessage(&request, this);
}


void
AddWindow::_Results(BMessage* message)
{
	if (message->GetInt32("token", 0) != fToken)
		return;
	fBusy = false;
	for (int32 i = fResults->CountItems() - 1; i >= 0; i--)
		delete fResults->RemoveItem(i);
	fCandidates.clear();
	json list = json::parse(message->GetString("candidates", "[]"), nullptr, false);
	int32 type = _Type();
	if (list.is_array()) {
		for (const json& entry : list) {
			MediaItem item;
			FromJson(entry.value("item", json::object()), item);
			if (type >= 0 && (int32)item.type != type)
				continue;
			fCandidates.push_back(item);
			fResults->AddItem(new ResultItem(item,
				entry.value("summary", std::string())));
		}
	}
	const char* error = nullptr;
	if (fCandidates.empty()) {
		if (message->FindString("error", &error) == B_OK && error[0] != '\0')
			fStatus->SetText(error);
		else
			fStatus->SetText(B_TRANSLATE("Nothing found. Try fewer words, or enter "
				"it by hand."));
	} else {
		BString text;
		text << fCandidates.size() << " "
			<< (fCandidates.size() == 1 ? B_TRANSLATE("match") : B_TRANSLATE("matches"));
		fStatus->SetText(text.String());
		fResults->Select(0);
	}
	_UpdateButtons();
}


void
AddWindow::_AddChosen()
{
	int32 index = fResults->CurrentSelection();
	if (index < 0 || index >= (int32)fCandidates.size() || fBusy)
		return;
	MediaItem item = fCandidates[index];
	std::string code = Trim(fCode->Text());
	if (item.barcode.empty() && LooksLikeCode(code))
		item.barcode = code;
	fBusy = true;
	fStatus->SetText(B_TRANSLATE("Fetching the details" B_UTF8_ELLIPSIS));
	_UpdateButtons();
	BMessage request(kMsgCompleteItem);
	request.AddString("item", ToJson(item).dump().c_str());
	request.AddInt32("token", ++fToken);
	fApp.LibrarianMessenger().SendMessage(&request, this);
}


void
AddWindow::_AddByHand()
{
	MediaItem item;
	item.id = Library::NewId();
	item.added = Library::Now();
	item.title = Trim(fTitle->Text());
	item.creator = Trim(fCreator->Text());
	if (item.title.empty())
		return;
	int32 type = _Type();
	item.type = type >= 0 ? (MediaType)type : MediaType::CD;
	std::string code = Trim(fCode->Text());
	if (LooksLikeCode(code))
		item.barcode = NormalizeCode(code);
	item.source = "manual";
	if (!item.creator.empty()) {
		Person person;
		person.name = item.creator;
		item.creators.push_back(person);
	}
	BMessage store(kMsgStoreItem);
	store.AddString("item", ToJson(item).dump().c_str());
	store.AddBool("open", true);
	be_app->PostMessage(&store);
	PostMessage(B_QUIT_REQUESTED);
}


void
AddWindow::_ItemReady(BMessage* message)
{
	if (message->GetInt32("token", 0) != fToken)
		return;
	fBusy = false;
	BMessage store(kMsgStoreItem);
	store.AddString("item", message->GetString("item", "{}"));
	store.AddBool("open", true);
	be_app->PostMessage(&store);
	if (fMainWindow != nullptr)
		fMainWindow->Activate();
	PostMessage(B_QUIT_REQUESTED);
}


void
AddWindow::MessageReceived(BMessage* message)
{
	if (fTouch != nullptr && fTouch->Handle(message))
		return;
	switch (message->what) {
		case kMsgSearch:
			_Search();
			break;
		case kMsgCandidates:
			_Results(message);
			break;
		case kMsgChoose:
			_UpdateButtons();
			break;
		case kMsgInvoke:
		case kMsgAdd:
			_AddChosen();
			break;
		case kMsgByHand:
			_AddByHand();
			break;
		case kMsgItemReady:
			_ItemReady(message);
			break;
		case kMsgTypeChanged:
			_UpdateButtons();
			break;
		default:
			BWindow::MessageReceived(message);
	}
}

}	// namespace aircase
