/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "TestCamera.h"

#include <Bitmap.h>
#include <Message.h>
#include <TranslationUtils.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "CameraMessages.h"
#include "FrameExchange.h"

namespace aircase {

namespace {

const int kWidth = 1280;
const int kHeight = 720;
// Seconds per picture: away, coming in, held still.
const float kAway = 1.2f;
const float kApproach = 1.0f;
const float kHeld = 3.0f;


void
BoxBlur(std::vector<uint8>& pixels, int width, int height, int radius)
{
	if (radius <= 0)
		return;
	std::vector<uint8> temp(pixels.size());
	int window = radius * 2 + 1;
	for (int y = 0; y < height; y++) {
		const uint8* row = &pixels[(size_t)y * width * 4];
		uint8* out = &temp[(size_t)y * width * 4];
		for (int c = 0; c < 3; c++) {
			int sum = 0;
			for (int i = -radius; i <= radius; i++)
				sum += row[std::clamp(i, 0, width - 1) * 4 + c];
			for (int x = 0; x < width; x++) {
				out[x * 4 + c] = (uint8)(sum / window);
				sum += row[std::min(x + radius + 1, width - 1) * 4 + c]
					- row[std::max(x - radius, 0) * 4 + c];
			}
		}
	}
	for (int x = 0; x < width; x++) {
		for (int c = 0; c < 3; c++) {
			int sum = 0;
			for (int i = -radius; i <= radius; i++)
				sum += temp[((size_t)std::clamp(i, 0, height - 1) * width + x) * 4 + c];
			for (int y = 0; y < height; y++) {
				pixels[((size_t)y * width + x) * 4 + c] = (uint8)(sum / window);
				sum += temp[((size_t)std::min(y + radius + 1, height - 1) * width + x) * 4 + c]
					- temp[((size_t)std::max(y - radius, 0) * width + x) * 4 + c];
			}
		}
	}
}

}	// namespace


TestCamera::TestCamera(FrameExchange& frames, const BMessenger& target,
	const std::vector<std::string>& pictures)
	:
	fFrames(frames),
	fTarget(target),
	fPaths(pictures),
	fThread(-1),
	fQuit(false),
	fSeed(12345)
{
}


TestCamera::~TestCamera()
{
	Stop();
}


std::vector<std::string>
TestCamera::PicturesFromEnvironment()
{
	std::vector<std::string> paths;
	const char* value = getenv("AIRCASE_TEST_CAMERA");
	if (value == nullptr)
		return paths;
	std::string list = value;
	size_t start = 0;
	while (start <= list.size()) {
		size_t end = list.find(':', start);
		if (end == std::string::npos)
			end = list.size();
		if (end > start)
			paths.push_back(list.substr(start, end - start));
		start = end + 1;
	}
	return paths;
}


void
TestCamera::Start()
{
	if (fThread >= 0)
		return;
	fQuit = false;
	fThread = spawn_thread(&_Thread, "airCase test camera", B_NORMAL_PRIORITY,
		this);
	if (fThread >= 0)
		resume_thread(fThread);
}


void
TestCamera::Stop()
{
	if (fThread < 0)
		return;
	fQuit = true;
	status_t result;
	wait_for_thread(fThread, &result);
	fThread = -1;
}


status_t
TestCamera::_Thread(void* data)
{
	((TestCamera*)data)->_Run();
	return B_OK;
}


void
TestCamera::_Compose(const Picture& picture, float offsetX, float offsetY,
	int blur, float noise, bool present)
{
	VideoFrame& frame = fFrames.BeginWrite();
	frame.width = kWidth;
	frame.height = kHeight;
	frame.bytesPerRow = kWidth * 4;
	frame.pixels.resize((size_t)kWidth * kHeight * 4);
	// A room behind: a soft grey-brown gradient.
	for (int y = 0; y < kHeight; y++) {
		uint8* row = &frame.pixels[(size_t)y * kWidth * 4];
		for (int x = 0; x < kWidth; x++) {
			int shade = 70 + (y * 40 / kHeight) + ((x / 160 + y / 120) % 2) * 6;
			row[x * 4 + 0] = (uint8)(shade - 10);
			row[x * 4 + 1] = (uint8)(shade - 4);
			row[x * 4 + 2] = (uint8)shade;
			row[x * 4 + 3] = 255;
		}
	}
	if (present && picture.width > 0) {
		int left = (kWidth - picture.width) / 2 + (int)offsetX;
		int top = (kHeight - picture.height) / 2 + (int)offsetY;
		for (int y = 0; y < picture.height; y++) {
			int ty = top + y;
			if (ty < 0 || ty >= kHeight)
				continue;
			for (int x = 0; x < picture.width; x++) {
				int tx = left + x;
				if (tx < 0 || tx >= kWidth)
					continue;
				memcpy(&frame.pixels[((size_t)ty * kWidth + tx) * 4],
					&picture.pixels[((size_t)y * picture.width + x) * 4], 3);
			}
		}
	}
	BoxBlur(frame.pixels, kWidth, kHeight, blur);
	if (noise > 0) {
		for (size_t i = 0; i < frame.pixels.size(); i += 4) {
			fSeed = fSeed * 1103515245u + 12345u;
			int n = (int)((fSeed >> 16) % 256) - 128;
			int delta = (int)(n * noise / 128);
			for (int c = 0; c < 3; c++)
				frame.pixels[i + c] = (uint8)std::clamp(frame.pixels[i + c] + delta,
					0, 255);
		}
	}
	fFrames.EndWrite();
}


void
TestCamera::_Run()
{
	// Load and scale the pictures to about two thirds of the frame height.
	for (const std::string& path : fPaths) {
		BBitmap* bitmap = BTranslationUtils::GetBitmapFile(path.c_str());
		if (bitmap == nullptr)
			continue;
		BBitmap converted(bitmap->Bounds(), B_RGBA32);
		converted.ImportBits(bitmap);
		delete bitmap;
		BRect bounds = converted.Bounds();
		int sw = bounds.IntegerWidth() + 1, sh = bounds.IntegerHeight() + 1;
		float scale = std::min(kHeight * 0.7f / sh, kWidth * 0.7f / sw);
		Picture picture;
		picture.width = std::max(1, (int)(sw * scale));
		picture.height = std::max(1, (int)(sh * scale));
		picture.pixels.resize((size_t)picture.width * picture.height * 4);
		const uint8* bits = (const uint8*)converted.Bits();
		int32 bpr = converted.BytesPerRow();
		for (int y = 0; y < picture.height; y++) {
			for (int x = 0; x < picture.width; x++) {
				const uint8* p = bits + (int)(y / scale) * bpr + (int)(x / scale) * 4;
				memcpy(&picture.pixels[((size_t)y * picture.width + x) * 4], p, 4);
			}
		}
		fPictures.push_back(picture);
	}

	BMessage started(kMsgCameraStarted);
	started.AddString("name", "Test camera");
	started.AddInt32("generation", 0);
	fTarget.SendMessage(&started);

	bigtime_t begin = system_time();
	Picture none;
	while (!fQuit) {
		float time = (system_time() - begin) / 1e6f;
		float cycle = kAway + kApproach + kHeld;
		int index = fPictures.empty() ? 0 : (int)(time / cycle) % fPictures.size();
		float t = fmodf(time, cycle);
		const Picture& picture = fPictures.empty() ? none : fPictures[index];
		if (t < kAway) {
			_Compose(picture, 0, 0, 2, 6, false);
		} else if (t < kAway + kApproach) {
			float k = 1 - (t - kAway) / kApproach;	// 1 far .. 0 here
			_Compose(picture, 260 * k * sinf(t * 9), 90 * k * cosf(t * 7),
				(int)(1 + 8 * k), 7, true);
		} else {
			// Held, with a little hand tremor and sensor noise.
			float held = t - kAway - kApproach;
			_Compose(picture, sinf(held * 3) * 1.2f, cosf(held * 2.3f) * 0.8f,
				0, 5, true);
		}
		snooze(33000);
	}
}

}	// namespace aircase
