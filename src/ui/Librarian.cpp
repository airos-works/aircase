/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "Librarian.h"

#include <Language.h>
#include <Locale.h>
#include <Message.h>

#include "Messages.h"
#include "core/Library.h"
#include "core/Lookup.h"
#include "net/CurlHttp.h"

namespace aircase {

namespace {

std::string
UserLanguage()
{
	BLanguage language;
	if (BLocale::Default()->GetLanguage(&language) == B_OK) {
		std::string code = language.Code();
		size_t cut = code.find_first_of("_-");
		if (cut != std::string::npos)
			code = code.substr(0, cut);
		if (code.size() >= 2 && code.size() <= 3)
			return code;
	}
	return "en";
}

}	// namespace


Librarian::Librarian(Library& library)
	:
	BLooper("librarian"),
	fLibrary(library),
	fHttp(new CurlHttp()),
	fCancelled(false)
{
	fCatalog.reset(new Catalog(*fHttp, Endpoints::FromEnvironment()));
	fCatalog->SetLanguage(UserLanguage());
	fCatalog->SetCancel(&fCancelled);
}


Librarian::~Librarian()
{
}


void
Librarian::MessageReceived(BMessage* message)
{
	// A cancel applies to what was running when it came.
	fCancelled = false;
	switch (message->what) {
		case kMsgFindCode:
			_FindCode(message);
			break;
		case kMsgFindText:
			_FindText(message);
			break;
		case kMsgCompleteItem:
			_Complete(message);
			break;
		case kMsgSetDiscogsToken:
			fCatalog->SetDiscogsToken(message->GetString("token", ""));
			break;
		default:
			BLooper::MessageReceived(message);
	}
}


static void
ReplyCandidates(BMessage* request, bool ok, const std::vector<Candidate>& found,
	const std::string& error)
{
	BMessage reply(kMsgCandidates);
	reply.AddInt32("token", request->GetInt32("token", 0));
	json list = json::array();
	for (const Candidate& candidate : found) {
		list.push_back({ { "item", ToJson(candidate.item) },
			{ "summary", candidate.summary }, { "score", candidate.score } });
	}
	reply.AddString("candidates", list.dump().c_str());
	if (!ok)
		reply.AddString("error", error.c_str());
	const char* code;
	if (request->FindString("code", &code) == B_OK)
		reply.AddString("code", code);
	request->SendReply(&reply);
}


void
Librarian::_FindCode(BMessage* message)
{
	std::string code = message->GetString("code", "");
	std::vector<Candidate> found;
	std::string error;
	bool ok = fCatalog->FindByBarcode(code, found, error);
	ReplyCandidates(message, ok, found, error);
}


void
Librarian::_FindText(BMessage* message)
{
	std::vector<Candidate> found;
	std::string error;
	bool ok = fCatalog->Search(message->GetString("title", ""),
		message->GetString("creator", ""), message->GetInt32("type", -1), found,
		error);
	ReplyCandidates(message, ok, found, error);
}


bool
Librarian::FetchImages(Catalog& catalog, MediaItem& item)
{
	bool changed = false;
	std::string error;
	std::string directory = fLibrary.ImageDirectory();
	if (item.coverFile.empty() && !item.coverUrl.empty()) {
		std::string name = "images/" + item.id + "-cover.jpg";
		if (catalog.Download(item.coverUrl, fLibrary.PathFor(name), error)) {
			item.coverFile = name;
			changed = true;
		}
	}
	for (size_t i = 0; i < item.creators.size(); i++) {
		Person& person = item.creators[i];
		if (!person.imageFile.empty() || person.imageUrl.empty())
			continue;
		std::string name = "images/" + item.id + "-person-" + std::to_string(i)
			+ ".jpg";
		if (catalog.Download(person.imageUrl, fLibrary.PathFor(name), error)) {
			person.imageFile = name;
			changed = true;
		}
	}
	return changed;
}


void
Librarian::_Complete(BMessage* message)
{
	MediaItem item;
	json value = json::parse(message->GetString("item", "{}"), nullptr, false);
	if (value.is_object())
		FromJson(value, item);
	if (item.id.empty())
		item.id = Library::NewId();
	if (item.added == 0)
		item.added = Library::Now();
	std::string error;
	bool ok = fCatalog->Complete(item, error);
	// A fresh lookup replaces the pictures too.
	if (ok && message->GetBool("refresh", false)) {
		item.coverFile.clear();
		for (Person& person : item.creators)
			person.imageFile.clear();
	}
	FetchImages(*fCatalog, item);
	BMessage reply(kMsgItemReady);
	reply.AddInt32("token", message->GetInt32("token", 0));
	reply.AddString("item", ToJson(item).dump().c_str());
	if (!ok)
		reply.AddString("error", error.c_str());
	message->SendReply(&reply);
}

}	// namespace aircase
