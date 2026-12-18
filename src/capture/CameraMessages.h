/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#pragma once

namespace aircase {

enum {
	kMsgCameraStarted	= 'cmst',	// "name", "generation"
	kMsgCameraFailed	= 'cmfl',	// "name", "generation", "error"
};

}	// namespace aircase
