/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "Lookup.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <thread>

#include "Barcode.h"
#include "Library.h"

namespace aircase {

namespace {

std::string
Str(const json& value, const char* key)
{
	if (!value.is_object())
		return std::string();
	auto found = value.find(key);
	if (found == value.end())
		return std::string();
	if (found->is_string())
		return found->get<std::string>();
	if (found->is_number_integer())
		return std::to_string(found->get<int64_t>());
	return std::string();
}


int64_t
Int(const json& value, const char* key)
{
	if (!value.is_object())
		return 0;
	auto found = value.find(key);
	if (found == value.end() || !found->is_number())
		return 0;
	return found->get<int64_t>();
}


const json&
Member(const json& value, const char* key)
{
	static const json kNull;
	if (!value.is_object())
		return kNull;
	auto found = value.find(key);
	return found == value.end() ? kNull : *found;
}


std::string
Replace(std::string text, const std::string& from, const std::string& to)
{
	size_t at = text.find(from);
	if (at != std::string::npos)
		text.replace(at, from.size(), to);
	return text;
}


// Escapes Lucene's special characters in a user's words.
std::string
LuceneEscape(const std::string& text)
{
	std::string out;
	for (char c : text) {
		if (strchr("+-&|!(){}[]^\"~*?:\\/", c) != nullptr)
			out += '\\';
		out += c;
	}
	return out;
}


std::string
JoinNonEmpty(const std::vector<std::string>& parts, const char* separator)
{
	std::string out;
	for (const std::string& part : parts) {
		if (part.empty())
			continue;
		if (!out.empty())
			out += separator;
		out += part;
	}
	return out;
}


std::string
LanguageName(const std::string& code)
{
	static const std::map<std::string, std::string> kNames = {
		{ "eng", "English" }, { "fre", "French" }, { "fra", "French" },
		{ "ger", "German" }, { "deu", "German" }, { "spa", "Spanish" },
		{ "ita", "Italian" }, { "jpn", "Japanese" }, { "por", "Portuguese" },
		{ "dut", "Dutch" }, { "nld", "Dutch" }, { "swe", "Swedish" },
		{ "rus", "Russian" }, { "chi", "Chinese" }, { "zho", "Chinese" },
		{ "kor", "Korean" }, { "pol", "Polish" }, { "dan", "Danish" },
		{ "nor", "Norwegian" }, { "fin", "Finnish" }, { "lat", "Latin" },
		{ "gre", "Greek" }, { "ell", "Greek" }, { "heb", "Hebrew" },
		{ "ara", "Arabic" }, { "hin", "Hindi" }, { "tur", "Turkish" },
		{ "cze", "Czech" }, { "ces", "Czech" }, { "hun", "Hungarian" },
	};
	auto found = kNames.find(code);
	return found != kNames.end() ? found->second : code;
}


// MusicBrainz: one request a second for the whole program.
std::mutex sMusicBrainzLock;
std::chrono::steady_clock::time_point sLastMusicBrainz;
// Discogs allows sixty requests a minute with a token.
std::mutex sDiscogsLock;
std::chrono::steady_clock::time_point sLastDiscogs;

}	// namespace


// #pragma mark - Endpoints


Endpoints
Endpoints::WithBase(const std::string& base)
{
	Endpoints endpoints;
	endpoints.musicBrainz = base + "/musicbrainz/ws/2";
	endpoints.coverArt = base + "/coverart";
	endpoints.openLibrary = base + "/openlibrary";
	endpoints.openLibraryCovers = base + "/olcovers";
	endpoints.wikidata = base + "/wikidata/w/api.php";
	endpoints.wikipedia = base + "/wikipedia/%s/api/rest_v1";
	endpoints.discogs = base + "/discogs";
	return endpoints;
}


Endpoints
Endpoints::FromEnvironment()
{
	const char* base = getenv("AIRCASE_API_BASE");
	if (base != nullptr && base[0] != '\0')
		return WithBase(base);
	return Endpoints();
}


// #pragma mark - parsers


std::string
ArtistCreditName(const json& credit)
{
	std::string name;
	if (!credit.is_array())
		return name;
	for (const json& part : credit) {
		std::string partName = Str(part, "name");
		if (partName.empty())
			partName = Str(Member(part, "artist"), "name");
		name += partName + Str(part, "joinphrase");
	}
	return Trim(name);
}


std::string
DescribeFormats(const std::vector<Medium>& media)
{
	// Count runs of the same format: "2×CD + DVD".
	std::vector<std::pair<std::string, int>> counts;
	for (const Medium& medium : media) {
		std::string format = medium.format.empty() ? "Unknown format"
			: medium.format;
		if (!counts.empty() && counts.back().first == format)
			counts.back().second++;
		else
			counts.push_back({ format, 1 });
	}
	std::string out;
	for (auto& entry : counts) {
		if (!out.empty())
			out += " + ";
		if (entry.second > 1)
			out += std::to_string(entry.second) + "\u00d7";
		out += entry.first;
	}
	return out;
}


std::string
OpenLibraryText(const json& value)
{
	if (value.is_string())
		return Trim(value.get<std::string>());
	if (value.is_object())
		return Trim(Str(value, "value"));
	return std::string();
}


void
ItemFromRelease(const json& release, MediaItem& item)
{
	item.title = Str(release, "title");
	item.creator = ArtistCreditName(Member(release, "artist-credit"));
	item.released = NormalizeDate(Str(release, "date"));
	item.country = Str(release, "country");
	std::string barcode = Str(release, "barcode");
	if (!barcode.empty())
		item.barcode = barcode;
	std::string id = Str(release, "id");
	item.source = "musicbrainz:" + id;
	item.sourceUrl = "https://musicbrainz.org/release/" + id;
	item.edition = Str(release, "disambiguation");

	const json& group = Member(release, "release-group");
	std::string first = NormalizeDate(Str(group, "first-release-date"));
	if (!first.empty() && first != item.released)
		item.firstReleased = first;

	const json& labels = Member(release, "label-info");
	if (labels.is_array() && !labels.empty()) {
		item.label = Str(Member(labels[0], "label"), "name");
		item.catalogNumber = Str(labels[0], "catalog-number");
	}

	const json& languageInfo = Member(release, "text-representation");
	std::string language = Str(languageInfo, "language");
	if (!language.empty() && language != "zxx" && language != "mul")
		item.language = LanguageName(language);

	item.media.clear();
	const json& media = Member(release, "media");
	if (media.is_array()) {
		for (const json& entry : media) {
			Medium medium;
			medium.number = (int)Int(entry, "position");
			if (medium.number <= 0)
				medium.number = (int)item.media.size() + 1;
			medium.format = Str(entry, "format");
			medium.title = Str(entry, "title");
			const json& tracks = Member(entry, "tracks");
			if (tracks.is_array()) {
				for (const json& t : tracks) {
					Track track;
					track.position = Str(t, "number");
					if (track.position.empty())
						track.position = std::to_string(Int(t, "position"));
					track.title = Str(t, "title");
					track.lengthMs = Int(t, "length");
					const json& recording = Member(t, "recording");
					if (track.lengthMs == 0)
						track.lengthMs = Int(recording, "length");
					if (track.title.empty())
						track.title = Str(recording, "title");
					std::string trackArtist = ArtistCreditName(
						Member(t, "artist-credit"));
					if (!trackArtist.empty() && trackArtist != item.creator)
						track.artist = trackArtist;
					medium.tracks.push_back(track);
				}
			}
			item.media.push_back(medium);
		}
	}
	item.format = DescribeFormats(item.media);
	if (item.media.empty())
		item.format.clear();

	// The type from the first medium airCase knows.
	item.type = MediaType::CD;
	for (const Medium& medium : item.media) {
		MediaType type;
		if (MediaTypeFromFormat(medium.format, type)) {
			item.type = type;
			break;
		}
	}

	// Genres: the release group's, most voted first; else the release's.
	item.genres.clear();
	for (const json* source : { &Member(group, "genres"), &Member(release, "genres") }) {
		if (!source->is_array() || source->empty())
			continue;
		std::vector<std::pair<int64_t, std::string>> ranked;
		for (const json& genre : *source)
			ranked.push_back({ Int(genre, "count"), Str(genre, "name") });
		std::stable_sort(ranked.begin(), ranked.end(),
			[](const auto& a, const auto& b) { return a.first > b.first; });
		for (auto& entry : ranked) {
			if (item.genres.size() >= 5)
				break;
			if (!entry.second.empty())
				item.genres.push_back(entry.second);
		}
		break;
	}
}


void
CandidatesFromReleaseSearch(const json& document, const std::string& code,
	std::vector<Candidate>& found, bool anyFormat)
{
	const json& releases = Member(document, "releases");
	if (!releases.is_array())
		return;
	std::set<std::string> seen;
	for (const json& release : releases) {
		Candidate candidate;
		ItemFromRelease(release, candidate.item);
		candidate.score = (int)Int(release, "score");
		// Search results carry formats but no tracks.
		bool known = false, any = false;
		for (const Medium& medium : candidate.item.media) {
			any = true;
			MediaType type;
			if (MediaTypeFromFormat(medium.format, type))
				known = true;
		}
		if (any && !known && !anyFormat) {
			// Only DVDs, files...: nothing airCase catalogs, unless the
			// format is simply not entered.
			bool unknownFormat = false;
			for (const Medium& medium : candidate.item.media) {
				if (medium.format.empty())
					unknownFormat = true;
			}
			if (!unknownFormat)
				continue;
		}
		if (!code.empty() && !anyFormat && !candidate.item.barcode.empty()
			&& !SameBarcode(candidate.item.barcode, code))
			continue;
		if (candidate.item.barcode.empty())
			candidate.item.barcode = code;
		candidate.summary = JoinNonEmpty({
			candidate.item.format.empty() ? std::string("Format unknown")
				: candidate.item.format,
			candidate.item.country,
			candidate.item.released.substr(0, 4),
			candidate.item.label, candidate.item.catalogNumber }, " \u00b7 ");
		// The same edition entered twice looks the same to the user.
		std::string key = candidate.item.title + "|" + candidate.item.creator
			+ "|" + candidate.summary;
		if (!seen.insert(key).second)
			continue;
		found.push_back(candidate);
	}
	std::stable_sort(found.begin(), found.end(),
		[](const Candidate& a, const Candidate& b) {
			if (a.score != b.score)
				return a.score > b.score;
			// Dated releases first: the undated are usually sketchy entries.
			return !a.item.released.empty() && b.item.released.empty();
		});
}


// The format to show for an edition of `type` not otherwise known.
static std::string
PlainFormat(MediaType type)
{
	switch (type) {
		case MediaType::Vinyl: return "Vinyl";
		case MediaType::Tape: return "Cassette";
		case MediaType::MiniDisc: return "MiniDisc";
		case MediaType::CD: return "CD";
		default: return std::string();
	}
}


void
AlbumsAsOtherEdition(std::vector<Candidate>& releases, MediaType type,
	const std::string& barcode, std::vector<Candidate>& found)
{
	// The best edition of each album: physical ones (their track lists are
	// the album's) before digital, then the search's order.
	auto rank = [](const Candidate& c) {
		MediaType known;
		for (const Medium& medium : c.item.media) {
			if (MediaTypeFromFormat(medium.format, known))
				return 0;
		}
		return 1;
	};
	std::stable_sort(releases.begin(), releases.end(),
		[&](const Candidate& a, const Candidate& b) {
			if (a.score != b.score)
				return a.score > b.score;
			return rank(a) < rank(b);
		});
	std::set<std::string> albums;
	for (const Candidate& release : releases) {
		std::string key = release.item.title + "|" + release.item.creator;
		if (!albums.insert(key).second)
			continue;
		Candidate candidate = release;
		MediaItem& item = candidate.item;
		std::string year = item.released.substr(0, 4);
		item.basedOn = JoinNonEmpty({ item.format.empty() ? std::string("release")
			: item.format, year }, ", ");
		if (item.firstReleased.empty())
			item.firstReleased = item.released;
		item.released.clear();
		item.type = type;
		item.format = PlainFormat(type);
		item.barcode = barcode;
		item.catalogNumber.clear();
		item.country.clear();
		candidate.summary = item.format + " \u00b7 not listed: details from the "
			+ item.basedOn;
		candidate.score = std::min(candidate.score, 60);
		found.push_back(candidate);
		if (found.size() >= 6)
			break;
	}
}


std::string
DiscogsName(const std::string& name)
{
	std::string text = Trim(name);
	// Artists who share a name are numbered; an asterisk marks a name as
	// credited rather than the artist's own.
	if (!text.empty() && text.back() == '*')
		text.pop_back();
	size_t open = text.rfind(" (");
	if (open != std::string::npos && text.back() == ')') {
		bool digits = open + 2 < text.size() - 1;
		for (size_t i = open + 2; i + 1 < text.size(); i++) {
			if (!isdigit((unsigned char)text[i]))
				digits = false;
		}
		if (digits)
			text.erase(open);
	}
	return Trim(text);
}


std::string
DiscogsText(const std::string& text)
{
	// [a=Name], [l=Label], [url=...]text[/url], [b]...[/b], [a123456]
	std::string out;
	for (size_t i = 0; i < text.size(); i++) {
		if (text[i] != '[') {
			out += text[i];
			continue;
		}
		size_t close = text.find(']', i);
		if (close == std::string::npos) {
			out += text.substr(i);
			break;
		}
		std::string tag = text.substr(i + 1, close - i - 1);
		if (tag.size() > 2 && tag[1] == '=' && strchr("alm", tag[0]) != nullptr)
			out += DiscogsName(tag.substr(2));
		i = close;
	}
	// Leftover blank lines from removed markup.
	std::string clean;
	int newlines = 0;
	for (char c : out) {
		if (c == '\r')
			continue;
		newlines = c == '\n' ? newlines + 1 : 0;
		if (newlines <= 2)
			clean += c;
	}
	return Trim(clean);
}


int64_t
ParseDuration(const std::string& text)
{
	int64_t total = 0;
	int parts = 0;
	std::string number;
	for (char c : Trim(text) + ":") {
		if (isdigit((unsigned char)c))
			number += c;
		else if (c == ':' || c == '.') {
			if (number.empty() || number.size() > 3)
				return 0;
			total = total * 60 + atoll(number.c_str());
			number.clear();
			parts++;
		} else
			return 0;
	}
	if (parts < 2 || parts > 3)
		return 0;
	return total * 1000;
}


namespace {

MediaType
DiscogsType(const json& formats, bool& known)
{
	known = false;
	MediaType type = MediaType::CD;
	if (!formats.is_array())
		return type;
	for (const json& format : formats) {
		std::string name = format.is_string() ? format.get<std::string>()
			: Str(format, "name");
		if (MediaTypeFromFormat(name, type)) {
			known = true;
			return type;
		}
	}
	return MediaType::CD;
}


std::string
DigitsOnly(const std::string& text)
{
	std::string digits;
	for (char c : text) {
		if (isdigit((unsigned char)c))
			digits += c;
		else if (c != ' ' && c != '-' && c != '.')
			return std::string();
	}
	return digits;
}

}	// namespace


void
CandidatesFromDiscogsSearch(const json& document, const std::string& code,
	int type, std::vector<Candidate>& found)
{
	const json& results = Member(document, "results");
	if (!results.is_array())
		return;
	std::set<std::string> seen;
	for (const json& result : results) {
		int64_t id = Int(result, "id");
		if (id <= 0)
			continue;
		Candidate candidate;
		MediaItem& item = candidate.item;
		bool known = false;
		item.type = DiscogsType(Member(result, "format"), known);
		if (!known || (type >= 0 && (int)item.type != type))
			continue;
		if (!code.empty()) {
			// The search also finds codes that merely look alike.
			const json& codes = Member(result, "barcode");
			bool same = false;
			if (codes.is_array()) {
				for (const json& value : codes) {
					if (value.is_string() && SameBarcode(
							DigitsOnly(value.get<std::string>()), code))
						same = true;
				}
			}
			if (!same)
				continue;
			item.barcode = code;
		}
		// "Artist - Title"
		std::string title = Str(result, "title");
		size_t dash = title.find(" - ");
		if (dash != std::string::npos) {
			item.creator = DiscogsName(title.substr(0, dash));
			item.title = Trim(title.substr(dash + 3));
		} else
			item.title = title;
		item.released = Str(result, "year");
		item.country = Str(result, "country");
		const json& labels = Member(result, "label");
		if (labels.is_array() && !labels.empty() && labels[0].is_string())
			item.label = DiscogsName(labels[0].get<std::string>());
		item.catalogNumber = Str(result, "catno");
		if (ToLower(item.catalogNumber) == "none")
			item.catalogNumber.clear();
		std::vector<std::string> formats;
		const json& format = Member(result, "format");
		if (format.is_array()) {
			for (const json& part : format) {
				if (part.is_string() && formats.size() < 3)
					formats.push_back(part.get<std::string>());
			}
		}
		item.format = formats.empty() ? std::string() : formats[0];
		item.source = "discogs:" + std::to_string(id);
		item.sourceUrl = "https://www.discogs.com/release/" + std::to_string(id);
		item.coverUrl = Str(result, "cover_image");
		if (item.coverUrl.find("spacer.gif") != std::string::npos)
			item.coverUrl.clear();
		candidate.summary = JoinNonEmpty({ JoinNonEmpty(formats, ", "),
			item.country, item.released, item.label, item.catalogNumber,
			"Discogs" }, " \u00b7 ");
		candidate.score = (code.empty() ? 75 : 90) - (int)found.size();
		std::string key = item.title + "|" + item.creator + "|" + candidate.summary;
		if (!seen.insert(key).second)
			continue;
		found.push_back(candidate);
		if (found.size() >= 12)
			break;
	}
}


void
ItemFromDiscogsRelease(const json& release, MediaItem& item)
{
	auto credit = [](const json& artists) {
		std::string text;
		if (!artists.is_array())
			return text;
		for (const json& artist : artists) {
			std::string name = DiscogsName(Str(artist, "anv").empty()
				? Str(artist, "name") : Str(artist, "anv"));
			text += name;
			std::string join = Trim(Str(artist, "join"));
			if (join == ",")
				text += ", ";
			else if (!join.empty())
				text += " " + join + " ";
		}
		return Trim(text);
	};
	int64_t id = Int(release, "id");
	item.title = Str(release, "title");
	item.creator = credit(Member(release, "artists"));
	std::string released = Str(release, "released");
	// "1982-00-00": a year only.
	while (released.size() >= 3 && released.compare(released.size() - 3, 3, "-00") == 0)
		released.erase(released.size() - 3);
	item.released = NormalizeDate(released);
	if (item.released.empty() && Int(release, "year") > 0)
		item.released = std::to_string(Int(release, "year"));
	item.country = Str(release, "country");
	item.source = "discogs:" + std::to_string(id);
	item.sourceUrl = Str(release, "uri");
	if (item.sourceUrl.empty())
		item.sourceUrl = "https://www.discogs.com/release/" + std::to_string(id);

	const json& labels = Member(release, "labels");
	if (labels.is_array() && !labels.empty()) {
		item.label = DiscogsName(Str(labels[0], "name"));
		item.catalogNumber = Str(labels[0], "catno");
		if (ToLower(item.catalogNumber) == "none")
			item.catalogNumber.clear();
	}
	const json& identifiers = Member(release, "identifiers");
	if (identifiers.is_array()) {
		for (const json& identifier : identifiers) {
			if (Str(identifier, "type") != "Barcode")
				continue;
			// Several forms are given, some without the check digit:
			// the longest.
			std::string digits = DigitsOnly(Str(identifier, "value"));
			if (digits.size() >= 8 && digits.size() <= 13
				&& digits.size() > item.barcode.size())
				item.barcode = digits;
		}
	}

	// Formats: "Vinyl" with ["LP", "Album", "Reissue"] and a text ("Red").
	static const std::set<std::string> kPlain = { "LP", "Album", "Stereo",
		"Mono", "33 \u2153 RPM", "45 RPM", "78 RPM", "Single", "EP", "Mini-Album",
		"Compilation", "12\"", "10\"", "7\"", "Full Length" };
	const json& formats = Member(release, "formats");
	std::vector<std::string> describe, edition;
	std::string mediumFormat;
	int quantity = 1;
	if (formats.is_array()) {
		for (const json& format : formats) {
			std::string name = Str(format, "name");
			int count = atoi(Str(format, "qty").c_str());
			std::string size;
			const json& descriptions = Member(format, "descriptions");
			if (descriptions.is_array()) {
				for (const json& d : descriptions) {
					if (!d.is_string())
						continue;
					std::string text = d.get<std::string>();
					if (text == "12\"" || text == "10\"" || text == "7\"")
						size = text;
					else if (!kPlain.count(text))
						edition.push_back(text);
				}
			}
			std::string colour = Str(format, "text");
			if (!colour.empty())
				edition.push_back(colour);
			std::string shown = size.empty() ? name : size + " " + name;
			describe.push_back(count > 1 ? std::to_string(count) + "\u00d7" + shown
				: shown);
			MediaType ignored;
			if (mediumFormat.empty() && MediaTypeFromFormat(name, ignored)) {
				mediumFormat = shown;
				quantity = std::max(1, count);
			}
		}
	}
	bool known = false;
	item.type = DiscogsType(formats, known);
	item.format = JoinNonEmpty(describe, " + ");
	item.edition = JoinNonEmpty(edition, ", ");
	if (mediumFormat.empty())
		mediumFormat = item.format;

	// Tracks. "1-3" is disc 1, track 3; records number sides A, B (disc 1),
	// C, D (disc 2)...
	item.media.clear();
	std::map<int, Medium> media;
	auto add = [&](const json& t) {
		Track track;
		track.position = Str(t, "position");
		track.title = Str(t, "title");
		track.lengthMs = ParseDuration(Str(t, "duration"));
		std::string artist = credit(Member(t, "artists"));
		if (!artist.empty() && artist != item.creator)
			track.artist = artist;
		int disc = 1;
		size_t dash = track.position.find('-');
		if (dash != std::string::npos && dash > 0) {
			std::string head = DigitsOnly(track.position.substr(0, dash));
			if (head.empty()) {
				// "CD1-3"
				size_t start = track.position.find_first_of("0123456789");
				if (start != std::string::npos && start < dash)
					head = track.position.substr(start, dash - start);
			}
			if (!head.empty())
				disc = std::max(1, atoi(head.c_str()));
		} else if (quantity > 1 && !track.position.empty()
			&& isalpha((unsigned char)track.position[0])) {
			disc = (toupper((unsigned char)track.position[0]) - 'A') / 2 + 1;
		}
		Medium& medium = media[disc];
		medium.number = disc;
		medium.format = mediumFormat;
		medium.tracks.push_back(track);
	};
	const json& tracklist = Member(release, "tracklist");
	if (tracklist.is_array()) {
		for (const json& t : tracklist) {
			std::string kind = Str(t, "type_");
			if (kind == "track")
				add(t);
			else if (kind == "index") {
				const json& subtracks = Member(t, "sub_tracks");
				if (subtracks.is_array()) {
					for (const json& sub : subtracks)
						add(sub);
				}
			}
		}
	}
	for (auto& entry : media)
		item.media.push_back(entry.second);

	item.genres.clear();
	for (const char* key : { "styles", "genres" }) {
		const json& list = Member(release, key);
		if (!list.is_array())
			continue;
		for (const json& genre : list) {
			if (genre.is_string() && item.genres.size() < 5)
				item.genres.push_back(genre.get<std::string>());
		}
	}

	const json& images = Member(release, "images");
	item.coverUrl.clear();
	if (images.is_array()) {
		for (const json& image : images) {
			if (Str(image, "type") == "primary") {
				item.coverUrl = Str(image, "uri");
				break;
			}
		}
		if (item.coverUrl.empty() && !images.empty())
			item.coverUrl = Str(images[0], "uri");
	}
}


void
CandidateFromEdition(const json& edition, const std::string& isbn,
	Candidate& candidate)
{
	MediaItem& item = candidate.item;
	item.type = MediaType::Book;
	item.title = Str(edition, "title");
	std::string subtitle = Str(edition, "subtitle");
	if (!subtitle.empty())
		item.title += ": " + subtitle;
	item.barcode = isbn;
	item.released = NormalizeDate(Str(edition, "publish_date"));
	const json& publishers = Member(edition, "publishers");
	if (publishers.is_array() && !publishers.empty() && publishers[0].is_string())
		item.label = publishers[0].get<std::string>();
	item.format = Str(edition, "physical_format");
	if (!item.format.empty())
		item.format[0] = (char)toupper((unsigned char)item.format[0]);
	item.pages = (int)Int(edition, "number_of_pages");
	item.edition = Str(edition, "edition_name");
	const json& languages = Member(edition, "languages");
	if (languages.is_array() && !languages.empty()) {
		std::string key = Str(languages[0], "key");
		size_t slash = key.rfind('/');
		item.language = LanguageName(slash == std::string::npos ? key
			: key.substr(slash + 1));
	}
	std::string key = Str(edition, "key");
	item.source = "openlibrary:" + key;
	item.sourceUrl = "https://openlibrary.org" + key;
	item.description = OpenLibraryText(Member(edition, "description"));
	std::string by = Str(edition, "by_statement");
	if (!by.empty())
		item.creator = Trim(by);
	candidate.summary = JoinNonEmpty({ item.format.empty() ? "Book" : item.format,
		item.label, item.released.substr(0, 4),
		item.pages > 0 ? std::to_string(item.pages) + " pages" : "" }, " \u00b7 ");
	candidate.score = 100;
}


// #pragma mark - Catalog


Catalog::Catalog(Http& http, const Endpoints& endpoints)
	:
	fHttp(http),
	fEndpoints(endpoints),
	fLanguage("en"),
	fCancelled(nullptr)
{
}


HttpResponse
Catalog::_Get(const std::string& url, bool musicBrainz)
{
	HttpRequest request;
	request.url = url;
	request.followRedirects = true;
	request.timeout = 30;
	request.headers.push_back({ "Accept", "application/json" });
	bool discogs = !fEndpoints.discogs.empty()
		&& url.compare(0, fEndpoints.discogs.size(), fEndpoints.discogs) == 0;
	if (discogs && !fDiscogsToken.empty())
		request.headers.push_back({ "Authorization",
			"Discogs token=" + fDiscogsToken });
	HttpResponse response;
	// MusicBrainz is often busy for a few seconds at a time: up to six
	// tries over about half a minute.
	const int attempts = musicBrainz ? 6 : 3;
	for (int attempt = 0; attempt < attempts; attempt++) {
		if (fCancelled != nullptr && *fCancelled) {
			response = HttpResponse();
			response.error = "cancelled";
			return response;
		}
		if (musicBrainz) {
			std::lock_guard<std::mutex> lock(sMusicBrainzLock);
			auto next = sLastMusicBrainz + std::chrono::milliseconds(1100);
			auto now = std::chrono::steady_clock::now();
			if (now < next)
				std::this_thread::sleep_for(next - now);
			sLastMusicBrainz = std::chrono::steady_clock::now();
		} else if (discogs) {
			std::lock_guard<std::mutex> lock(sDiscogsLock);
			auto next = sLastDiscogs + std::chrono::milliseconds(1000);
			auto now = std::chrono::steady_clock::now();
			if (now < next)
				std::this_thread::sleep_for(next - now);
			sLastDiscogs = std::chrono::steady_clock::now();
		}
		fRequests.push_back("GET " + url);
		response = fHttp.Perform(request, fCancelled);
		// MusicBrainz says 503 when we (or everyone) ask too often.
		if ((response.status == 503 || response.status == 429)
			&& attempt + 1 < attempts) {
			// Sleep in small steps so a cancel is not kept waiting.
			int waitMs = std::min(10000, 1500 * (attempt + 1));
			for (int slept = 0; slept < waitMs; slept += 250) {
				if (fCancelled != nullptr && *fCancelled)
					break;
				std::this_thread::sleep_for(std::chrono::milliseconds(250));
			}
			continue;
		}
		break;
	}
	return response;
}


bool
Catalog::_GetJson(const std::string& url, json& value, std::string& error,
	bool musicBrainz)
{
	HttpResponse response = _Get(url, musicBrainz);
	if (response.status == 0) {
		error = response.error.empty() ? "no connection" : response.error;
		return false;
	}
	if (response.status == 404) {
		value = json();
		return true;
	}
	if (response.status == 401
		&& url.compare(0, fEndpoints.discogs.size(), fEndpoints.discogs) == 0) {
		error = "Discogs did not accept the access token";
		return false;
	}
	if (response.status == 503 || response.status == 429) {
		error = musicBrainz ? "MusicBrainz is busy just now: try again in a minute"
			: "the catalogue is busy just now: try again in a minute";
		return false;
	}
	if (!response.Ok()) {
		error = "the server answered " + std::to_string(response.status);
		return false;
	}
	value = json::parse(response.body, nullptr, false);
	if (value.is_discarded()) {
		error = "the server's answer could not be read";
		return false;
	}
	return true;
}


bool
Catalog::FindByBarcode(const std::string& code, std::vector<Candidate>& found,
	std::string& error)
{
	found.clear();
	bool isbn = code.size() == 13
		&& (code.compare(0, 3, "978") == 0 || code.compare(0, 3, "979") == 0);
	if (isbn) {
		if (!_FindBook(code, found, error))
			return false;
		if (!found.empty())
			return true;
		// Audiobooks and the odd CD carry ISBNs too.
	}
	return _FindMusic(code, found, error);
}


bool
Catalog::_FindMusic(const std::string& code, std::vector<Candidate>& found,
	std::string& error)
{
	// Barcodes are entered as printed: UPC-A with 12 digits, EAN with 13.
	std::string query = "barcode:" + code;
	if (code.size() == 13 && code[0] == '0')
		query += " OR barcode:" + code.substr(1);
	else if (code.size() == 12)
		query += " OR barcode:0" + code;
	json document;
	if (!_GetJson(fEndpoints.musicBrainz + "/release/?fmt=json&limit=25&query="
			+ UrlEncode(query), document, error, true)) {
		// MusicBrainz busy or down: Discogs may still know it.
		std::string ignored;
		if (HasDiscogs() && _FindDiscogs("barcode=" + UrlEncode(code), code, -1,
				found, ignored) && !found.empty()) {
			error.clear();
			return true;
		}
		return false;
	}
	CandidatesFromReleaseSearch(document, code, found);
	if (!found.empty())
		return true;

	// Discogs lists many more pressings, tapes above all.
	if (HasDiscogs()) {
		std::string ignored;
		_FindDiscogs("barcode=" + UrlEncode(code), code, -1, found, ignored);
		if (!found.empty())
			return true;
	}
	if (code.size() != 12 && code.size() != 13)
		return true;

	// Not listed: often another edition of the same album is, with a code
	// that differs only in its last two digits (labels number formats so:
	// Columbia's LP, CD and tape of one album end 1x, 2x and 4x).
	std::string ean = code.size() == 12 ? "0" + code : code;
	std::string stem = ean.substr(0, 11);
	std::string prefix = "barcode:" + stem + "*";
	if (stem[0] == '0')
		prefix += " OR barcode:" + stem.substr(1) + "*";
	json siblings;
	std::string ignored;
	if (!_GetJson(fEndpoints.musicBrainz + "/release/?fmt=json&limit=25&query="
			+ UrlEncode(prefix), siblings, ignored, true))
		return true;
	std::vector<Candidate> releases;
	CandidatesFromReleaseSearch(siblings, std::string(), releases, true);
	// Only when they are all one album: a stem can be shared by others.
	std::set<std::string> albums;
	for (const Candidate& release : releases)
		albums.insert(release.item.title + "|" + release.item.creator);
	if (albums.size() != 1)
		return true;
	// The kind of this edition is not known: the commonest physical one
	// of the album stands, and can be changed in My notes.
	MediaType kind = MediaType::CD;
	for (const Candidate& release : releases) {
		MediaType type;
		bool known = false;
		for (const Medium& medium : release.item.media) {
			if (MediaTypeFromFormat(medium.format, type)) {
				known = true;
				break;
			}
		}
		if (known) {
			kind = type;
			break;
		}
	}
	AlbumsAsOtherEdition(releases, kind, code, found);
	return true;
}


bool
Catalog::_FindBook(const std::string& isbn, std::vector<Candidate>& found,
	std::string& error)
{
	json edition;
	if (!_GetJson(fEndpoints.openLibrary + "/isbn/" + isbn + ".json", edition,
			error))
		return false;
	if (!edition.is_object() || Str(edition, "title").empty())
		return true;
	Candidate candidate;
	CandidateFromEdition(edition, isbn, candidate);
	found.push_back(candidate);
	return true;
}


// Lower case letters and digits only: titles compared loosely.
static std::string
Folded(const std::string& text)
{
	std::string folded;
	for (unsigned char c : text) {
		if (isalnum(c))
			folded += (char)tolower(c);
	}
	return folded;
}


// Whether an item is the one asked for: each name contains the other,
// letters and digits only ("No Rain, No Rose" is "No Rain No Rose").
static bool
Matches(const MediaItem& item, const std::string& title,
	const std::string& creator)
{
	auto like = [](const std::string& a, const std::string& b) {
		std::string x = Folded(a), y = Folded(b);
		if (x.empty() || y.empty())
			return x.empty() == y.empty() || y.empty();
		// A word in common is not enough: the shorter at least half.
		if (std::min(x.size(), y.size()) * 2 < std::max(x.size(), y.size()))
			return false;
		return x.find(y) != std::string::npos || y.find(x) != std::string::npos;
	};
	return (title.empty() || like(item.title, title))
		&& (creator.empty() || like(item.creator, creator));
}


bool
Catalog::Search(const std::string& title, const std::string& creator, int type,
	std::vector<Candidate>& found, std::string& error)
{
	found.clear();
	std::string cleanTitle = Trim(title), cleanCreator = Trim(creator);
	if (cleanTitle.empty() && cleanCreator.empty())
		return true;

	if (type == (int)MediaType::Book || type < 0) {
		std::string url = fEndpoints.openLibrary + "/search.json?limit=12"
			"&fields=key,title,subtitle,author_name,author_key,first_publish_year,"
			"isbn,cover_i,edition_key,publisher,number_of_pages_median";
		// The general query ranks well-known books first; a title query
		// misses those catalogued under another title ("1984").
		url += "&q=" + UrlEncode(Trim(cleanTitle + " " + cleanCreator));
		json document;
		if (!_GetJson(url, document, error))
			return false;
		const json& docs = Member(document, "docs");
		if (docs.is_array()) {
			for (const json& doc : docs) {
				Candidate candidate;
				MediaItem& item = candidate.item;
				item.type = MediaType::Book;
				item.title = Str(doc, "title");
				std::string subtitle = Str(doc, "subtitle");
				if (!subtitle.empty())
					item.title += ": " + subtitle;
				const json& authors = Member(doc, "author_name");
				if (authors.is_array()) {
					std::vector<std::string> names;
					for (const json& name : authors) {
						if (name.is_string() && names.size() < 3)
							names.push_back(name.get<std::string>());
					}
					item.creator = JoinNonEmpty(names, ", ");
				}
				int64_t year = Int(doc, "first_publish_year");
				if (year > 0)
					item.firstReleased = std::to_string(year);
				std::string key = Str(doc, "key");
				item.source = "openlibrary:" + key;
				item.sourceUrl = "https://openlibrary.org" + key;
				int64_t cover = Int(doc, "cover_i");
				if (cover > 0)
					item.coverUrl = fEndpoints.openLibraryCovers + "/b/id/"
						+ std::to_string(cover) + "-L.jpg";
				item.pages = (int)Int(doc, "number_of_pages_median");
				const json& publishers = Member(doc, "publisher");
				if (publishers.is_array() && !publishers.empty()
					&& publishers[0].is_string())
					item.label = publishers[0].get<std::string>();
				candidate.summary = JoinNonEmpty({ "Book",
					year > 0 ? std::to_string(year) : "", item.label }, " \u00b7 ");
				// Open Library ranks omnibus volumes high: prefer the book
				// with the title asked for, then books not bound with others.
				candidate.score = 70 - (int)found.size();
				std::string wanted = Folded(cleanTitle), got = Folded(Str(doc, "title"));
				if (!wanted.empty() && got == wanted)
					candidate.score += 10;
				const std::string plain = Str(doc, "title");
				if (plain.find(" / ") != std::string::npos
					|| plain.find(" & ") != std::string::npos
					|| plain.find("; ") != std::string::npos
					|| plain.find("collection") != std::string::npos)
					candidate.score -= 15;
				found.push_back(candidate);
			}
		}
		if (type == (int)MediaType::Book)
			return true;
	}

	std::string query;
	if (!cleanTitle.empty())
		query = "release:(" + LuceneEscape(cleanTitle) + ")";
	if (!cleanCreator.empty()) {
		if (!query.empty())
			query += " AND ";
		query += "artist:(" + LuceneEscape(cleanCreator) + ")";
	}
	// MusicBrainz matches format names whole.
	static const char* kFormatQuery[] = {
		"format:(\"12\\\" Vinyl\" OR \"10\\\" Vinyl\" OR \"7\\\" Vinyl\" OR \"Vinyl\")",
		"format:(\"CD\" OR \"Enhanced CD\" OR \"HDCD\" OR \"SHM-CD\" OR \"Blu-spec CD\""
			" OR \"Copy Control CD\" OR \"Hybrid SACD\" OR \"SACD\" OR \"CD-R\")",
		"format:(\"Cassette\" OR \"Microcassette\")",
		"format:(\"MiniDisc\")"
	};
	if (type >= 0 && type < (int)MediaType::Book)
		query += std::string(" AND ") + kFormatQuery[type];
	json document;
	if (!_GetJson(fEndpoints.musicBrainz + "/release/?fmt=json&limit=25&query="
			+ UrlEncode(query), document, error, true))
		return false;
	std::vector<Candidate> music;
	CandidatesFromReleaseSearch(document, std::string(), music);
	std::vector<Candidate> weak;
	bool good = false;
	for (Candidate& candidate : music) {
		candidate.item.barcode.clear();
		if (type >= 0 && (int)candidate.item.type != type)
			continue;
		// Word matches ("No" and "Rose") come back too, and MusicBrainz
		// scores the best of them 100: compare the names themselves.
		if (!Matches(candidate.item, cleanTitle, cleanCreator)) {
			candidate.score = std::min(candidate.score, 30);
			weak.push_back(candidate);
			continue;
		}
		good = true;
		found.push_back(candidate);
	}
	if (!good && HasDiscogs() && type != (int)MediaType::Book) {
		// That very edition, on Discogs.
		static const char* kDiscogsFormat[] = { "Vinyl", "CD", "Cassette",
			"Minidisc" };
		std::string query;
		if (!cleanTitle.empty())
			query = "release_title=" + UrlEncode(cleanTitle);
		if (!cleanCreator.empty())
			query += std::string(query.empty() ? "" : "&") + "artist="
				+ UrlEncode(cleanCreator);
		if (type >= 0 && type < (int)MediaType::Book)
			query += std::string("&format=") + kDiscogsFormat[type];
		std::vector<Candidate> pressings;
		std::string ignored;
		_FindDiscogs(query, std::string(), type, pressings, ignored);
		for (Candidate& candidate : pressings) {
			if (Matches(candidate.item, cleanTitle, cleanCreator)) {
				good = true;
				found.push_back(candidate);
			}
		}
	}
	if (!good && type >= 0 && type < (int)MediaType::Book
		&& (!cleanTitle.empty())) {
		// No edition of that kind is listed (many records and tapes are
		// not): the album from any edition, as the user's kind.
		std::string plain;
		if (!cleanTitle.empty())
			plain = "release:(" + LuceneEscape(cleanTitle) + ")";
		if (!cleanCreator.empty())
			plain += " AND artist:(" + LuceneEscape(cleanCreator) + ")";
		json any;
		std::string ignored;
		if (_GetJson(fEndpoints.musicBrainz + "/release/?fmt=json&limit=25&query="
				+ UrlEncode(plain), any, ignored, true)) {
			std::vector<Candidate> releases;
			CandidatesFromReleaseSearch(any, std::string(), releases, true);
			// Only good matches: not every album with a word in common.
			releases.erase(std::remove_if(releases.begin(), releases.end(),
				[&](const Candidate& c) {
					return !Matches(c.item, cleanTitle, cleanCreator);
				}), releases.end());
			AlbumsAsOtherEdition(releases, (MediaType)type, std::string(), found);
		}
	}
	found.insert(found.end(), weak.begin(), weak.end());
	// Equally good matches: the plain, original edition first (one disc,
	// the earliest date), not a box set or a later reissue.
	std::stable_sort(found.begin(), found.end(),
		[](const Candidate& a, const Candidate& b) {
			if (a.score != b.score)
				return a.score > b.score;
			if (a.item.type == MediaType::Book || b.item.type == MediaType::Book)
				return false;
			size_t mediaA = std::max<size_t>(1, a.item.media.size());
			size_t mediaB = std::max<size_t>(1, b.item.media.size());
			if (mediaA != mediaB)
				return mediaA < mediaB;
			if (a.item.released.empty() != b.item.released.empty())
				return !a.item.released.empty();
			return a.item.released < b.item.released;
		});
	return true;
}


bool
Catalog::Complete(MediaItem& item, std::string& error)
{
	if (item.source.compare(0, 12, "musicbrainz:") == 0)
		return _CompleteRelease(item, error);
	if (item.source.compare(0, 12, "openlibrary:") == 0)
		return _CompleteBook(item, error);
	if (item.source.compare(0, 8, "discogs:") == 0)
		return _CompleteDiscogs(item, error);
	return true;
}


bool
Catalog::_FindDiscogs(const std::string& query, const std::string& code,
	int type, std::vector<Candidate>& found, std::string& error)
{
	json document;
	if (!_GetJson(fEndpoints.discogs + "/database/search?type=release&per_page=25&"
			+ query, document, error))
		return false;
	CandidatesFromDiscogsSearch(document, code, type, found);
	return true;
}


bool
Catalog::_CompleteDiscogs(MediaItem& item, std::string& error)
{
	std::string id = item.source.substr(8);
	json release;
	if (!_GetJson(fEndpoints.discogs + "/releases/" + UrlEncode(id), release,
			error))
		return false;
	if (!release.is_object() || Int(release, "id") <= 0) {
		error = "Discogs no longer has this release";
		return false;
	}
	MediaItem own = item;
	item.barcode.clear();
	ItemFromDiscogsRelease(release, item);
	// The code scanned is the one on the user's copy.
	if (!own.barcode.empty())
		item.barcode = own.barcode;
	bool known = false;
	DiscogsType(Member(release, "formats"), known);
	if (!known)
		item.type = own.type;
	if (item.barcode.empty())
		item.barcode = own.barcode;
	if (item.coverUrl.empty())
		item.coverUrl = own.coverUrl;

	// Lengths, the first release and the stories, from MusicBrainz's
	// album; else what Discogs says of the artists.
	item.creators.clear();
	if (!_FillFromMusicBrainz(item)) {
		const json& artists = Member(release, "artists");
		if (artists.is_array()) {
			for (const json& artist : artists) {
				if (item.creators.size() >= 3
					|| (fCancelled != nullptr && *fCancelled))
					break;
				_AddDiscogsArtist(item, artist);
			}
		}
	}
	return true;
}


bool
Catalog::_FillFromMusicBrainz(MediaItem& item)
{
	if (item.title.empty() || item.creator.empty())
		return false;
	std::string query = "release:(" + LuceneEscape(item.title) + ") AND artist:("
		+ LuceneEscape(item.creator) + ")";
	json document;
	std::string ignored;
	if (!_GetJson(fEndpoints.musicBrainz + "/release/?fmt=json&limit=25&query="
			+ UrlEncode(query), document, ignored, true))
		return false;
	std::vector<Candidate> releases;
	CandidatesFromReleaseSearch(document, std::string(), releases, true);
	releases.erase(std::remove_if(releases.begin(), releases.end(),
		[&](const Candidate& c) {
			return !Matches(c.item, item.title, item.creator);
		}), releases.end());
	if (releases.empty())
		return false;
	// A physical edition's track list is the album's.
	std::stable_sort(releases.begin(), releases.end(),
		[](const Candidate& a, const Candidate& b) {
			auto physical = [](const Candidate& c) {
				MediaType type;
				for (const Medium& medium : c.item.media) {
					if (MediaTypeFromFormat(medium.format, type))
						return true;
				}
				return false;
			};
			return physical(a) && !physical(b);
		});
	std::string id = releases[0].item.source.substr(12);
	json release;
	if (!_GetJson(fEndpoints.musicBrainz + "/release/" + UrlEncode(id)
			+ "?fmt=json&inc=recordings+artist-credits+release-groups+genres",
			release, ignored, true) || !release.is_object())
		return false;
	MediaItem album;
	ItemFromRelease(release, album);

	// Lengths by title: the editions' track orders can differ.
	std::map<std::string, const Track*> byTitle;
	for (const Medium& medium : album.media) {
		for (const Track& track : medium.tracks)
			byTitle.emplace(Folded(track.title), &track);
	}
	for (Medium& medium : item.media) {
		for (Track& track : medium.tracks) {
			auto match = byTitle.find(Folded(track.title));
			if (match == byTitle.end())
				continue;
			if (track.lengthMs == 0)
				track.lengthMs = match->second->lengthMs;
			if (track.artist.empty())
				track.artist = match->second->artist;
		}
	}
	// No track list on Discogs: the album's.
	if (item.media.empty()) {
		for (Medium medium : album.media) {
			medium.format = item.format;
			item.media.push_back(medium);
		}
	}
	std::string first = album.firstReleased.empty() ? album.released
		: album.firstReleased;
	if (!first.empty() && first.substr(0, 4) != item.released.substr(0, 4))
		item.firstReleased = first;
	if (item.genres.empty())
		item.genres = album.genres;

	const json& group = Member(release, "release-group");
	if (item.coverUrl.empty() && !Str(group, "id").empty())
		item.coverUrl = fEndpoints.coverArt + "/release-group/" + Str(group, "id")
			+ "/front-1200";
	_AlbumSummary(Str(group, "id"), item);
	const json& credit = Member(release, "artist-credit");
	if (credit.is_array()) {
		for (const json& part : credit) {
			if (item.creators.size() >= 3 || (fCancelled != nullptr && *fCancelled))
				break;
			_AddArtist(item, part);
		}
	}
	return !item.creators.empty();
}


// What Wikipedia says about the album.
void
Catalog::_AlbumSummary(const std::string& groupId, MediaItem& item)
{
	if (!groupId.empty()) {
		json groupDetails;
		std::string ignored;
		if (_GetJson(fEndpoints.musicBrainz + "/release-group/"
				+ groupId + "?fmt=json&inc=url-rels", groupDetails,
				ignored, true)) {
			std::string wikidata, wikipedia;
			const json& relations = Member(groupDetails, "relations");
			if (relations.is_array()) {
				for (const json& relation : relations) {
					std::string url = Str(Member(relation, "url"), "resource");
					if (Str(relation, "type") == "wikidata")
						wikidata = url.substr(url.rfind('/') + 1);
					else if (Str(relation, "type") == "wikipedia")
						wikipedia = url;
				}
			}
			std::string summary, image, page;
			if ((!wikidata.empty() && _WikipediaFromWikidata(wikidata, summary,
					image, page))
				|| (!wikipedia.empty() && _WikipediaSummary(
					UrlDecode(wikipedia.substr(wikipedia.rfind('/') + 1)),
					summary, image, page))) {
				item.description = summary;
				if (item.sourceUrl.empty())
					item.sourceUrl = page;
			}
		}
	}
}


void
Catalog::_AddDiscogsArtist(MediaItem& item, const json& artist)
{
	Person person;
	person.name = DiscogsName(Str(artist, "name"));
	int64_t id = Int(artist, "id");
	// 194 is Discogs's "Various".
	if (person.name.empty() || id <= 0 || id == 194)
		return;
	person.id = "discogs:" + std::to_string(id);
	person.pageUrl = "https://www.discogs.com/artist/" + std::to_string(id);
	json details;
	std::string ignored;
	if (_GetJson(fEndpoints.discogs + "/artists/" + std::to_string(id), details,
			ignored) && details.is_object()) {
		person.summary = DiscogsText(Str(details, "profile"));
		if (!person.summary.empty())
			person.summarySource = "Discogs";
		const json& images = Member(details, "images");
		if (images.is_array() && !images.empty())
			person.imageUrl = Str(images[0], "uri");
	}
	item.creators.push_back(person);
}


bool
Catalog::_CompleteRelease(MediaItem& item, std::string& error)
{
	std::string id = item.source.substr(12);
	json release;
	if (!_GetJson(fEndpoints.musicBrainz + "/release/" + UrlEncode(id)
			+ "?fmt=json&inc=recordings+artist-credits+labels+release-groups"
			"+genres+media", release, error, true))
		return false;
	if (!release.is_object() || Str(release, "id").empty()) {
		error = "MusicBrainz no longer has this release";
		return false;
	}
	MediaType scannedType = item.type;
	std::string barcode = item.barcode;
	MediaItem own = item;
	ItemFromRelease(release, item);
	if (!own.basedOn.empty()) {
		// The album's details, the user's own edition.
		if (item.firstReleased.empty())
			item.firstReleased = item.released;
		item.released.clear();
		item.type = own.type;
		item.format = own.format;
		item.barcode = own.barcode;
		item.catalogNumber.clear();
		item.country.clear();
		item.basedOn = own.basedOn;
		for (Medium& medium : item.media)
			medium.format = own.format;
	}
	if (item.barcode.empty())
		item.barcode = barcode;
	// Keep the user's choice when the release does not say.
	bool known = false;
	for (const Medium& medium : item.media) {
		MediaType type;
		if (MediaTypeFromFormat(medium.format, type))
			known = true;
	}
	if (!known || !own.basedOn.empty())
		item.type = own.basedOn.empty() ? scannedType : own.type;

	// The cover: this release's front, else the release group's.
	const json& art = Member(release, "cover-art-archive");
	const json& group = Member(release, "release-group");
	auto front = art.is_object() ? art.find("front") : art.end();
	if (art.is_object() && front != art.end() && front->is_boolean()
		&& front->get<bool>())
		item.coverUrl = fEndpoints.coverArt + "/release/" + id + "/front-1200";
	else if (!Str(group, "id").empty())
		item.coverUrl = fEndpoints.coverArt + "/release-group/" + Str(group, "id")
			+ "/front-1200";

	_AlbumSummary(Str(group, "id"), item);

	// The artists (at most three: compilations credit many).
	item.creators.clear();
	const json& credit = Member(release, "artist-credit");
	if (credit.is_array()) {
		for (const json& part : credit) {
			if (item.creators.size() >= 3 || (fCancelled != nullptr && *fCancelled))
				break;
			_AddArtist(item, part);
		}
	}
	return true;
}


void
Catalog::_AddArtist(MediaItem& item, const json& credit)
{
	const json& artist = Member(credit, "artist");
	std::string id = Str(artist, "id");
	Person person;
	person.name = Str(artist, "name");
	person.kind = Str(artist, "type");
	if (id.empty() || person.name.empty())
		return;
	// "Various Artists" is a placeholder, not someone to read about.
	if (id == "89ad4ac3-39f7-470e-963a-56509c546377")
		return;
	person.id = "mb:" + id;
	json details;
	std::string error;
	if (_GetJson(fEndpoints.musicBrainz + "/artist/" + id
			+ "?fmt=json&inc=url-rels", details, error, true)
		&& details.is_object()) {
		const json& span = Member(details, "life-span");
		std::string begin = Str(span, "begin").substr(0, 4);
		std::string end = Str(span, "end").substr(0, 4);
		bool ended = Member(span, "ended").is_boolean()
			&& Member(span, "ended").get<bool>();
		if (!begin.empty())
			person.lifeSpan = begin + " \u2013 " + (end.empty()
				? (ended ? std::string("?") : std::string(
					person.kind == "Person" ? "" : "present")) : end);
		if (person.lifeSpan.size() > 4 && person.lifeSpan.back() == ' ')
			person.lifeSpan = "born " + begin;
		person.area = Str(Member(details, "area"), "name");
		std::string wikidata, wikipedia;
		const json& relations = Member(details, "relations");
		if (relations.is_array()) {
			for (const json& relation : relations) {
				std::string url = Str(Member(relation, "url"), "resource");
				std::string type = Str(relation, "type");
				if (type == "wikidata")
					wikidata = url.substr(url.rfind('/') + 1);
				else if (type == "wikipedia")
					wikipedia = url;
			}
		}
		std::string summary, image, page;
		if ((!wikidata.empty() && _WikipediaFromWikidata(wikidata, summary,
				image, page))
			|| (!wikipedia.empty() && _WikipediaSummary(
				UrlDecode(wikipedia.substr(wikipedia.rfind('/') + 1)), summary,
				image, page))) {
			person.summary = summary;
			person.summarySource = "Wikipedia";
			person.imageUrl = image;
			person.pageUrl = page;
		}
	}
	if (person.pageUrl.empty())
		person.pageUrl = "https://musicbrainz.org/artist/" + id;
	item.creators.push_back(person);
}


bool
Catalog::_CompleteBook(MediaItem& item, std::string& error)
{
	std::string key = item.source.substr(12);
	json edition, work;
	std::string workKey;
	if (key.compare(0, 7, "/books/") == 0) {
		if (!_GetJson(fEndpoints.openLibrary + key + ".json", edition, error))
			return false;
		if (edition.is_object() && !Str(edition, "title").empty()) {
			Candidate candidate;
			std::string isbn = item.barcode;
			std::string coverUrl = item.coverUrl;
			UserData user = item.user;
			CandidateFromEdition(edition, isbn, candidate);
			std::string id = item.id;
			int64_t added = item.added;
			std::string photo = item.photoFile;
			item = candidate.item;
			item.id = id;
			item.added = added;
			item.photoFile = photo;
			item.user = user;
			item.coverUrl = coverUrl;
		}
		const json& works = Member(edition, "works");
		if (works.is_array() && !works.empty())
			workKey = Str(works[0], "key");
	} else if (key.compare(0, 7, "/works/") == 0)
		workKey = key;

	if (!workKey.empty()) {
		std::string ignored;
		_GetJson(fEndpoints.openLibrary + workKey + ".json", work, ignored);
	}

	// Description and subjects from the work.
	if (item.description.empty())
		item.description = OpenLibraryText(Member(work, "description"));
	std::string first = NormalizeDate(Str(work, "first_publish_date"));
	if (first.empty() && !workKey.empty()) {
		// Works rarely carry the date; the search index has the year.
		json found;
		std::string ignored;
		if (_GetJson(fEndpoints.openLibrary + "/search.json?fields=key,"
				"first_publish_year&q=" + UrlEncode("key:" + workKey), found,
				ignored)) {
			const json& docs = Member(found, "docs");
			if (docs.is_array() && !docs.empty()) {
				int64_t year = Int(docs[0], "first_publish_year");
				if (year > 0)
					first = std::to_string(year);
			}
		}
	}
	if (!first.empty() && first.substr(0, 4) != item.released.substr(0, 4))
		item.firstReleased = first;
	item.genres.clear();
	const json& subjects = Member(work, "subjects");
	if (subjects.is_array()) {
		for (const json& subject : subjects) {
			if (item.genres.size() >= 6)
				break;
			if (!subject.is_string())
				continue;
			std::string name = subject.get<std::string>();
			// Open Library's subjects include shelving noise.
			if (name.find(':') != std::string::npos || name.size() > 32
				|| name.find("Accessible book") != std::string::npos
				|| name.find("Protected DAISY") != std::string::npos
				|| name.find("Lending library") != std::string::npos
				|| name.find("In library") != std::string::npos
				|| name.find("nyt:") != std::string::npos)
				continue;
			name[0] = (char)toupper((unsigned char)name[0]);
			item.genres.push_back(name);
		}
	}

	// Contents.
	item.media.clear();
	const json& contents = Member(edition, "table_of_contents");
	if (contents.is_array() && !contents.empty()) {
		Medium medium;
		medium.format = "Contents";
		for (const json& entry : contents) {
			Track track;
			track.title = Str(entry, "title");
			if (track.title.empty())
				track.title = Str(entry, "label");
			track.position = Str(entry, "pagenum");
			if (!track.title.empty())
				medium.tracks.push_back(track);
		}
		if (!medium.tracks.empty())
			item.media.push_back(medium);
	}

	// The cover: the edition's, the work's, or by ISBN.
	auto coverId = [](const json& value) -> int64_t {
		const json& covers = Member(value, "covers");
		if (covers.is_array()) {
			for (const json& cover : covers) {
				if (cover.is_number() && cover.get<int64_t>() > 0)
					return cover.get<int64_t>();
			}
		}
		return 0;
	};
	int64_t cover = coverId(edition);
	if (cover == 0)
		cover = coverId(work);
	if (cover > 0)
		item.coverUrl = fEndpoints.openLibraryCovers + "/b/id/"
			+ std::to_string(cover) + "-L.jpg";
	else if (item.coverUrl.empty() && !item.barcode.empty())
		item.coverUrl = fEndpoints.openLibraryCovers + "/b/isbn/" + item.barcode
			+ "-L.jpg?default=false";

	// Authors: the edition's, else the work's.
	std::vector<std::string> authorKeys;
	for (const json* source : { &Member(edition, "authors"), &Member(work, "authors") }) {
		if (!source->is_array())
			continue;
		for (const json& entry : *source) {
			std::string authorKey = Str(entry, "key");
			if (authorKey.empty())
				authorKey = Str(Member(entry, "author"), "key");
			if (!authorKey.empty()
				&& std::find(authorKeys.begin(), authorKeys.end(), authorKey)
					== authorKeys.end())
				authorKeys.push_back(authorKey);
		}
		if (!authorKeys.empty())
			break;
	}
	item.creators.clear();
	for (const std::string& authorKey : authorKeys) {
		if (item.creators.size() >= 3 || (fCancelled != nullptr && *fCancelled))
			break;
		_AddAuthor(item, authorKey);
	}
	if (!item.creators.empty()) {
		std::vector<std::string> names;
		for (const Person& person : item.creators)
			names.push_back(person.name);
		item.creator = JoinNonEmpty(names, ", ");
	}
	return true;
}


void
Catalog::_AddAuthor(MediaItem& item, const std::string& key)
{
	json author;
	std::string error;
	if (!_GetJson(fEndpoints.openLibrary + key + ".json", author, error)
		|| !author.is_object())
		return;
	Person person;
	person.name = Str(author, "name");
	if (person.name.empty())
		person.name = Str(author, "personal_name");
	if (person.name.empty())
		return;
	person.id = "ol:" + key;
	person.kind = "Author";
	std::string born = NormalizeDate(Str(author, "birth_date")).substr(0, 4);
	std::string died = NormalizeDate(Str(author, "death_date")).substr(0, 4);
	if (!born.empty())
		person.lifeSpan = died.empty() ? "born " + born
			: born + " \u2013 " + died;
	person.summary = OpenLibraryText(Member(author, "bio"));
	if (!person.summary.empty())
		person.summarySource = "Open Library";
	person.pageUrl = "https://openlibrary.org" + key;
	const json& photos = Member(author, "photos");
	if (photos.is_array()) {
		for (const json& photo : photos) {
			if (photo.is_number() && photo.get<int64_t>() > 0) {
				person.imageUrl = fEndpoints.openLibraryCovers + "/a/id/"
					+ std::to_string(photo.get<int64_t>()) + "-L.jpg";
				break;
			}
		}
	}
	// Wikipedia's summary reads better and has a picture more often.
	std::string wikidata = Str(Member(author, "remote_ids"), "wikidata");
	std::string summary, image, page;
	if (!wikidata.empty() && _WikipediaFromWikidata(wikidata, summary, image,
			page)) {
		person.summary = summary;
		person.summarySource = "Wikipedia";
		person.pageUrl = page;
		if (!image.empty())
			person.imageUrl = image;
	}
	item.creators.push_back(person);
}


bool
Catalog::_WikipediaFromWikidata(const std::string& qid, std::string& summary,
	std::string& image, std::string& page)
{
	if (qid.empty() || qid[0] != 'Q')
		return false;
	std::string site = fLanguage + "wiki";
	json document;
	std::string error;
	if (!_GetJson(fEndpoints.wikidata + "?action=wbgetentities&format=json"
			"&props=sitelinks&ids=" + UrlEncode(qid) + "&sitefilter=" + site
			+ (fLanguage != "en" ? "|enwiki" : ""), document, error))
		return false;
	const json& links = Member(Member(Member(document, "entities"), qid.c_str()),
		"sitelinks");
	std::string title = Str(Member(links, site.c_str()), "title");
	std::string language = fLanguage;
	if (title.empty()) {
		title = Str(Member(links, "enwiki"), "title");
		language = "en";
	}
	if (title.empty())
		return false;
	std::string saved = fLanguage;
	fLanguage = language;
	bool ok = _WikipediaSummary(title, summary, image, page);
	fLanguage = saved;
	return ok;
}


bool
Catalog::_WikipediaSummary(const std::string& title, std::string& summary,
	std::string& image, std::string& page)
{
	std::string path = title;
	std::replace(path.begin(), path.end(), ' ', '_');
	std::string base = Replace(fEndpoints.wikipedia, "%s", fLanguage);
	json document;
	std::string error;
	if (!_GetJson(base + "/page/summary/" + UrlEncode(path), document, error)
		|| !document.is_object())
		return false;
	if (Str(document, "type") == "disambiguation")
		return false;
	summary = Str(document, "extract");
	if (summary.empty())
		return false;
	image = Str(Member(document, "originalimage"), "source");
	const json& thumbnail = Member(document, "thumbnail");
	// The original can be huge; a thumbnail of 300+ pixels is plenty.
	if (!Str(thumbnail, "source").empty()
		&& (image.empty() || Int(Member(document, "originalimage"), "width") > 1200))
		image = Str(thumbnail, "source");
	page = Str(Member(Member(document, "content_urls"), "desktop"), "page");
	return true;
}


bool
Catalog::Download(const std::string& url, const std::string& path,
	std::string& error)
{
	if (url.empty())
		return false;
	HttpRequest request;
	request.url = url;
	request.followRedirects = true;
	request.timeout = 60;
	request.headers.push_back({ "Accept", "image/*" });
	fRequests.push_back("GET " + url);
	HttpResponse response = fHttp.Perform(request, fCancelled);
	if (response.status == 0) {
		error = response.error.empty() ? "no connection" : response.error;
		return false;
	}
	if (!response.Ok() || response.body.size() < 64) {
		error = "no picture (" + std::to_string(response.status) + ")";
		return false;
	}
	std::string type = response.Header("content-type");
	if (!type.empty() && type.compare(0, 6, "image/") != 0
		&& type.find("octet-stream") == std::string::npos) {
		error = "not a picture: " + type;
		return false;
	}
	size_t slash = path.rfind('/');
	if (slash != std::string::npos)
		MakeDirectories(path.substr(0, slash));
	return WriteFileAtomically(path, response.body, &error);
}

}	// namespace aircase
