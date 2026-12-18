/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#pragma once

#include <Application.h>
#include <Messenger.h>

#include <map>
#include <memory>
#include <string>

#include "core/Library.h"

namespace aircase {

class ImageCache;
class Librarian;
class MainWindow;
class ScanWindow;
class AddWindow;

extern const char* kAppSignature;

class App : public BApplication {
public:
	App();
	~App() override;

	void ReadyToRun() override;
	void MessageReceived(BMessage* message) override;
	bool QuitRequested() override;
	void AboutRequested() override;
	void RefsReceived(BMessage* message) override;

	Library& GetLibrary() { return *fLibrary; }
	ImageCache& Images() { return *fImages; }
	BMessenger LibrarianMessenger() const;
	Librarian* GetLibrarian() const { return fLibrarian; }

	// Saves the library; reports a failure in an alert.
	void SaveLibrary();
	// Tells every window about an item.
	void Broadcast(uint32 what, const std::string& id);

	void ShowScanner(const char* scanFile = nullptr);
	void ShowAddWindow(const char* code = nullptr);

	json Settings() const { return fSettings; }
	void SetSetting(const std::string& key, const json& value);

	static std::string LibraryDirectory();
	// The user's Discogs access token (AIRCASE_DISCOGS_TOKEN overrides).
	std::string DiscogsToken() const;
	// While quitting, windows agree to close.
	bool IsQuitting() const { return fQuitting; }

private:
	void _LoadSettings();
	void _SaveSettings();
	void _Script(BMessage* message);
	void _StoreItem(BMessage* message);
	// Looks up a pending item's details in the background.
	void _FetchDetails(const MediaItem& item);
	void _DetailsFetched(const std::string& id, BMessage* message);

	std::unique_ptr<Library> fLibrary;
	std::unique_ptr<ImageCache> fImages;
	Librarian* fLibrarian;
	// The pending items' lookups, on their own thread so that searches
	// need not wait for them; request token -> item id.
	Librarian* fFetcher;
	std::map<int32, std::string> fFetching;
	MainWindow* fMainWindow;
	BMessenger fScanWindow;
	BMessenger fAddWindow;
	BMessenger fDiscogsWindow;
	json fSettings;
	bool fQuitting;
};

App* TheApp();

}	// namespace aircase
