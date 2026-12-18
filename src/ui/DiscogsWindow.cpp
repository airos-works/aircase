/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "DiscogsWindow.h"

#include <Application.h>
#include <Button.h>
#include <Catalog.h>
#include <LayoutBuilder.h>
#include <SpaceLayoutItem.h>
#include <StringView.h>
#include <TextControl.h>
#include <TextView.h>
#include <Url.h>

#include "Messages.h"

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "DiscogsWindow"

namespace aircase {

namespace {

enum {
	kMsgSave = 'save',
	kMsgGetToken = 'gtok',
	kMsgTokenChanged = 'tchg',
};

const char* kTokenPage = "https://www.discogs.com/settings/developers";

}	// namespace


DiscogsWindow::DiscogsWindow(const std::string& token)
	:
	BWindow(BRect(0, 0, 400, 200), B_TRANSLATE("Discogs account"),
		B_TITLED_WINDOW, B_NOT_ZOOMABLE | B_NOT_MINIMIZABLE
			| B_AUTO_UPDATE_SIZE_LIMITS | B_CLOSE_ON_ESCAPE)
{
	BTextView* about = new BTextView("about");
	about->SetText(B_TRANSLATE("Discogs lists many records, tapes and "
		"pressings that MusicBrainz does not. airCase asks it when MusicBrainz "
		"has no match, using your personal access token: on discogs.com, open "
		"Settings \xe2\x80\xba Developers and choose Generate new token."));
	about->MakeEditable(false);
	about->MakeSelectable(false);
	about->SetViewUIColor(B_PANEL_BACKGROUND_COLOR);
	about->SetWordWrap(true);
	float width = be_plain_font->StringWidth("m") * 34;
	about->SetExplicitMinSize(BSize(width, B_SIZE_UNSET));

	fToken = new BTextControl("token", B_TRANSLATE("Access token:"),
		token.c_str(), new BMessage(kMsgSave));
	fToken->SetModificationMessage(new BMessage(kMsgTokenChanged));
	// A password, in effect.
	fToken->TextView()->HideTyping(true);
	fToken->SetText(token.c_str());

	BButton* get = new BButton("get", B_TRANSLATE("Get a token" B_UTF8_ELLIPSIS),
		new BMessage(kMsgGetToken));
	BButton* cancel = new BButton("cancel", B_TRANSLATE("Cancel"),
		new BMessage(B_QUIT_REQUESTED));
	fSave = new BButton("save", B_TRANSLATE("Save"), new BMessage(kMsgSave));

	BStringView* note = new BStringView("note",
		B_TRANSLATE("Leave it empty to use MusicBrainz only."));
	BFont small(be_plain_font);
	small.SetSize(be_plain_font->Size() * 0.9f);
	note->SetFont(&small);
	note->SetHighUIColor(B_PANEL_TEXT_COLOR, B_DARKEN_1_TINT);

	BLayoutBuilder::Group<>(this, B_VERTICAL, B_USE_DEFAULT_SPACING)
		.SetInsets(B_USE_WINDOW_SPACING)
		.Add(about)
		.Add(fToken)
		.Add(note)
		.AddStrut(B_USE_HALF_ITEM_SPACING)
		.AddGroup(B_HORIZONTAL)
			.Add(get)
			.AddGlue()
			.Add(cancel)
			.Add(fSave)
		.End();
	SetDefaultButton(fSave);
	fToken->MakeFocus(true);
	CenterOnScreen();
}


void
DiscogsWindow::MessageReceived(BMessage* message)
{
	switch (message->what) {
		case kMsgSave:
		{
			BMessage set(kMsgSetDiscogsToken);
			set.AddString("token", fToken->Text());
			be_app->PostMessage(&set);
			Quit();
			break;
		}
		case kMsgGetToken:
			BUrl(kTokenPage, true).OpenWithPreferredApplication();
			break;
		case kMsgTokenChanged:
			break;
		default:
			BWindow::MessageReceived(message);
	}
}

}	// namespace aircase
