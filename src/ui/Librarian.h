/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// The thread that talks to the catalog services: finds candidates for a
// code or a typed search and completes an item (details, cover, artist
// pictures downloaded into the library). Requests are BMessages; answers go
// back to the request's sender (its reply messenger).
#pragma once

#include <Looper.h>

#include <atomic>
#include <memory>
#include <string>

namespace aircase {

class Catalog;
class CurlHttp;
class Library;
struct MediaItem;

class Librarian : public BLooper {
public:
	explicit Librarian(Library& library);
	~Librarian() override;

	void MessageReceived(BMessage* message) override;

	// Stops what is running (a window closed); later requests run normally.
	void CancelCurrent() { fCancelled = true; }

	// Downloads the item's pictures that are missing; true if any changed.
	bool FetchImages(Catalog& catalog, MediaItem& item);

private:
	void _FindCode(BMessage* message);
	void _FindText(BMessage* message);
	void _Complete(BMessage* message);

	Library& fLibrary;
	std::unique_ptr<CurlHttp> fHttp;
	std::unique_ptr<Catalog> fCatalog;
	std::atomic<bool> fCancelled;
};

}	// namespace aircase
