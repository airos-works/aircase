/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "Library.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <random>
#include <sys/stat.h>
#include <unistd.h>

namespace aircase {

namespace {

const char* kSortNames[(int)SortKey::Count] = {
	"Date added", "Release date", "Type", "Title", "Artist / author",
	"Recently listened / read", "Least recently listened / read"
};


std::string
SortableText(const std::string& text)
{
	std::string lower = ToLower(Trim(text));
	for (const char* article : { "the ", "a ", "an " }) {
		size_t length = strlen(article);
		if (lower.compare(0, length, article) == 0 && lower.size() > length)
			return lower.substr(length);
	}
	return lower;
}


bool
Matches(const MediaItem& item, const std::string& search)
{
	if (search.empty())
		return true;
	std::string needle = ToLower(Trim(search));
	if (needle.empty())
		return true;
	for (const std::string* field : { &item.title, &item.creator, &item.label,
			&item.user.tags, &item.user.location, &item.barcode,
			&item.catalogNumber }) {
		if (ToLower(*field).find(needle) != std::string::npos)
			return true;
	}
	for (const std::string& genre : item.genres) {
		if (ToLower(genre).find(needle) != std::string::npos)
			return true;
	}
	return false;
}

}	// namespace


const char*
SortKeyName(SortKey key, int type)
{
	if (IsPlayedSort(key) && type >= 0) {
		bool recent = key == SortKey::RecentlyPlayed;
		if (type == (int)MediaType::Book)
			return recent ? "Recently read" : "Least recently read";
		return recent ? "Recently listened" : "Least recently listened";
	}
	int index = (int)key;
	return index >= 0 && index < (int)SortKey::Count ? kSortNames[index] : "";
}


std::string
GroupLabel(const MediaItem& item, SortKey key, int type, time_t now)
{
	switch (key) {
		case SortKey::RecentlyPlayed:
		case SortKey::LeastPlayed:
		{
			time_t when = (time_t)item.user.LastPlayed();
			if (when == 0) {
				if (type < 0)
					return "Not listened to or read yet";
				return type == (int)MediaType::Book ? "Not read yet"
					: "Not listened to yet";
			}
			if (now == 0)
				now = time(nullptr);
			struct tm local, today;
			localtime_r(&when, &local);
			localtime_r(&now, &today);
			today.tm_hour = today.tm_min = today.tm_sec = 0;
			time_t midnight = mktime(&today);
			if (when >= midnight)
				return "Today";
			if (when >= midnight - 6 * 24 * 3600)
				return "This week";
			char text[64];
			strftime(text, sizeof(text), "%B %Y", &local);
			return text;
		}
		case SortKey::Type:
			return MediaTypePlural(item.type);
		case SortKey::Released:
		{
			int year = item.Year();
			if (year <= 0)
				return "Unknown year";
			char text[16];
			snprintf(text, sizeof(text), "%ds", year / 10 * 10);
			return text;
		}
		case SortKey::Added:
		{
			time_t when = (time_t)item.added;
			struct tm local;
			localtime_r(&when, &local);
			char text[64];
			strftime(text, sizeof(text), "%B %Y", &local);
			return text;
		}
		case SortKey::Title:
		case SortKey::Creator:
		{
			std::string text = SortableText(key == SortKey::Title
				? item.title : item.creator);
			if (text.empty())
				return "#";
			unsigned char first = (unsigned char)text[0];
			if (isalpha(first))
				return std::string(1, (char)toupper(first));
			return "#";
		}
		default:
			return std::string();
	}
}


Library::Library(const std::string& directory)
	:
	fDirectory(directory)
{
}


std::string
Library::PathFor(const std::string& relative) const
{
	if (relative.empty())
		return std::string();
	if (relative[0] == '/')
		return relative;
	return fDirectory + "/" + relative;
}


bool
Library::Load(std::string* error)
{
	std::string data;
	std::vector<MediaItem> items;
	if (ReadFile(fDirectory + "/library.json", data)) {
		json document = json::parse(data, nullptr, false);
		if (document.is_discarded() || !document.is_object()) {
			if (error != nullptr)
				*error = "library.json is damaged";
			// Keep the damaged file for the user; start empty.
			rename((fDirectory + "/library.json").c_str(),
				(fDirectory + "/library.json.damaged").c_str());
		} else {
			auto list = document.find("items");
			if (list != document.end() && list->is_array()) {
				for (const json& entry : *list) {
					MediaItem item;
					FromJson(entry, item);
					if (!item.id.empty())
						items.push_back(item);
				}
			}
		}
	}
	std::lock_guard<std::mutex> lock(fLock);
	fItems = std::move(items);
	return true;
}


bool
Library::Save(std::string* error) const
{
	json list = json::array();
	{
		std::lock_guard<std::mutex> lock(fLock);
		for (const MediaItem& item : fItems)
			list.push_back(ToJson(item));
	}
	json document = { { "version", 1 }, { "items", list } };
	if (!MakeDirectories(fDirectory)) {
		if (error != nullptr)
			*error = "cannot create " + fDirectory;
		return false;
	}
	return WriteFileAtomically(fDirectory + "/library.json",
		document.dump(1, '\t'), error);
}


std::vector<MediaItem>
Library::Items() const
{
	std::lock_guard<std::mutex> lock(fLock);
	return fItems;
}


bool
Library::Get(const std::string& id, MediaItem& item) const
{
	std::lock_guard<std::mutex> lock(fLock);
	for (const MediaItem& candidate : fItems) {
		if (candidate.id == id) {
			item = candidate;
			return true;
		}
	}
	return false;
}


size_t
Library::Count() const
{
	std::lock_guard<std::mutex> lock(fLock);
	return fItems.size();
}


std::string
Library::Add(MediaItem item)
{
	if (item.id.empty())
		item.id = NewId();
	if (item.added == 0)
		item.added = Now();
	std::lock_guard<std::mutex> lock(fLock);
	fItems.push_back(item);
	return item.id;
}


bool
Library::Update(const MediaItem& item)
{
	std::lock_guard<std::mutex> lock(fLock);
	for (MediaItem& candidate : fItems) {
		if (candidate.id == item.id) {
			candidate = item;
			return true;
		}
	}
	return false;
}


bool
Library::Remove(const std::string& id)
{
	std::lock_guard<std::mutex> lock(fLock);
	auto found = std::find_if(fItems.begin(), fItems.end(),
		[&](const MediaItem& item) { return item.id == id; });
	if (found == fItems.end())
		return false;
	fItems.erase(found);
	return true;
}


bool
Library::FindSource(const std::string& source, MediaItem& item) const
{
	if (source.empty() || source == "manual")
		return false;
	std::lock_guard<std::mutex> lock(fLock);
	for (const MediaItem& candidate : fItems) {
		if (candidate.source == source) {
			item = candidate;
			return true;
		}
	}
	return false;
}


bool
Library::FindBarcode(const std::string& barcode, MediaItem& item) const
{
	if (barcode.empty())
		return false;
	std::lock_guard<std::mutex> lock(fLock);
	for (const MediaItem& candidate : fItems) {
		if (SameBarcode(candidate.barcode, barcode)) {
			item = candidate;
			return true;
		}
	}
	return false;
}


std::vector<MediaItem>
Library::Query(const ViewOptions& options) const
{
	std::vector<MediaItem> items;
	{
		std::lock_guard<std::mutex> lock(fLock);
		for (const MediaItem& item : fItems) {
			if (options.type >= 0 && (int)item.type != options.type)
				continue;
			if (!Matches(item, options.search))
				continue;
			items.push_back(item);
		}
	}
	// Each comparison says "a before b" in ascending order; ties fall back to
	// creator, title and then the order of adding, so the result is stable.
	auto tieBreak = [](const MediaItem& a, const MediaItem& b) {
		std::string ca = SortableText(a.creator), cb = SortableText(b.creator);
		if (ca != cb)
			return ca < cb;
		std::string ta = SortableText(a.title), tb = SortableText(b.title);
		if (ta != tb)
			return ta < tb;
		return a.added < b.added;
	};
	auto less = [&](const MediaItem& a, const MediaItem& b) {
		switch (options.sort) {
			case SortKey::Added:
				if (a.added != b.added)
					return a.added < b.added;
				break;
			case SortKey::Released:
			{
				int64_t ka = DateSortKey(a.ReleaseDate()), kb = DateSortKey(b.ReleaseDate());
				if (ka != kb) {
					// Unknown dates go last whichever way the sort goes.
					if (ka == 0 || kb == 0)
						return options.descending ? ka == 0 : kb == 0;
					return ka < kb;
				}
				break;
			}
			case SortKey::Type:
				if (a.type != b.type)
					return a.type < b.type;
				break;
			case SortKey::Title:
			{
				std::string ta = SortableText(a.title), tb = SortableText(b.title);
				if (ta != tb)
					return ta < tb;
				break;
			}
			case SortKey::RecentlyPlayed:
			case SortKey::LeastPlayed:
				// Never played (0) is the oldest: first going up, last
				// going down.
				if (a.user.LastPlayed() != b.user.LastPlayed())
					return a.user.LastPlayed() < b.user.LastPlayed();
				break;
			case SortKey::Creator:
			default:
				break;
		}
		return tieBreak(a, b);
	};
	std::stable_sort(items.begin(), items.end(),
		[&](const MediaItem& a, const MediaItem& b) {
			return options.descending ? less(b, a) : less(a, b);
		});
	return items;
}


int
Library::CountOfType(MediaType type) const
{
	std::lock_guard<std::mutex> lock(fLock);
	int count = 0;
	for (const MediaItem& item : fItems) {
		if (item.type == type)
			count++;
	}
	return count;
}


std::string
Library::NewId()
{
	static std::mutex lock;
	static std::mt19937_64 generator(std::random_device{}()
		^ (uint64_t)time(nullptr));
	std::lock_guard<std::mutex> guard(lock);
	char text[24];
	snprintf(text, sizeof(text), "%016llx",
		(unsigned long long)generator());
	return text;
}


int64_t
Library::Now()
{
	return (int64_t)time(nullptr);
}


bool
SameBarcode(const std::string& a, const std::string& b)
{
	size_t i = a.find_first_not_of('0');
	size_t j = b.find_first_not_of('0');
	if (i == std::string::npos || j == std::string::npos)
		return false;
	return a.compare(i, std::string::npos, b, j, std::string::npos) == 0;
}


bool
WriteFileAtomically(const std::string& path, const std::string& data,
	std::string* error)
{
	std::string temporary = path + ".new";
	int fd = open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0) {
		if (error != nullptr)
			*error = "cannot write " + path + ": " + strerror(errno);
		return false;
	}
	size_t written = 0;
	while (written < data.size()) {
		ssize_t result = write(fd, data.data() + written, data.size() - written);
		if (result < 0) {
			if (errno == EINTR)
				continue;
			if (error != nullptr)
				*error = "cannot write " + path + ": " + strerror(errno);
			close(fd);
			unlink(temporary.c_str());
			return false;
		}
		written += (size_t)result;
	}
	fsync(fd);
	close(fd);
	if (rename(temporary.c_str(), path.c_str()) != 0) {
		if (error != nullptr)
			*error = "cannot replace " + path + ": " + strerror(errno);
		unlink(temporary.c_str());
		return false;
	}
	return true;
}


bool
ReadFile(const std::string& path, std::string& data)
{
	FILE* file = fopen(path.c_str(), "rb");
	if (file == nullptr)
		return false;
	data.clear();
	char buffer[65536];
	size_t count;
	while ((count = fread(buffer, 1, sizeof(buffer), file)) > 0)
		data.append(buffer, count);
	fclose(file);
	return true;
}


bool
MakeDirectories(const std::string& path)
{
	if (path.empty())
		return false;
	std::string partial;
	size_t position = 0;
	while (position != std::string::npos) {
		position = path.find('/', position + 1);
		partial = path.substr(0, position);
		if (partial.empty())
			continue;
		if (mkdir(partial.c_str(), 0755) != 0 && errno != EEXIST)
			return false;
	}
	struct stat info;
	return stat(path.c_str(), &info) == 0 && S_ISDIR(info.st_mode);
}

}	// namespace aircase
