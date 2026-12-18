/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// Asks for the user's Discogs personal access token: with it, records and
// tapes MusicBrainz does not list are found on Discogs.
#pragma once

#include <Window.h>

#include <string>

class BButton;
class BTextControl;

namespace aircase {

class DiscogsWindow : public BWindow {
public:
	explicit DiscogsWindow(const std::string& token);

	void MessageReceived(BMessage* message) override;

private:
	BTextControl* fToken;
	BButton* fSave;
};

}	// namespace aircase
