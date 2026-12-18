/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "ImageCache.h"

#include <Message.h>
#include <TranslationUtils.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace aircase {


BBitmap*
ScaleBitmap(const BBitmap* source, int width, int height)
{
	BRect bounds = source->Bounds();
	int sw = bounds.IntegerWidth() + 1, sh = bounds.IntegerHeight() + 1;
	BBitmap* result = new BBitmap(BRect(0, 0, width - 1, height - 1), B_RGBA32);
	const uint8* in = (const uint8*)source->Bits();
	uint8* out = (uint8*)result->Bits();
	int32 inRow = source->BytesPerRow(), outRow = result->BytesPerRow();
	bool hasAlpha = source->ColorSpace() == B_RGBA32;
	double fx = (double)sw / width, fy = (double)sh / height;
	for (int y = 0; y < height; y++) {
		int y0 = (int)(y * fy), y1 = std::max(y0 + 1, std::min(sh, (int)((y + 1) * fy)));
		for (int x = 0; x < width; x++) {
			int x0 = (int)(x * fx), x1 = std::max(x0 + 1, std::min(sw, (int)((x + 1) * fx)));
			uint32 sum[4] = { 0, 0, 0, 0 };
			int count = 0;
			for (int sy = y0; sy < y1; sy++) {
				const uint8* p = in + sy * inRow + x0 * 4;
				for (int sx = x0; sx < x1; sx++, p += 4) {
					sum[0] += p[0];
					sum[1] += p[1];
					sum[2] += p[2];
					sum[3] += hasAlpha ? p[3] : 255;
					count++;
				}
			}
			uint8* q = out + y * outRow + x * 4;
			for (int c = 0; c < 4; c++)
				q[c] = (uint8)(sum[c] / std::max(1, count));
		}
	}
	return result;
}


BBitmap*
ImageCache::Load(const std::string& path, int maxSide)
{
	BBitmap* bitmap = BTranslationUtils::GetBitmapFile(path.c_str());
	if (bitmap == nullptr || !bitmap->IsValid()) {
		delete bitmap;
		return nullptr;
	}
	color_space space = bitmap->ColorSpace();
	if (space != B_RGB32 && space != B_RGBA32) {
		BBitmap* converted = new BBitmap(bitmap->Bounds(), B_RGBA32);
		if (converted->ImportBits(bitmap) != B_OK) {
			delete converted;
			delete bitmap;
			return nullptr;
		}
		delete bitmap;
		bitmap = converted;
	}
	BRect bounds = bitmap->Bounds();
	int width = bounds.IntegerWidth() + 1, height = bounds.IntegerHeight() + 1;
	int longest = std::max(width, height);
	if (longest > maxSide || space != B_RGBA32) {
		double scale = std::min(1.0, (double)maxSide / longest);
		BBitmap* scaled = ScaleBitmap(bitmap,
			std::max(1, (int)lround(width * scale)),
			std::max(1, (int)lround(height * scale)));
		delete bitmap;
		bitmap = scaled;
	}
	return bitmap;
}


ImageCache::ImageCache(int maxSide)
	:
	fMaxSide(maxSide),
	fQuitting(false)
{
	fThread = std::thread([this] { _Run(); });
}


ImageCache::~ImageCache()
{
	{
		std::lock_guard<std::mutex> lock(fLock);
		fQuitting = true;
	}
	fWake.notify_all();
	fThread.join();
	for (auto& entry : fEntries)
		delete entry.second.bitmap;
}


BBitmap*
ImageCache::Get(const std::string& path)
{
	if (path.empty())
		return nullptr;
	std::lock_guard<std::mutex> lock(fLock);
	Entry& entry = fEntries[path];
	if (entry.bitmap != nullptr || entry.failed)
		return entry.bitmap;
	if (!entry.loading) {
		entry.loading = true;
		fQueue.push_back(path);
		fWake.notify_one();
	}
	return nullptr;
}


bool
ImageCache::Failed(const std::string& path) const
{
	std::lock_guard<std::mutex> lock(fLock);
	auto found = fEntries.find(path);
	return found != fEntries.end() && found->second.failed;
}


void
ImageCache::Forget(const std::string& path)
{
	std::lock_guard<std::mutex> lock(fLock);
	auto found = fEntries.find(path);
	if (found == fEntries.end() || found->second.loading)
		return;
	// Bitmaps may still be drawn this frame; keep the old one alive until
	// the cache goes (rare: a cover is replaced).
	if (found->second.bitmap != nullptr)
		fEntries["\x01retired:" + path + std::to_string((uintptr_t)
			found->second.bitmap)].bitmap = found->second.bitmap;
	fEntries.erase(found);
}


void
ImageCache::_Run()
{
	while (true) {
		std::string path;
		{
			std::unique_lock<std::mutex> lock(fLock);
			fWake.wait(lock, [this] { return fQuitting || !fQueue.empty(); });
			if (fQuitting)
				return;
			path = fQueue.front();
			fQueue.pop_front();
		}
		BBitmap* bitmap = Load(path, fMaxSide);
		{
			std::lock_guard<std::mutex> lock(fLock);
			Entry& entry = fEntries[path];
			entry.loading = false;
			entry.bitmap = bitmap;
			entry.failed = bitmap == nullptr;
		}
		BMessage message(kMsgImageLoaded);
		message.AddString("path", path.c_str());
		fTarget.SendMessage(&message);
	}
}

}	// namespace aircase
