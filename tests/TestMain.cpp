/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "Test.h"

#include <cstring>

namespace test {

std::vector<Case>&
Cases()
{
	static std::vector<Case> cases;
	return cases;
}

int gFailures = 0;

}	// namespace test


int
main(int argc, char** argv)
{
	const char* filter = argc > 1 ? argv[1] : nullptr;
	int run = 0, failedCases = 0;
	for (const test::Case& entry : test::Cases()) {
		if (filter != nullptr && strstr(entry.name, filter) == nullptr)
			continue;
		int before = test::gFailures;
		entry.body();
		run++;
		bool failed = test::gFailures != before;
		if (failed)
			failedCases++;
		printf("%s %s\n", failed ? "FAIL" : "ok  ", entry.name);
	}
	printf("%d tests, %d failed\n", run, failedCases);
	return failedCases == 0 ? 0 : 1;
}
