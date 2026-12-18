/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// Reading Discogs's answers.

#include "Test.h"

#include "core/Lookup.h"

using namespace aircase;


TEST(DiscogsNamesAndText)
{
	CHECK(DiscogsName("Nirvana (2)") == "Nirvana");
	CHECK(DiscogsName("Prince*") == "Prince");
	CHECK(DiscogsName("Sunn O)))") == "Sunn O)))");
	CHECK(DiscogsName("Boards (Of Canada)") == "Boards (Of Canada)");
	CHECK(DiscogsText("Played with [a=Neil Young (2)] on [l=Reprise].")
		== "Played with Neil Young on Reprise.");
	CHECK(DiscogsText("[b]Bold[/b] text") == "Bold text");
	CHECK(ParseDuration("3:47") == 227000);
	CHECK(ParseDuration("1:02:03") == 3723000);
	CHECK(ParseDuration("") == 0);
	CHECK(ParseDuration("about 3 minutes") == 0);
}


TEST(DiscogsSearchKeepsTheScannedCode)
{
	json document = json::parse(R"J({"results": [
		{"id": 1, "title": "Bruce Springsteen - Nebraska",
		 "format": ["Cassette", "Album"], "year": "1982", "country": "US",
		 "label": ["Columbia"], "catno": "QCT 38358",
		 "barcode": ["0 7464-38358-4", "074643835848"]},
		{"id": 2, "title": "Someone (3) - Other", "format": ["Cassette"],
		 "barcode": ["074643835855"]},
		{"id": 3, "title": "A - DVD", "format": ["DVD"],
		 "barcode": ["074643835848"]}
	]})J");
	std::vector<Candidate> found;
	CandidatesFromDiscogsSearch(document, "074643835848", -1, found);
	CHECK(found.size() == 1);
	if (found.size() == 1) {
		CHECK(found[0].item.title == "Nebraska");
		CHECK(found[0].item.creator == "Bruce Springsteen");
		CHECK(found[0].item.type == MediaType::Tape);
		CHECK(found[0].item.source == "discogs:1");
		CHECK(found[0].item.barcode == "074643835848");
	}
	found.clear();
	CandidatesFromDiscogsSearch(document, "", (int)MediaType::Vinyl, found);
	CHECK(found.empty());
}


TEST(DiscogsReleaseBecomesAnItem)
{
	json release = json::parse(R"J({"id": 9, "title": "Double",
		"artists": [{"name": "Band (2)", "join": "&", "id": 5},
			{"name": "Friend", "join": "", "id": 6}],
		"released": "1979-00-00", "country": "UK",
		"labels": [{"name": "Label (4)", "catno": "LP 1"}],
		"identifiers": [{"type": "Barcode", "value": "5 012345 67890"},
			{"type": "Barcode", "value": "5012345678900"}],
		"formats": [{"name": "Vinyl", "qty": "2",
			"descriptions": ["LP", "Album", "12\"", "Reissue"], "text": "Red"}],
		"tracklist": [
			{"position": "", "type_": "heading", "title": "Part one"},
			{"position": "A1", "type_": "track", "title": "One", "duration": "3:00"},
			{"position": "B1", "type_": "track", "title": "Two", "duration": "",
			 "artists": [{"name": "Guest", "join": ""}]},
			{"position": "C1", "type_": "track", "title": "Three", "duration": "4:00"},
			{"position": "D", "type_": "index", "title": "Suite", "sub_tracks": [
				{"position": "D1a", "type_": "track", "title": "Four"}]}],
		"genres": ["Rock"], "styles": ["Prog Rock"],
		"images": [{"type": "secondary", "uri": "b.jpg"},
			{"type": "primary", "uri": "a.jpg"}]})J");
	MediaItem item;
	ItemFromDiscogsRelease(release, item);
	CHECK(item.creator == "Band & Friend");
	CHECK(item.released == "1979");
	CHECK(item.label == "Label");
	CHECK(item.catalogNumber == "LP 1");
	CHECK(item.barcode == "5012345678900");
	CHECK(item.type == MediaType::Vinyl);
	CHECK(item.format == "2\u00d712\" Vinyl");
	CHECK(item.edition == "Reissue, Red");
	CHECK(item.coverUrl == "a.jpg");
	CHECK(item.media.size() == 2);
	if (item.media.size() == 2) {
		CHECK(item.media[0].tracks.size() == 2);
		CHECK(item.media[1].tracks.size() == 2);
		CHECK(item.media[0].tracks[0].lengthMs == 180000);
		CHECK(item.media[0].tracks[1].artist == "Guest");
	}
	CHECK(item.genres.size() == 2 && item.genres[0] == "Prog Rock");
}
