/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#pragma once

#include <Window.h>

#include <string>

#include "Skin.h"
#include "core/Library.h"

class BPopUpMenu;

namespace aircase {

class App;
class DetailView;
class SearchField;
class ShelfView;
class SkinButton;
class SkinSegmented;

// The leather bar along the top.
class HeaderBar : public BView, public skin::Backdrop {
public:
	HeaderBar();

	void Draw(BRect updateRect) override;
	void DrawBackdrop(BView* target, BRect area) override;
	void FrameResized(float width, float height) override;
	void AttachedToWindow() override;

	void SetOpenMode(bool open);
	void UpdateSort(SortKey key, bool descending, int type);
	void UpdateCounts(const int counts[], int total);

	SkinSegmented* Filter() const { return fFilter; }
	SearchField* Search() const { return fSearch; }
	float PreferredHeight() const;

private:
	void _Layout();

	SkinButton* fMenuButton;
	SkinButton* fScanButton;
	SkinButton* fAddButton;
	SkinButton* fBackButton;
	SkinSegmented* fFilter;
	SkinButton* fSortButton;
	SkinButton* fDirectionButton;
	SearchField* fSearch;
	BPopUpMenu* fAppMenu;
	BPopUpMenu* fSortMenu;
	bool fOpenMode;
};


class MainWindow : public BWindow {
public:
	explicit MainWindow(App& app);

	void MessageReceived(BMessage* message) override;
	bool QuitRequested() override;
	void FrameResized(float width, float height) override;

	void StoreSettings();
	ShelfView* Shelf() const { return fShelf; }

private:
	void _Requery();
	void _Layout();
	void _OpenItem(const std::string& id);
	void _CloseItem();
	void _DetailClosed();
	void _ConfirmRemove(const std::string& id);
	void _Script(BMessage* message);
	std::string _StateJson() const;

	App& fApp;
	HeaderBar* fHeader;
	ShelfView* fShelf;
	DetailView* fDetail;
	ViewOptions fOptions;
	std::string fOpenId;
	std::string fFlashId;		// an item just added: scroll to it
};

}	// namespace aircase
