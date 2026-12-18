/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// Procedural textures for the skin (portable: previewed and tested on
// Linux). Pixels are B_RGBA32 order: B, G, R, A. All tile seamlessly.
#pragma once

#include <cstdint>
#include <vector>

namespace aircase {

struct Texture {
	int width = 0;
	int height = 0;
	std::vector<uint8_t> pixels;	// BGRA

	void SetSize(int w, int h)
		{ width = w; height = h; pixels.assign((size_t)w * h * 4, 255); }
	void Set(int x, int y, float r, float g, float b, float a = 255);
};

// The bookcase's back: honey-coloured boards standing upright.
void MakeWoodBack(Texture& out, int width, int height, uint32_t seed = 7);
// Shelf planks: lighter wood with the grain running along.
void MakeWoodPlank(Texture& out, int width, int height, uint32_t seed = 11);
// Dark brown pebbled leather.
void MakeLeather(Texture& out, int width, int height, uint32_t seed = 3);
// Warm off-white paper with fibres.
void MakePaper(Texture& out, int width, int height, uint32_t seed = 5);
// Dark linen cloth (behind an open item).
void MakeLinen(Texture& out, int width, int height, uint32_t seed = 9);

// Tileable value noise in 0..1; `period` cells across the tile.
float TileNoise(float x, float y, int periodX, int periodY, uint32_t seed);
float TileFbm(float x, float y, int periodX, int periodY, int octaves,
	uint32_t seed);

}	// namespace aircase
