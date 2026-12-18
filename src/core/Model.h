/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// The catalog's data: one MediaItem per record, CD, tape, MiniDisc or book
// the user owns. Everything here is portable C++ (it is tested on Linux).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "nlohmann/json.hpp"

namespace aircase {

using json = nlohmann::json;

enum class MediaType {
	Vinyl = 0,
	CD,
	Tape,
	MiniDisc,
	Book,
	Count
};

constexpr int kMediaTypeCount = (int)MediaType::Count;

const char* MediaTypeKey(MediaType type);			// "vinyl", "cd", ...
const char* MediaTypeName(MediaType type);			// "Vinyl", "CD", ...
const char* MediaTypePlural(MediaType type);		// "Vinyl", "CDs", ...
MediaType MediaTypeFromKey(const std::string& key, MediaType fallback);
bool IsMusic(MediaType type);

// Maps a MusicBrainz medium format ("12\" Vinyl", "Enhanced CD", "Cassette",
// "MiniDisc"...) to a type. Returns false for formats airCase does not
// catalog (digital media, DVDs...).
bool MediaTypeFromFormat(const std::string& format, MediaType& type);


struct Track {
	std::string position;		// "A1", "3", ...
	std::string title;
	std::string artist;			// only when it differs from the release's
	int64_t lengthMs = 0;		// 0 when unknown
};


struct Medium {
	int number = 1;
	std::string format;			// "12\" Vinyl", "CD", "Cassette"
	std::string title;			// a disc's own title, rarely set
	std::vector<Track> tracks;
};


// An artist or an author, with what Wikipedia or Open Library knows.
struct Person {
	std::string name;
	std::string id;				// "mb:<mbid>" or "ol:<key>"
	std::string kind;			// "Group", "Person", "Author"
	std::string lifeSpan;		// "1965 – present", "1903 – 1950"
	std::string area;			// "United Kingdom"
	std::string summary;		// a paragraph or two
	std::string summarySource;	// "Wikipedia", "Open Library"
	std::string pageUrl;		// where the summary comes from
	std::string imageUrl;
	std::string imageFile;		// downloaded picture, relative to the library
};


// What the user adds.
struct UserData {
	int rating = 0;				// 0..5 stars
	std::string condition;		// "Mint", "Near Mint", ... (Goldmine grading)
	std::string location;		// "Living room, shelf 2"
	std::string acquired;		// YYYY-MM-DD as typed
	std::string price;
	std::string tags;			// comma separated
	std::string notes;
	bool favorite = false;
	// When it was listened to (or read, for books), seconds since the
	// epoch, oldest first.
	std::vector<int64_t> played;

	int64_t LastPlayed() const { return played.empty() ? 0 : played.back(); }
};


struct MediaItem {
	std::string id;				// unique in the library
	MediaType type = MediaType::CD;
	std::string title;
	std::string creator;		// artist credit or authors, as displayed
	std::string barcode;		// digits as scanned
	std::string released;		// this edition: "YYYY", "YYYY-MM" or "YYYY-MM-DD"
	std::string firstReleased;	// the album's or work's first release
	int64_t added = 0;			// seconds since the epoch
	std::string format;			// "12\" Vinyl", "2×CD", "Paperback"
	std::string label;			// record label or publisher
	std::string catalogNumber;
	std::string country;
	std::string language;
	std::string edition;		// "Remastered", "First edition"
	// When the catalogue does not list this edition, the one its album
	// details come from ("CD, 2017"); empty when it is this edition.
	std::string basedOn;
	std::vector<std::string> genres;
	int pages = 0;				// books
	std::string description;	// the release's or the book's own text
	std::string source;			// "musicbrainz:<mbid>", "openlibrary:<key>", "manual"
	std::string sourceUrl;		// a page about it
	std::string coverUrl;
	std::string coverFile;		// downloaded cover, relative to the library
	std::string photoFile;		// the user's own scan, relative to the library
	std::vector<Medium> media;	// track lists (music) or contents (books)
	std::vector<Person> creators;
	UserData user;
	// Added before its details came: they are being looked up (and are
	// looked up again at the next start if airCase quit meanwhile).
	bool pending = false;

	int TrackCount() const;
	int64_t TotalLengthMs() const;
	// The date to sort and group by: the first release when known, else
	// this edition's.
	const std::string& ReleaseDate() const
		{ return firstReleased.empty() ? released : firstReleased; }
	// The year of ReleaseDate(), or 0.
	int Year() const;
	const std::string& CoverPath() const
		{ return coverFile.empty() ? photoFile : coverFile; }
};


json ToJson(const Track& track);
json ToJson(const Medium& medium);
json ToJson(const Person& person);
json ToJson(const UserData& user);
json ToJson(const MediaItem& item);
void FromJson(const json& value, Track& track);
void FromJson(const json& value, Medium& medium);
void FromJson(const json& value, Person& person);
void FromJson(const json& value, UserData& user);
void FromJson(const json& value, MediaItem& item);

// "4:05", "1:02:33"
std::string FormatDuration(int64_t ms);
// "1977", "March 1977", "4 March 1977" from "YYYY[-MM[-DD]]".
std::string FormatReleaseDate(const std::string& date);
// Turns the many ways dates are written ("June 2003", "Jun 01, 2003",
// "2003-06", "c1999", "2003") into "YYYY[-MM[-DD]]"; "" when it has no year.
std::string NormalizeDate(const std::string& text);
// A sortable number: YYYYMMDD with unknown parts as 0.
int64_t DateSortKey(const std::string& date);

std::string Trim(const std::string& text);
std::string ToLower(const std::string& text);

}	// namespace aircase
