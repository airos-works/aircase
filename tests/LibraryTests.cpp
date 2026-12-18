/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// Listened to / read: what is kept, and the shelves' order.

#include "Test.h"

#include "core/Library.h"
#include "core/Model.h"

using namespace aircase;

namespace {

MediaItem
Item(const char* title, MediaType type, std::vector<int64_t> played)
{
	MediaItem item;
	item.title = title;
	item.creator = "Someone";
	item.type = type;
	item.added = 1000;
	item.user.played = played;
	return item;
}


std::string
Titles(const std::vector<MediaItem>& items)
{
	std::string titles;
	for (const MediaItem& item : items)
		titles += (titles.empty() ? "" : ",") + item.title;
	return titles;
}

}	// namespace


TEST(PlayedDatesRoundTrip)
{
	MediaItem item = Item("A", MediaType::Vinyl, { 300, 100, 200 });
	MediaItem back;
	FromJson(ToJson(item), back);
	// Kept oldest first, whatever order the file had.
	CHECK(back.user.played == std::vector<int64_t>({ 100, 200, 300 }));
	CHECK(back.user.LastPlayed() == 300);
	MediaItem never;
	FromJson(ToJson(Item("B", MediaType::CD, {})), never);
	CHECK(never.user.played.empty());
	CHECK(never.user.LastPlayed() == 0);
}


TEST(PendingRoundTrip)
{
	MediaItem item = Item("Rumours", MediaType::Vinyl, {});
	item.pending = true;
	json value = ToJson(item);
	CHECK(value.value("pending", false));
	MediaItem back;
	FromJson(value, back);
	CHECK(back.pending);
	// Only pending items carry the field.
	item.pending = false;
	CHECK(!ToJson(item).contains("pending"));
	FromJson(ToJson(item), back);
	CHECK(!back.pending);
}


TEST(SortsByLastPlayed)
{
	Library library("/nonexistent-aircase-test");
	library.Add(Item("Old", MediaType::Vinyl, { 100 }));
	library.Add(Item("Never", MediaType::CD, {}));
	library.Add(Item("New", MediaType::Book, { 50, 500 }));
	library.Add(Item("Middle", MediaType::Tape, { 300 }));

	ViewOptions options;
	options.sort = SortKey::RecentlyPlayed;
	options.descending = true;
	CHECK(Titles(library.Query(options)) == "New,Middle,Old,Never");
	options.sort = SortKey::LeastPlayed;
	options.descending = false;
	CHECK(Titles(library.Query(options)) == "Never,Old,Middle,New");

	MediaItem never = Item("Never", MediaType::Book, {});
	CHECK(GroupLabel(never, SortKey::LeastPlayed, (int)MediaType::Book)
		== "Not read yet");
	CHECK(GroupLabel(never, SortKey::LeastPlayed, (int)MediaType::CD)
		== "Not listened to yet");
	CHECK(std::string(SortKeyName(SortKey::RecentlyPlayed, (int)MediaType::Book))
		== "Recently read");
	time_t now = 2000000000;
	CHECK(GroupLabel(Item("Now", MediaType::CD, { now - 60 }),
		SortKey::RecentlyPlayed, -1, now) == "Today");
}
