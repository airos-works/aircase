/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// A stand-in for a camera, for machines without one (test VMs): pictures
// of items are "held up" one after another - moved in shakily and blurred,
// then held still for a few seconds with sensor noise, then taken away.
// Set AIRCASE_TEST_CAMERA to picture files separated by ':'.
#pragma once

#include <Messenger.h>
#include <OS.h>

#include <atomic>
#include <string>
#include <vector>

namespace aircase {

class FrameExchange;

class TestCamera {
public:
	TestCamera(FrameExchange& frames, const BMessenger& target,
		const std::vector<std::string>& pictures);
	~TestCamera();

	void Start();
	void Stop();

	static std::vector<std::string> PicturesFromEnvironment();

private:
	struct Picture {
		int width = 0;
		int height = 0;
		std::vector<uint8> pixels;	// BGRA
	};

	static status_t _Thread(void* data);
	void _Run();
	void _Compose(const Picture& picture, float offsetX, float offsetY,
		int blur, float noise, bool present);

	FrameExchange& fFrames;
	BMessenger fTarget;
	std::vector<std::string> fPaths;
	std::vector<Picture> fPictures;
	thread_id fThread;
	std::atomic<bool> fQuit;
	uint32 fSeed;
};

}	// namespace aircase
