/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// Find an item by its title and artist or author (or a barcode typed in),
// pick the right one from what MusicBrainz and Open Library know, or enter
// it by hand.
#pragma once

#include <Window.h>

#include <string>
#include <vector>

#include "core/Model.h"

class BButton;
class BListView;
class BMenuField;
class BPopUpMenu;
class BStringView;
class BTextControl;

namespace aircase {

class App;

class AddWindow : public BWindow {
public:
	AddWindow(App& app, BWindow* mainWindow, const char* code);

	void MessageReceived(BMessage* message) override;
	bool QuitRequested() override;

private:
	void _Search();
	void _Results(BMessage* message);
	void _AddChosen();
	void _AddByHand();
	void _ItemReady(BMessage* message);
	void _UpdateButtons();
	int32 _Type() const;

	App& fApp;
	BWindow* fMainWindow;
	BPopUpMenu* fTypeMenu;
	BMenuField* fTypeField;
	BTextControl* fTitle;
	BTextControl* fCreator;
	BTextControl* fCode;
	BButton* fSearchButton;
	BListView* fResults;
	BStringView* fStatus;
	BButton* fAddButton;
	BButton* fHandButton;
	std::vector<MediaItem> fCandidates;
	int32 fToken;
	bool fBusy;
};

}	// namespace aircase
