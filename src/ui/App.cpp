/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "App.h"

#include <AboutWindow.h>
#include <Alert.h>
#include <Catalog.h>
#include <Entry.h>
#include <FindDirectory.h>
#include <Path.h>

#include <cstdlib>

#include "AddWindow.h"
#include "ImageCache.h"
#include "DiscogsWindow.h"
#include "Librarian.h"
#include "MainWindow.h"
#include "Messages.h"
#include "ScanWindow.h"
#include "core/Barcode.h"

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "App"

namespace aircase {

const char* kAppSignature = "application/x-vnd.airos-airCase";

namespace {
// Tokens of lookups the application runs itself (scripting).
const int32 kScriptTokenBase = 0x5c000000;
int32 sNextScriptToken = kScriptTokenBase;
}	// namespace


App*
TheApp()
{
	return static_cast<App*>(be_app);
}


App::App()
	:
	BApplication(kAppSignature),
	fLibrarian(nullptr),
	fFetcher(nullptr),
	fMainWindow(nullptr),
	fQuitting(false)
{
	fLibrary.reset(new Library(LibraryDirectory()));
	MakeDirectories(fLibrary->ImageDirectory());
	std::string error;
	fLibrary->Load(&error);
	if (!error.empty()) {
		BString text(B_TRANSLATE("Your catalog could not be read (%error%). "
			"A copy of it was kept as library.json.damaged."));
		text.ReplaceFirst("%error%", error.c_str());
		(new BAlert("airCase", text.String(), B_TRANSLATE("OK")))->Go(nullptr);
	}
	fImages.reset(new ImageCache(560));
	_LoadSettings();
	fLibrarian = new Librarian(*fLibrary);
	fLibrarian->Run();
	fFetcher = new Librarian(*fLibrary);
	fFetcher->Run();
	BMessage token(kMsgSetDiscogsToken);
	token.AddString("token", DiscogsToken().c_str());
	BMessenger(fLibrarian).SendMessage(&token);
	BMessenger(fFetcher).SendMessage(&token);
	// Items added while their details were still coming.
	for (const MediaItem& item : fLibrary->Items()) {
		if (item.pending)
			_FetchDetails(item);
	}
}


App::~App()
{
	if (fLibrarian != nullptr && fLibrarian->Lock())
		fLibrarian->Quit();
	if (fFetcher != nullptr && fFetcher->Lock())
		fFetcher->Quit();
}


std::string
App::DiscogsToken() const
{
	const char* override = getenv("AIRCASE_DISCOGS_TOKEN");
	if (override != nullptr && override[0] != '\0')
		return override;
	auto token = fSettings.find("discogsToken");
	if (token != fSettings.end() && token->is_string())
		return token->get<std::string>();
	return std::string();
}


std::string
App::LibraryDirectory()
{
	const char* override = getenv("AIRCASE_LIBRARY_DIR");
	if (override != nullptr && override[0] != '\0')
		return override;
	BPath path;
	if (find_directory(B_USER_SETTINGS_DIRECTORY, &path) != B_OK)
		return "/boot/home/config/settings/airCase";
	path.Append("airCase");
	return path.Path();
}


BMessenger
App::LibrarianMessenger() const
{
	return BMessenger(fLibrarian);
}


void
App::ReadyToRun()
{
	fMainWindow = new MainWindow(*this);
	fImages->SetTarget(BMessenger(fMainWindow));
	fMainWindow->Show();
}


bool
App::QuitRequested()
{
	if (fLibrarian != nullptr)
		fLibrarian->CancelCurrent();
	if (fFetcher != nullptr)
		fFetcher->CancelCurrent();
	_SaveSettings();
	// The main window's close box asks the application; now the windows
	// may go.
	fQuitting = true;
	bool quit = BApplication::QuitRequested();
	fQuitting = quit;
	return quit;
}


void
App::AboutRequested()
{
	BAboutWindow* about = new BAboutWindow("airCase", kAppSignature);
	const char* authors[] = { "air/OS contributors", nullptr };
	about->AddCopyright(2026, "air/OS contributors");
	about->AddAuthors(authors);
	about->AddDescription(B_TRANSLATE("Your records, CDs, tapes, MiniDiscs and "
		"books on a shelf. Hold an item up to the camera and airCase reads its "
		"barcode and looks it up.\n\nMusic details from MusicBrainz and the "
		"Cover Art Archive, books from Open Library, and summaries from "
		"Wikipedia."));
	about->Show();
}


void
App::RefsReceived(BMessage* message)
{
	// A picture dropped on the icon: scan it.
	entry_ref ref;
	if (message->FindRef("refs", &ref) == B_OK) {
		BPath path(&ref);
		ShowScanner(path.Path());
	}
}


void
App::SaveLibrary()
{
	std::string error;
	if (!fLibrary->Save(&error)) {
		BString text(B_TRANSLATE("Your catalog could not be saved: %error%"));
		text.ReplaceFirst("%error%", error.c_str());
		(new BAlert("airCase", text.String(), B_TRANSLATE("OK"), nullptr,
			nullptr, B_WIDTH_AS_USUAL, B_STOP_ALERT))->Go(nullptr);
	}
}


void
App::Broadcast(uint32 what, const std::string& id)
{
	BMessage message(what);
	message.AddString("id", id.c_str());
	if (fMainWindow != nullptr)
		BMessenger(fMainWindow).SendMessage(&message);
	if (fScanWindow.IsValid())
		fScanWindow.SendMessage(&message);
}


void
App::ShowScanner(const char* scanFile)
{
	if (fScanWindow.IsValid()) {
		if (scanFile != nullptr) {
			BMessage scan(kScriptScanFile);
			scan.AddString("path", scanFile);
			fScanWindow.SendMessage(&scan);
		}
		BLooper* looper = nullptr;
		fScanWindow.Target(&looper);
		if (looper != nullptr && looper->Lock()) {
			static_cast<BWindow*>(looper)->Activate();
			looper->Unlock();
		}
		return;
	}
	ScanWindow* window = new ScanWindow(*this, fMainWindow);
	fScanWindow = BMessenger(window);
	window->Show();
	if (scanFile != nullptr) {
		BMessage scan(kScriptScanFile);
		scan.AddString("path", scanFile);
		fScanWindow.SendMessage(&scan);
	}
}


void
App::ShowAddWindow(const char* code)
{
	if (fAddWindow.IsValid()) {
		BLooper* looper = nullptr;
		fAddWindow.Target(&looper);
		if (looper != nullptr && looper->Lock()) {
			static_cast<BWindow*>(looper)->Activate();
			looper->Unlock();
		}
		return;
	}
	AddWindow* window = new AddWindow(*this, fMainWindow, code);
	fAddWindow = BMessenger(window);
	window->Show();
}


void
App::SetSetting(const std::string& key, const json& value)
{
	fSettings[key] = value;
}


void
App::_LoadSettings()
{
	std::string data;
	fSettings = json::object();
	if (ReadFile(fLibrary->Directory() + "/settings.json", data)) {
		json value = json::parse(data, nullptr, false);
		if (value.is_object())
			fSettings = value;
	}
}


void
App::_SaveSettings()
{
	if (fMainWindow != nullptr && fMainWindow->Lock()) {
		fMainWindow->StoreSettings();
		fMainWindow->Unlock();
	}
	MakeDirectories(fLibrary->Directory());
	WriteFileAtomically(fLibrary->Directory() + "/settings.json",
		fSettings.dump(1, '\t'));
}


void
App::_StoreItem(BMessage* message)
{
	MediaItem item;
	json value = json::parse(message->GetString("item", "{}"), nullptr, false);
	if (!value.is_object())
		return;
	FromJson(value, item);
	if (item.id.empty())
		return;
	MediaItem existing;
	bool update = fLibrary->Get(item.id, existing);
	if (update) {
		// The user's own data always wins over what came back.
		item.user = existing.user;
		if (item.photoFile.empty())
			item.photoFile = existing.photoFile;
		if (existing.coverFile != item.coverFile && !existing.coverFile.empty())
			fImages->Forget(fLibrary->PathFor(existing.coverFile));
		fImages->Forget(fLibrary->PathFor(item.coverFile));
		for (const Person& person : item.creators)
			fImages->Forget(fLibrary->PathFor(person.imageFile));
		fLibrary->Update(item);
	} else
		fLibrary->Add(item);
	SaveLibrary();
	Broadcast(update ? kMsgItemChanged : kMsgItemAdded, item.id);
	if (message->GetBool("open", false) && fMainWindow != nullptr) {
		BMessage open(kMsgOpenItem);
		open.AddString("id", item.id.c_str());
		BMessenger(fMainWindow).SendMessage(&open);
	}
	if (item.pending)
		_FetchDetails(item);
}


void
App::_FetchDetails(const MediaItem& item)
{
	for (const auto& entry : fFetching) {
		if (entry.second == item.id)
			return;
	}
	int32 token = sNextScriptToken++;
	fFetching[token] = item.id;
	BMessage request(kMsgCompleteItem);
	request.AddString("item", ToJson(item).dump().c_str());
	request.AddInt32("token", token);
	BMessenger(fFetcher).SendMessage(&request, this);
}


void
App::_DetailsFetched(const std::string& id, BMessage* message)
{
	MediaItem existing;
	if (!fLibrary->Get(id, existing))
		return;		// removed while it was looked up
	json value = json::parse(message->GetString("item", "{}"), nullptr, false);
	if (!value.is_object())
		value = ToJson(existing);
	const char* error = nullptr;
	if (message->FindString("error", &error) == B_OK)
		fprintf(stderr, "airCase: details of \"%s\" incomplete: %s\n",
			existing.title.c_str(), error);
	value["pending"] = false;
	value["id"] = id;
	BMessage store(kMsgStoreItem);
	store.AddString("item", value.dump().c_str());
	_StoreItem(&store);
}


void
App::MessageReceived(BMessage* message)
{
	switch (message->what) {
		case kMsgStoreItem:
			_StoreItem(message);
			break;

		case kMsgRemoveItem:
		{
			std::string id = message->GetString("id", "");
			MediaItem item;
			if (!fLibrary->Get(id, item))
				break;
			fLibrary->Remove(id);
			SaveLibrary();
			// Its pictures go too.
			for (const std::string& file : { item.coverFile, item.photoFile }) {
				if (!file.empty())
					unlink(fLibrary->PathFor(file).c_str());
			}
			for (const Person& person : item.creators) {
				if (!person.imageFile.empty())
					unlink(fLibrary->PathFor(person.imageFile).c_str());
			}
			Broadcast(kMsgItemRemoved, id);
			break;
		}

		case kMsgUserDataEdited:
		{
			std::string id = message->GetString("id", "");
			MediaItem item;
			if (!fLibrary->Get(id, item))
				break;
			std::string field = message->GetString("field", "");
			std::string text = message->GetString("value", "");
			UserData& user = item.user;
			if (field == "rating")
				user.rating = std::clamp(atoi(text.c_str()), 0, 5);
			else if (field == "condition")
				user.condition = text;
			else if (field == "location")
				user.location = text;
			else if (field == "acquired")
				user.acquired = text;
			else if (field == "price")
				user.price = text;
			else if (field == "tags")
				user.tags = text;
			else if (field == "notes")
				user.notes = text;
			else if (field == "favorite")
				user.favorite = text == "1";
			else if (field == "played") {
				// "now" marks it listened to (or read) now, "undo" takes
				// the last mark back.
				if (text == "now")
					user.played.push_back((int64_t)time(nullptr));
				else if (text == "undo" && !user.played.empty())
					user.played.pop_back();
				else
					break;
			}
			else if (field == "type")
				item.type = MediaTypeFromKey(text, item.type);
			else
				break;
			fLibrary->Update(item);
			SaveLibrary();
			// The opened item already shows the edit; the shelf may need
			// to move it (type) or show it (rating).
			BMessage changed(kMsgItemChanged);
			changed.AddString("id", id.c_str());
			changed.AddString("field", field.c_str());
			if (fMainWindow != nullptr)
				BMessenger(fMainWindow).SendMessage(&changed);
			break;
		}

		case kMsgRefreshItem:
		{
			MediaItem item;
			if (!fLibrary->Get(message->GetString("id", ""), item))
				break;
			BMessage request(kMsgCompleteItem);
			request.AddString("item", ToJson(item).dump().c_str());
			request.AddBool("refresh", true);
			request.AddInt32("token", sNextScriptToken++);
			LibrarianMessenger().SendMessage(&request, this);
			break;
		}

		case kMsgScan:
			ShowScanner();
			break;
		case kMsgDiscogs:
		{
			BWindow* window = fDiscogsWindow.IsValid() ? nullptr
				: new DiscogsWindow(DiscogsToken());
			if (window != nullptr) {
				fDiscogsWindow = BMessenger(window);
				window->Show();
			} else {
				BWindow* open = nullptr;
				fDiscogsWindow.Target((BLooper**)&open);
				if (open != nullptr && open->Lock()) {
					open->Activate();
					open->Unlock();
				}
			}
			break;
		}
		case kMsgSetDiscogsToken:
		{
			std::string token = Trim(message->GetString("token", ""));
			fSettings["discogsToken"] = token;
			_SaveSettings();
			BMessage forward(kMsgSetDiscogsToken);
			forward.AddString("token", DiscogsToken().c_str());
			BMessenger(fLibrarian).SendMessage(&forward);
			break;
		}
		case kMsgAddByHand:
			ShowAddWindow();
			break;
		case kMsgAbout:
			AboutRequested();
			break;

		case kMsgCandidates:
		{
			// Only lookups the application started itself (scripting).
			int32 token = message->GetInt32("token", 0);
			if (token < kScriptTokenBase)
				break;
			json list = json::parse(message->GetString("candidates", "[]"),
				nullptr, false);
			if (!list.is_array() || list.empty()) {
				fprintf(stderr, "airCase: script lookup %d found nothing: %s\n",
					(int)token, message->GetString("error", "no matches"));
				break;
			}
			// Scripts add each release once.
			MediaItem existing;
			if (fLibrary->FindSource(list[0]["item"].value("source", std::string()),
					existing)) {
				fprintf(stderr, "airCase: script lookup %d: \"%s\" is there "
					"already\n", (int)token, existing.title.c_str());
				break;
			}
			BMessage request(kMsgCompleteItem);
			request.AddString("item", list[0]["item"].dump().c_str());
			request.AddInt32("token", token);
			LibrarianMessenger().SendMessage(&request, this);
			break;
		}
		case kMsgItemReady:
		{
			int32 token = message->GetInt32("token", 0);
			auto fetching = fFetching.find(token);
			if (fetching != fFetching.end()) {
				std::string id = fetching->second;
				fFetching.erase(fetching);
				_DetailsFetched(id, message);
				break;
			}
			if (token < kScriptTokenBase)
				break;
			const char* error = nullptr;
			if (message->FindString("error", &error) == B_OK)
				fprintf(stderr, "airCase: script lookup %d incomplete: %s\n",
					(int)token, error);
			BMessage store(kMsgStoreItem);
			store.AddString("item", message->GetString("item", "{}"));
			_StoreItem(&store);
			break;
		}

		case kScriptAddCode:
		case kScriptAddSearch:
		case kScriptScanFile:
		case kScriptOpenScanner:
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
			BApplication::MessageReceived(message);
	}
}


void
App::_Script(BMessage* message)
{
	BMessage reply(B_REPLY);
	switch (message->what) {
		case kScriptAddCode:
		{
			std::string code = NormalizeCode(message->GetString("code", ""));
			if (code.empty()) {
				reply.AddString("result", "not a valid EAN, UPC or ISBN");
				break;
			}
			BMessage request(kMsgFindCode);
			request.AddString("code", code.c_str());
			request.AddInt32("token", sNextScriptToken++);
			LibrarianMessenger().SendMessage(&request, this);
			reply.AddString("result", ("looking up " + code).c_str());
			break;
		}
		case kScriptAddSearch:
		{
			BMessage request(kMsgFindText);
			request.AddString("title", message->GetString("title", ""));
			request.AddString("creator", message->GetString("creator", ""));
			const char* type = message->GetString("type", "");
			request.AddInt32("type", type[0] == '\0' ? -1
				: (int32)MediaTypeFromKey(type, MediaType::CD));
			request.AddInt32("token", sNextScriptToken++);
			LibrarianMessenger().SendMessage(&request, this);
			reply.AddString("result", "searching");
			break;
		}
		case kScriptScanFile:
			ShowScanner(message->GetString("path", nullptr));
			reply.AddString("result", "scanning");
			break;
		case kScriptOpenScanner:
			ShowScanner();
			reply.AddString("result", "scanner open");
			break;
		default:
		{
			// The rest is about the main window: ask it, pass on its answer.
			if (fMainWindow == nullptr) {
				reply.AddString("result", "no window");
				break;
			}
			BMessage copy(*message);
			BMessage answer;
			if (BMessenger(fMainWindow).SendMessage(&copy, &answer, 5000000,
					5000000) == B_OK)
				reply.AddString("result", answer.GetString("result", ""));
			else
				reply.AddString("result", "timed out");
			break;
		}
	}
	message->SendReply(&reply);
}

}	// namespace aircase


int
main()
{
	aircase::App app;
	app.Run();
	return 0;
}
