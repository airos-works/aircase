/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "Textures.h"

#include <algorithm>
#include <cmath>

namespace aircase {

namespace {

inline uint32_t
Hash(int x, int y, uint32_t seed)
{
	uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u
		+ seed * 2246822519u;
	h = (h ^ (h >> 13)) * 1274126177u;
	return h ^ (h >> 16);
}


inline float
Lattice(int x, int y, uint32_t seed)
{
	return (Hash(x, y, seed) & 0xffffff) / (float)0xffffff;
}


inline float
Smooth(float t)
{
	return t * t * (3 - 2 * t);
}


inline float
Mix(float a, float b, float t)
{
	return a + (b - a) * t;
}


inline int
Wrap(int value, int period)
{
	int result = value % period;
	return result < 0 ? result + period : result;
}

}	// namespace


void
Texture::Set(int x, int y, float r, float g, float b, float a)
{
	uint8_t* p = &pixels[((size_t)y * width + x) * 4];
	p[0] = (uint8_t)std::clamp(b, 0.0f, 255.0f);
	p[1] = (uint8_t)std::clamp(g, 0.0f, 255.0f);
	p[2] = (uint8_t)std::clamp(r, 0.0f, 255.0f);
	p[3] = (uint8_t)std::clamp(a, 0.0f, 255.0f);
}


float
TileNoise(float x, float y, int periodX, int periodY, uint32_t seed)
{
	int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
	float fx = Smooth(x - x0), fy = Smooth(y - y0);
	int ax = Wrap(x0, periodX), bx = Wrap(x0 + 1, periodX);
	int ay = Wrap(y0, periodY), by = Wrap(y0 + 1, periodY);
	float top = Mix(Lattice(ax, ay, seed), Lattice(bx, ay, seed), fx);
	float bottom = Mix(Lattice(ax, by, seed), Lattice(bx, by, seed), fx);
	return Mix(top, bottom, fy);
}


float
TileFbm(float x, float y, int periodX, int periodY, int octaves, uint32_t seed)
{
	float sum = 0, amplitude = 0.5f, total = 0;
	for (int i = 0; i < octaves; i++) {
		sum += amplitude * TileNoise(x, y, periodX, periodY, seed + i * 101);
		total += amplitude;
		x *= 2;
		y *= 2;
		periodX *= 2;
		periodY *= 2;
		amplitude *= 0.5f;
	}
	return sum / total;
}


void
MakeWoodBack(Texture& out, int width, int height, uint32_t seed)
{
	out.SetSize(width, height);
	const int boards = 4;
	const int boardWidth = width / boards;
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			int board = x / boardWidth;
			int bx = x % boardWidth;
			float u = (float)bx / boardWidth;
			float fx = (float)x / width, fy = (float)y / height;
			// Growth rings, bent by low-frequency noise along the board.
			float warp = TileFbm(fx * 8, fy * 3, 8, 3, 3, seed + board * 31);
			float t = u * 4.5f + warp * 4.0f + board * 1.7f;
			float ring = 0.5f + 0.5f * std::sin(t * 2 * (float)M_PI);
			ring = ring * ring * ring * ring;
			// Fine streaks along the grain.
			float fine = TileFbm(fx * 160, fy * 4, 160, 4, 3, seed + 7);
			// Knots of darker colour, rarely.
			float blotch = TileFbm(fx * 4, fy * 4, 4, 4, 3, seed + 13);
			float dark = ring * 0.32f + (fine - 0.5f) * 0.55f
				+ std::max(0.0f, blotch - 0.62f) * 1.2f;
			float tint = 1.0f + (Lattice(board, 0, seed + 99) - 0.5f) * 0.12f;
			float r = Mix(222, 168, dark) * tint;
			float g = Mix(176, 116, dark) * tint;
			float b = Mix(116, 64, dark) * tint;
			// Seams between boards: a dark gap and a lit bevel.
			float seam = 1.0f;
			if (bx == 0)
				seam = 0.45f;
			else if (bx == 1)
				seam = 0.7f;
			else if (bx == 2)
				seam = 1.08f;
			else if (bx == boardWidth - 1)
				seam = 0.86f;
			out.Set(x, y, r * seam, g * seam, b * seam);
		}
	}
}


void
MakeWoodPlank(Texture& out, int width, int height, uint32_t seed)
{
	out.SetSize(width, height);
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			float fx = (float)x / width, fy = (float)y / height;
			float warp = TileFbm(fx * 3, fy * 2, 3, 2, 3, seed);
			float t = fy * 4.0f + warp * 2.6f;
			float ring = 0.5f + 0.5f * std::sin(t * 2 * (float)M_PI);
			ring = ring * ring * ring;
			float fine = TileFbm(fx * 2, fy * 48, 2, 48, 2, seed + 3);
			float dark = ring * 0.35f + (fine - 0.5f) * 0.3f;
			out.Set(x, y, Mix(232, 182, dark), Mix(188, 132, dark),
				Mix(128, 76, dark));
		}
	}
}


void
MakeLeather(Texture& out, int width, int height, uint32_t seed)
{
	// Fine pebbled grain, lit softly from above, over a gentle mottle: the
	// grain is a few percent of the brightness, so the leather reads as one
	// surface rather than as noise.
	out.SetSize(width, height);
	std::vector<float> relief(width * height);
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			float fx = (float)x / width, fy = (float)y / height;
			float pebble = TileFbm(fx * 72, fy * 72, 72, 72, 2, seed);
			// Rounded pebbles with narrow creases between them.
			float crease = 1.0f - std::fabs(pebble - 0.5f) * 2.0f;
			relief[y * width + x] = pebble - 0.35f * crease * crease * crease;
		}
	}
	float perPixel = width / 256.0f;
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			float fx = (float)x / width, fy = (float)y / height;
			float h = relief[y * width + x];
			float up = relief[((y + height - 1) % height) * width + x];
			float left = relief[y * width + (x + width - 1) % width];
			float slope = ((h - up) * 0.8f + (h - left) * 0.3f) * perPixel;
			float light = 1.0f + std::clamp(slope * 0.55f, -0.07f, 0.07f)
				+ (h - 0.5f) * 0.05f;
			float mottle = TileFbm(fx * 3, fy * 3, 3, 3, 3, seed + 17);
			float base = 0.94f + (mottle - 0.5f) * 0.12f;
			float v = base * light;
			out.Set(x, y, 104 * v, 63 * v, 38 * v);
		}
	}
}


void
MakePaper(Texture& out, int width, int height, uint32_t seed)
{
	out.SetSize(width, height);
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			float fx = (float)x / width, fy = (float)y / height;
			float fibre = TileFbm(fx * 128, fy * 32, 128, 32, 2, seed)
				+ TileFbm(fx * 32, fy * 128, 32, 128, 2, seed + 1);
			float cloud = TileFbm(fx * 4, fy * 4, 4, 4, 3, seed + 2);
			float v = (fibre - 1.0f) * 9.0f + (cloud - 0.5f) * 8.0f;
			out.Set(x, y, 250 + v, 245 + v, 232 + v * 1.2f);
		}
	}
}


void
MakeLinen(Texture& out, int width, int height, uint32_t seed)
{
	out.SetSize(width, height);
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			float fx = (float)x / width, fy = (float)y / height;
			// Threads: thickness varies along each one.
			float warp = TileFbm(fx * 4, fy * 256, 4, 256, 2, seed);
			float weft = TileFbm(fx * 256, fy * 4, 256, 4, 2, seed + 1);
			// 85 threads a tile each way, whatever its size in pixels.
			float threadX = 0.5f + 0.5f * std::sin(fx * (float)M_PI * 2 * 85);
			float threadY = 0.5f + 0.5f * std::sin(fy * (float)M_PI * 2 * 85);
			float v = (threadX * warp + threadY * weft) * 22.0f - 10.0f;
			float cloud = (TileFbm(fx * 3, fy * 3, 3, 3, 3, seed + 2) - 0.5f) * 14;
			out.Set(x, y, 66 + v + cloud, 69 + v + cloud, 76 + v + cloud);
		}
	}
}

}	// namespace aircase
