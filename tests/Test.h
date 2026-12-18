/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// A very small test harness: TEST(name) { CHECK(...); }
#pragma once

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace test {

struct Case {
	const char* name;
	std::function<void()> body;
};

std::vector<Case>& Cases();
extern int gFailures;

struct Register {
	Register(const char* name, std::function<void()> body)
		{ Cases().push_back({ name, body }); }
};

}	// namespace test

#define TEST(name) \
	static void name(); \
	static test::Register name##_register(#name, name); \
	static void name()

#define CHECK(condition) \
	do { \
		if (!(condition)) { \
			fprintf(stderr, "  %s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, \
				#condition); \
			test::gFailures++; \
		} \
	} while (0)

#define CHECK_EQ(a, b) \
	do { \
		auto _a = (a); \
		auto _b = (b); \
		if (!(_a == _b)) { \
			fprintf(stderr, "  %s:%d: CHECK_EQ(%s, %s) failed: '%s' != '%s'\n", \
				__FILE__, __LINE__, #a, #b, test::ToString(_a).c_str(), \
				test::ToString(_b).c_str()); \
			test::gFailures++; \
		} \
	} while (0)

namespace test {

inline std::string ToString(const std::string& value) { return value; }
inline std::string ToString(const char* value) { return value; }
template<typename T>
std::string ToString(const T& value) { return std::to_string(value); }

}	// namespace test
