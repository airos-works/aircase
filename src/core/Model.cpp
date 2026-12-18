/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "Model.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace aircase {

namespace {

struct TypeInfo {
	const char* key;
	const char* name;
	const char* plural;
};

const TypeInfo kTypes[kMediaTypeCount] = {
	{ "vinyl", "Vinyl", "Vinyl" },
	{ "cd", "CD", "CDs" },
	{ "tape", "Tape", "Tapes" },
	{ "minidisc", "MiniDisc", "MiniDiscs" },
	{ "book", "Book", "Books" },
};


std::string
String(const json& value, const char* key)
{
	auto found = value.find(key);
	if (found == value.end() || !found->is_string())
		return std::string();
	return found->get<std::string>();
}


int64_t
Integer(const json& value, const char* key)
{
	auto found = value.find(key);
	if (found == value.end() || !found->is_number())
		return 0;
	return found->get<int64_t>();
}


bool
Contains(const std::string& text, const char* word)
{
	return text.find(word) != std::string::npos;
}

}	// namespace


const char*
MediaTypeKey(MediaType type)
{
	int index = (int)type;
	return index >= 0 && index < kMediaTypeCount ? kTypes[index].key : "cd";
}


const char*
MediaTypeName(MediaType type)
{
	int index = (int)type;
	return index >= 0 && index < kMediaTypeCount ? kTypes[index].name : "CD";
}


const char*
MediaTypePlural(MediaType type)
{
	int index = (int)type;
	return index >= 0 && index < kMediaTypeCount ? kTypes[index].plural : "CDs";
}


MediaType
MediaTypeFromKey(const std::string& key, MediaType fallback)
{
	for (int i = 0; i < kMediaTypeCount; i++) {
		if (key == kTypes[i].key)
			return (MediaType)i;
	}
	return fallback;
}


bool
IsMusic(MediaType type)
{
	return type != MediaType::Book;
}


bool
MediaTypeFromFormat(const std::string& format, MediaType& type)
{
	std::string lower = ToLower(format);
	if (lower.empty())
		return false;
	if (Contains(lower, "minidisc") || Contains(lower, "mini disc")) {
		type = MediaType::MiniDisc;
		return true;
	}
	if (Contains(lower, "vinyl") || Contains(lower, "shellac")
		|| Contains(lower, "flexi") || Contains(lower, "acetate")
		|| Contains(lower, "lathe")) {
		type = MediaType::Vinyl;
		return true;
	}
	if (Contains(lower, "cassette") || Contains(lower, "8-track")
		|| Contains(lower, "cartridge") || lower == "dat"
		|| Contains(lower, "reel") || Contains(lower, "tape")
		|| Contains(lower, "dcc")) {
		type = MediaType::Tape;
		return true;
	}
	if (Contains(lower, "dvd") || Contains(lower, "blu-ray")
		|| Contains(lower, "digital") || Contains(lower, "vhs")
		|| Contains(lower, "laserdisc"))
		return false;
	if (Contains(lower, "cd") || Contains(lower, "compact disc")
		|| Contains(lower, "hdcd") || Contains(lower, "sacd")
		|| Contains(lower, "blu-spec")) {
		type = MediaType::CD;
		return true;
	}
	return false;
}


int
MediaItem::TrackCount() const
{
	int count = 0;
	for (const Medium& medium : media)
		count += (int)medium.tracks.size();
	return count;
}


int64_t
MediaItem::TotalLengthMs() const
{
	int64_t total = 0;
	for (const Medium& medium : media) {
		for (const Track& track : medium.tracks)
			total += track.lengthMs;
	}
	return total;
}


int
MediaItem::Year() const
{
	const std::string& date = ReleaseDate();
	if (date.size() < 4)
		return 0;
	return atoi(date.substr(0, 4).c_str());
}


// #pragma mark - JSON


json
ToJson(const Track& track)
{
	json value = { { "position", track.position }, { "title", track.title } };
	if (!track.artist.empty())
		value["artist"] = track.artist;
	if (track.lengthMs > 0)
		value["length"] = track.lengthMs;
	return value;
}


json
ToJson(const Medium& medium)
{
	json tracks = json::array();
	for (const Track& track : medium.tracks)
		tracks.push_back(ToJson(track));
	json value = { { "number", medium.number }, { "format", medium.format },
		{ "tracks", tracks } };
	if (!medium.title.empty())
		value["title"] = medium.title;
	return value;
}


json
ToJson(const Person& person)
{
	return {
		{ "name", person.name }, { "id", person.id }, { "kind", person.kind },
		{ "lifeSpan", person.lifeSpan }, { "area", person.area },
		{ "summary", person.summary }, { "summarySource", person.summarySource },
		{ "pageUrl", person.pageUrl }, { "imageUrl", person.imageUrl },
		{ "imageFile", person.imageFile }
	};
}


json
ToJson(const UserData& user)
{
	return {
		{ "rating", user.rating }, { "condition", user.condition },
		{ "location", user.location }, { "acquired", user.acquired },
		{ "price", user.price }, { "tags", user.tags }, { "notes", user.notes },
		{ "favorite", user.favorite }, { "played", user.played }
	};
}


json
ToJson(const MediaItem& item)
{
	json media = json::array();
	for (const Medium& medium : item.media)
		media.push_back(ToJson(medium));
	json creators = json::array();
	for (const Person& person : item.creators)
		creators.push_back(ToJson(person));
	json value = {
		{ "id", item.id }, { "type", MediaTypeKey(item.type) },
		{ "title", item.title }, { "creator", item.creator },
		{ "barcode", item.barcode }, { "released", item.released },
		{ "firstReleased", item.firstReleased },
		{ "added", item.added }, { "format", item.format },
		{ "label", item.label }, { "catalogNumber", item.catalogNumber },
		{ "country", item.country }, { "language", item.language },
		{ "edition", item.edition }, { "basedOn", item.basedOn },
		{ "genres", item.genres },
		{ "pages", item.pages }, { "description", item.description },
		{ "source", item.source }, { "sourceUrl", item.sourceUrl },
		{ "coverUrl", item.coverUrl }, { "coverFile", item.coverFile },
		{ "photoFile", item.photoFile }, { "media", media },
		{ "creators", creators }, { "user", ToJson(item.user) }
	};
	if (item.pending)
		value["pending"] = true;
	return value;
}


void
FromJson(const json& value, Track& track)
{
	track.position = String(value, "position");
	track.title = String(value, "title");
	track.artist = String(value, "artist");
	track.lengthMs = Integer(value, "length");
}


void
FromJson(const json& value, Medium& medium)
{
	medium.number = (int)Integer(value, "number");
	medium.format = String(value, "format");
	medium.title = String(value, "title");
	medium.tracks.clear();
	auto tracks = value.find("tracks");
	if (tracks != value.end() && tracks->is_array()) {
		for (const json& entry : *tracks) {
			Track track;
			FromJson(entry, track);
			medium.tracks.push_back(track);
		}
	}
}


void
FromJson(const json& value, Person& person)
{
	person.name = String(value, "name");
	person.id = String(value, "id");
	person.kind = String(value, "kind");
	person.lifeSpan = String(value, "lifeSpan");
	person.area = String(value, "area");
	person.summary = String(value, "summary");
	person.summarySource = String(value, "summarySource");
	person.pageUrl = String(value, "pageUrl");
	person.imageUrl = String(value, "imageUrl");
	person.imageFile = String(value, "imageFile");
}


void
FromJson(const json& value, UserData& user)
{
	user.rating = std::clamp((int)Integer(value, "rating"), 0, 5);
	user.condition = String(value, "condition");
	user.location = String(value, "location");
	user.acquired = String(value, "acquired");
	user.price = String(value, "price");
	user.tags = String(value, "tags");
	user.notes = String(value, "notes");
	auto favorite = value.find("favorite");
	user.favorite = favorite != value.end() && favorite->is_boolean()
		&& favorite->get<bool>();
	user.played.clear();
	auto played = value.find("played");
	if (played != value.end() && played->is_array()) {
		for (const json& when : *played) {
			if (when.is_number_integer() && when.get<int64_t>() > 0)
				user.played.push_back(when.get<int64_t>());
		}
		std::sort(user.played.begin(), user.played.end());
	}
}


void
FromJson(const json& value, MediaItem& item)
{
	item.id = String(value, "id");
	item.type = MediaTypeFromKey(String(value, "type"), MediaType::CD);
	item.title = String(value, "title");
	item.creator = String(value, "creator");
	item.barcode = String(value, "barcode");
	item.released = String(value, "released");
	item.firstReleased = String(value, "firstReleased");
	item.added = Integer(value, "added");
	item.format = String(value, "format");
	item.label = String(value, "label");
	item.catalogNumber = String(value, "catalogNumber");
	item.country = String(value, "country");
	item.language = String(value, "language");
	item.edition = String(value, "edition");
	item.basedOn = String(value, "basedOn");
	item.genres.clear();
	auto genres = value.find("genres");
	if (genres != value.end() && genres->is_array()) {
		for (const json& genre : *genres) {
			if (genre.is_string())
				item.genres.push_back(genre.get<std::string>());
		}
	}
	item.pages = (int)Integer(value, "pages");
	item.description = String(value, "description");
	item.source = String(value, "source");
	item.sourceUrl = String(value, "sourceUrl");
	item.coverUrl = String(value, "coverUrl");
	item.coverFile = String(value, "coverFile");
	item.photoFile = String(value, "photoFile");
	auto pending = value.find("pending");
	item.pending = pending != value.end() && pending->is_boolean()
		&& pending->get<bool>();
	item.media.clear();
	auto media = value.find("media");
	if (media != value.end() && media->is_array()) {
		for (const json& entry : *media) {
			Medium medium;
			FromJson(entry, medium);
			item.media.push_back(medium);
		}
	}
	item.creators.clear();
	auto creators = value.find("creators");
	if (creators != value.end() && creators->is_array()) {
		for (const json& entry : *creators) {
			Person person;
			FromJson(entry, person);
			item.creators.push_back(person);
		}
	}
	auto user = value.find("user");
	if (user != value.end() && user->is_object())
		FromJson(*user, item.user);
}


// #pragma mark - text


std::string
FormatDuration(int64_t ms)
{
	if (ms <= 0)
		return std::string();
	int64_t seconds = (ms + 500) / 1000;
	char text[32];
	if (seconds >= 3600) {
		snprintf(text, sizeof(text), "%d:%02d:%02d", (int)(seconds / 3600),
			(int)(seconds / 60 % 60), (int)(seconds % 60));
	} else {
		snprintf(text, sizeof(text), "%d:%02d", (int)(seconds / 60),
			(int)(seconds % 60));
	}
	return text;
}


namespace {

const char* kMonths[12] = { "January", "February", "March", "April", "May",
	"June", "July", "August", "September", "October", "November", "December" };

}	// namespace


std::string
FormatReleaseDate(const std::string& date)
{
	int year = 0, month = 0, day = 0;
	if (sscanf(date.c_str(), "%d-%d-%d", &year, &month, &day) < 1 || year <= 0)
		return date;
	char text[64];
	if (month >= 1 && month <= 12 && day >= 1)
		snprintf(text, sizeof(text), "%d %s %d", day, kMonths[month - 1], year);
	else if (month >= 1 && month <= 12)
		snprintf(text, sizeof(text), "%s %d", kMonths[month - 1], year);
	else
		snprintf(text, sizeof(text), "%d", year);
	return text;
}


std::string
NormalizeDate(const std::string& input)
{
	std::string text = Trim(input);
	if (text.empty())
		return std::string();
	// Already ISO-like.
	int year = 0, month = 0, day = 0;
	if (text.size() >= 4 && isdigit((unsigned char)text[0])
		&& isdigit((unsigned char)text[1]) && isdigit((unsigned char)text[2])
		&& isdigit((unsigned char)text[3])
		&& (text.size() == 4 || text[4] == '-')) {
		int parts = sscanf(text.c_str(), "%d-%d-%d", &year, &month, &day);
		char out[48];
		if (parts >= 3 && month >= 1 && month <= 12 && day >= 1 && day <= 31)
			snprintf(out, sizeof(out), "%04d-%02d-%02d", year, month, day);
		else if (parts >= 2 && month >= 1 && month <= 12)
			snprintf(out, sizeof(out), "%04d-%02d", year, month);
		else
			snprintf(out, sizeof(out), "%04d", year);
		return out;
	}
	// Free text: find a four-digit year, a month name and a day number.
	std::string lower = ToLower(text);
	for (size_t i = 0; i + 4 <= lower.size(); i++) {
		if (isdigit((unsigned char)lower[i]) && isdigit((unsigned char)lower[i + 1])
			&& isdigit((unsigned char)lower[i + 2])
			&& isdigit((unsigned char)lower[i + 3])
			&& (i + 4 == lower.size() || !isdigit((unsigned char)lower[i + 4]))
			&& (i == 0 || !isdigit((unsigned char)lower[i - 1]))) {
			year = atoi(lower.substr(i, 4).c_str());
			break;
		}
	}
	if (year < 1000)
		return std::string();
	for (int m = 0; m < 12; m++) {
		std::string name = ToLower(kMonths[m]);
		if (lower.find(name.substr(0, 3)) != std::string::npos) {
			month = m + 1;
			break;
		}
	}
	if (month > 0) {
		// A one- or two-digit number that is not part of the year.
		for (size_t i = 0; i < lower.size(); i++) {
			if (!isdigit((unsigned char)lower[i]))
				continue;
			size_t end = i;
			while (end < lower.size() && isdigit((unsigned char)lower[end]))
				end++;
			if (end - i <= 2) {
				int value = atoi(lower.substr(i, end - i).c_str());
				if (value >= 1 && value <= 31) {
					day = value;
					break;
				}
			}
			i = end;
		}
	}
	char out[48];
	if (month > 0 && day > 0)
		snprintf(out, sizeof(out), "%04d-%02d-%02d", year, month, day);
	else if (month > 0)
		snprintf(out, sizeof(out), "%04d-%02d", year, month);
	else
		snprintf(out, sizeof(out), "%04d", year);
	return out;
}


int64_t
DateSortKey(const std::string& date)
{
	int year = 0, month = 0, day = 0;
	sscanf(date.c_str(), "%d-%d-%d", &year, &month, &day);
	return (int64_t)year * 10000 + month * 100 + day;
}


std::string
Trim(const std::string& text)
{
	size_t begin = text.find_first_not_of(" \t\r\n");
	if (begin == std::string::npos)
		return std::string();
	size_t end = text.find_last_not_of(" \t\r\n");
	return text.substr(begin, end - begin + 1);
}


std::string
ToLower(const std::string& text)
{
	std::string lower = text;
	std::transform(lower.begin(), lower.end(), lower.begin(),
		[](unsigned char c) { return (char)tolower(c); });
	return lower;
}

}	// namespace aircase
