/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// Pictures from disk (covers, artist photos), decoded on a thread of their
// own and kept scaled down. Get() answers at once: the picture, or nullptr
// while it loads; the target gets kMsgImageLoaded when it is ready.
#pragma once

#include <Bitmap.h>
#include <Messenger.h>
#include <String.h>

#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>

namespace aircase {

enum {
	kMsgImageLoaded = 'imLd'	// "path": string
};

class ImageCache {
public:
	explicit ImageCache(int maxSide = 720);
	~ImageCache();

	void SetTarget(const BMessenger& target) { fTarget = target; }

	// The picture at `path`, or nullptr when it is loading or cannot be
	// read (Failed() tells which).
	BBitmap* Get(const std::string& path);
	bool Failed(const std::string& path) const;
	// Forgets a picture (the file changed).
	void Forget(const std::string& path);

	// Loads a picture now, on the calling thread, scaled to fit maxSide.
	static BBitmap* Load(const std::string& path, int maxSide);

private:
	void _Run();

	struct Entry {
		BBitmap* bitmap = nullptr;
		bool loading = false;
		bool failed = false;
	};

	int fMaxSide;
	BMessenger fTarget;
	mutable std::mutex fLock;
	std::condition_variable fWake;
	std::map<std::string, Entry> fEntries;
	std::deque<std::string> fQueue;
	bool fQuitting;
	std::thread fThread;
};

// Scales a 32-bit bitmap down by area averaging into a new B_RGBA32 one.
BBitmap* ScaleBitmap(const BBitmap* source, int width, int height);

}	// namespace aircase
