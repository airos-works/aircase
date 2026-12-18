/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// Finds what a scanned code or a typed title is, with free, open services
// that need no account:
//
//   music   MusicBrainz (releases by barcode, track lists, artists),
//           the Cover Art Archive (covers)
//   books   Open Library (editions by ISBN, works, authors, covers)
//   about   Wikidata + Wikipedia (summaries and pictures of artists,
//           authors and albums)
//
// and, with the user's personal access token, Discogs: it lists far more
// pressings of records and tapes than MusicBrainz, so it is asked when
// MusicBrainz has no such edition (its albums still give the track
// lengths and the artist's story).
//
// Every call blocks: the application runs them on a thread of its own.
// MusicBrainz allows one request a second per client; the catalog keeps to
// that and retries when the server says it is busy.
#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <vector>

#include "Http.h"
#include "Model.h"

namespace aircase {

// Where the services are. Tests and the test VM point everything at
// tools/fake-catalog.py with AIRCASE_API_BASE=http://host:port.
struct Endpoints {
	std::string musicBrainz = "https://musicbrainz.org/ws/2";
	std::string coverArt = "https://coverartarchive.org";
	std::string openLibrary = "https://openlibrary.org";
	std::string openLibraryCovers = "https://covers.openlibrary.org";
	std::string wikidata = "https://www.wikidata.org/w/api.php";
	// "%s" is the language ("en").
	std::string wikipedia = "https://%s.wikipedia.org/api/rest_v1";
	std::string discogs = "https://api.discogs.com";

	static Endpoints WithBase(const std::string& base);
	// The real services, or AIRCASE_API_BASE's.
	static Endpoints FromEnvironment();
};

// One possible match, before the details are fetched.
struct Candidate {
	MediaItem item;			// title, creator, type, date, format, source...
	std::string summary;	// "CD · GB · 1994 · EMI · CDEMD 1064"
	int score = 0;			// the service's own score, 0..100
};

class Catalog {
public:
	Catalog(Http& http, const Endpoints& endpoints = Endpoints());

	void SetLanguage(const std::string& language) { fLanguage = language; }
	void SetCancel(const std::atomic<bool>* cancelled) { fCancelled = cancelled; }
	// Discogs is asked only with a token (Discogs › Settings › Developers).
	void SetDiscogsToken(const std::string& token) { fDiscogsToken = token; }
	bool HasDiscogs() const { return !fDiscogsToken.empty(); }

	// Releases or editions with this barcode / ISBN, best first. Returns
	// false only when the services could not be asked (offline...); no
	// match is true with an empty list.
	bool FindByBarcode(const std::string& code, std::vector<Candidate>& found,
		std::string& error);

	// A typed search. `type` is a MediaType or -1 for any.
	bool Search(const std::string& title, const std::string& creator, int type,
		std::vector<Candidate>& found, std::string& error);

	// Fills in the rest of a candidate's item: track list, cover URL,
	// genres, artists or authors with their summaries and pictures.
	bool Complete(MediaItem& item, std::string& error);

	// Fetches a picture into `path`. Returns false when there is none.
	bool Download(const std::string& url, const std::string& path,
		std::string& error);

	// The log of requests (method + URL), for tests.
	const std::vector<std::string>& Requests() const { return fRequests; }

private:
	HttpResponse	_Get(const std::string& url, bool musicBrainz = false);
	bool			_GetJson(const std::string& url, json& value,
						std::string& error, bool musicBrainz = false);

	bool			_FindMusic(const std::string& code,
						std::vector<Candidate>& found, std::string& error);
	bool			_FindBook(const std::string& isbn,
						std::vector<Candidate>& found, std::string& error);
	bool			_CompleteRelease(MediaItem& item, std::string& error);
	bool			_FindDiscogs(const std::string& query,
						const std::string& code, int type,
						std::vector<Candidate>& found, std::string& error);
	bool			_CompleteDiscogs(MediaItem& item, std::string& error);
	// The same album on MusicBrainz, for what Discogs lacks: lengths,
	// the first release, the album's and artists' stories.
	bool			_FillFromMusicBrainz(MediaItem& item);
	void			_AlbumSummary(const std::string& groupId, MediaItem& item);
	void			_AddDiscogsArtist(MediaItem& item, const json& artist);
	bool			_CompleteBook(MediaItem& item, std::string& error);
	void			_AddArtist(MediaItem& item, const json& credit);
	void			_AddAuthor(MediaItem& item, const std::string& key);
	// A Wikipedia summary for a Wikidata item (Q...) or an article title.
	bool			_WikipediaFromWikidata(const std::string& qid,
						std::string& summary, std::string& image,
						std::string& page);
	bool			_WikipediaSummary(const std::string& title,
						std::string& summary, std::string& image,
						std::string& page);

	Http&			fHttp;
	Endpoints		fEndpoints;
	std::string		fLanguage;
	const std::atomic<bool>* fCancelled;
	std::string		fDiscogsToken;
	std::vector<std::string> fRequests;
};

// Parsers, exposed for tests.
// anyFormat: also releases airCase does not catalog (digital...), and with
// other barcodes (for AsOtherEdition()).
void CandidatesFromReleaseSearch(const json& document, const std::string& code,
	std::vector<Candidate>& found, bool anyFormat = false);
void ItemFromRelease(const json& release, MediaItem& item);
// The albums among `releases` (one candidate each, the fullest edition),
// remade as the user's own edition of `type` that the catalogue does not
// list: its details from the other edition, its own format and barcode.
void AlbumsAsOtherEdition(std::vector<Candidate>& releases, MediaType type,
	const std::string& barcode, std::vector<Candidate>& found);
// Discogs: search results (`code` keeps only that barcode's, `type` only
// that kind's, -1 any) and a release.
void CandidatesFromDiscogsSearch(const json& document, const std::string& code,
	int type, std::vector<Candidate>& found);
void ItemFromDiscogsRelease(const json& release, MediaItem& item);
// "Nirvana (2)" -> "Nirvana", "Prince*" -> "Prince"; "[a=Name]" markup.
std::string DiscogsName(const std::string& name);
std::string DiscogsText(const std::string& text);
// "3:47", "1:02:03" -> milliseconds; 0 when unknown.
int64_t ParseDuration(const std::string& text);
void CandidateFromEdition(const json& edition, const std::string& isbn,
	Candidate& candidate);
// "2×CD", "12\" Vinyl + CD"
std::string DescribeFormats(const std::vector<Medium>& media);
// Joins an artist credit: names with their join phrases.
std::string ArtistCreditName(const json& credit);
// Open Library's "bio"/"description": a string or {"value": ...}.
std::string OpenLibraryText(const json& value);

}	// namespace aircase
