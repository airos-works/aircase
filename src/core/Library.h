/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// The user's catalog on disk: library.json plus a folder of pictures
// (covers, artist photos, the user's own scans), all under one directory
// (~/config/settings/airCase on air/OS, AIRCASE_LIBRARY_DIR to override).
#pragma once

#include <ctime>
#include <mutex>
#include <string>
#include <vector>

#include "Model.h"

namespace aircase {

enum class SortKey {
	Added = 0,		// date added to the catalog
	Released,		// release / publication date
	Type,			// media type, then artist and title
	Title,
	Creator,		// artist or author
	RecentlyPlayed,	// last listened to or read, newest first
	LeastPlayed,	// the same, never played first
	Count
};

inline bool
IsPlayedSort(SortKey key)
{
	return key == SortKey::RecentlyPlayed || key == SortKey::LeastPlayed;
}

// `type` is the shelf's filter (-1: all): books are read, the rest
// listened to.
const char* SortKeyName(SortKey key, int type = -1);

struct ViewOptions {
	// -1 for every type, else a MediaType.
	int type = -1;
	SortKey sort = SortKey::Added;
	bool descending = true;
	std::string search;		// matched against title, creator, label, tags
};

// A heading the shelf shows for a run of items ("Vinyl", "1970s", "March 2026").
std::string GroupLabel(const MediaItem& item, SortKey key, int type = -1,
	time_t now = 0);

class Library {
public:
	explicit Library(const std::string& directory);

	const std::string& Directory() const { return fDirectory; }
	std::string ImageDirectory() const { return fDirectory + "/images"; }
	std::string PathFor(const std::string& relative) const;

	// Reads library.json; a missing file is an empty library.
	bool Load(std::string* error = nullptr);
	// Writes library.json atomically (temporary file + rename).
	bool Save(std::string* error = nullptr) const;

	std::vector<MediaItem> Items() const;
	bool Get(const std::string& id, MediaItem& item) const;
	size_t Count() const;
	// Adds an item, giving it an id and an added time when it has none.
	std::string Add(MediaItem item);
	bool Update(const MediaItem& item);
	bool Remove(const std::string& id);
	// An item with this barcode, for "already in your case".
	bool FindBarcode(const std::string& barcode, MediaItem& item) const;
	// The item looked up from this source ("musicbrainz:<id>", ...).
	bool FindSource(const std::string& source, MediaItem& item) const;

	// The items to show, filtered and sorted.
	std::vector<MediaItem> Query(const ViewOptions& options) const;
	int CountOfType(MediaType type) const;

	static std::string NewId();
	static int64_t Now();

private:
	std::string fDirectory;
	mutable std::mutex fLock;
	std::vector<MediaItem> fItems;
};

// Barcode digits compared without leading zeros (UPC-A 12 digits is the
// EAN-13 with a leading zero).
bool SameBarcode(const std::string& a, const std::string& b);

bool WriteFileAtomically(const std::string& path, const std::string& data,
	std::string* error = nullptr);
bool ReadFile(const std::string& path, std::string& data);
bool MakeDirectories(const std::string& path);

}	// namespace aircase
