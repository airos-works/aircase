/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// aircase_lookup: the catalog lookups from a shell, for testing.
//
//   aircase_lookup <barcode or ISBN>          candidates, then the first in full
//   aircase_lookup --search "title" ["artist"] [vinyl|cd|tape|minidisc|book]
//   aircase_lookup --image <file.pgm>         decode a barcode in a picture
//
// AIRCASE_API_BASE=http://127.0.0.1:18500 uses tools/fake-catalog.py.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "core/Barcode.h"
#include "core/Lookup.h"
#include "net/CurlHttp.h"

using namespace aircase;


static bool
ReadPgm(const char* path, GrayImage& image)
{
	FILE* file = fopen(path, "rb");
	if (file == nullptr)
		return false;
	int width = 0, height = 0, maximum = 0;
	if (fscanf(file, "P5 %d %d %d", &width, &height, &maximum) != 3) {
		fclose(file);
		return false;
	}
	fgetc(file);
	image.SetSize(width, height);
	size_t count = fread(image.pixels.data(), 1, image.pixels.size(), file);
	fclose(file);
	return count == image.pixels.size();
}


int
main(int argc, char** argv)
{
	if (argc < 2) {
		fprintf(stderr, "usage: %s <code> | --search title [creator] [type]"
			" | --image file.pgm\n", argv[0]);
		return 2;
	}
	if (strcmp(argv[1], "--image") == 0 && argc > 2) {
		GrayImage image;
		if (!ReadPgm(argv[2], image)) {
			fprintf(stderr, "cannot read %s (binary PGM)\n", argv[2]);
			return 1;
		}
		for (const BarcodeResult& result : DecodeBarcodes(image)) {
			printf("%s %s lines %d quality %.2f\n", BarcodeFormatName(result.format),
				result.text.c_str(), result.lines, result.quality);
		}
		return 0;
	}

	CurlHttp http;
	Catalog catalog(http, Endpoints::FromEnvironment());
	// AIRCASE_DISCOGS_TOKEN: a Discogs personal access token.
	const char* token = getenv("AIRCASE_DISCOGS_TOKEN");
	if (token != nullptr)
		catalog.SetDiscogsToken(token);
	std::vector<Candidate> found;
	std::string error;
	bool ok;
	if (strcmp(argv[1], "--search") == 0 && argc > 2) {
		int type = -1;
		if (argc > 4)
			type = (int)MediaTypeFromKey(argv[4], MediaType::Count);
		if (type == (int)MediaType::Count)
			type = -1;
		ok = catalog.Search(argv[2], argc > 3 ? argv[3] : "", type, found, error);
	} else {
		std::string code = NormalizeCode(argv[1]);
		if (code.empty()) {
			fprintf(stderr, "%s is not a valid EAN, UPC or ISBN\n", argv[1]);
			return 1;
		}
		ok = catalog.FindByBarcode(code, found, error);
	}
	if (!ok) {
		fprintf(stderr, "lookup failed: %s\n", error.c_str());
		return 1;
	}
	printf("%zu candidates\n", found.size());
	for (const Candidate& candidate : found) {
		printf("  [%s] %s \u2014 %s (%s)  %s\n", MediaTypeName(candidate.item.type),
			candidate.item.creator.c_str(), candidate.item.title.c_str(),
			candidate.summary.c_str(), candidate.item.source.c_str());
	}
	if (found.empty())
		return 3;
	MediaItem item = found.front().item;
	if (!catalog.Complete(item, error)) {
		fprintf(stderr, "details failed: %s\n", error.c_str());
		return 1;
	}
	json value = ToJson(item);
	for (json& person : value["creators"]) {
		std::string summary = person["summary"];
		if (summary.size() > 160)
			person["summary"] = summary.substr(0, 160) + "...";
	}
	std::string description = value["description"];
	if (description.size() > 160)
		value["description"] = description.substr(0, 160) + "...";
	printf("%s\n", value.dump(1).c_str());
	if (getenv("AIRCASE_DOWNLOAD") != nullptr && !item.coverUrl.empty()) {
		std::string path = std::string(getenv("AIRCASE_DOWNLOAD")) + "/cover.jpg";
		if (catalog.Download(item.coverUrl, path, error))
			printf("cover -> %s\n", path.c_str());
		else
			printf("cover failed: %s\n", error.c_str());
	}
	printf("%zu requests\n", catalog.Requests().size());
	return 0;
}
