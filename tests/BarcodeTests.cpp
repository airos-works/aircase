/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "Test.h"

#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdlib>
#include <random>

#include "core/Barcode.h"
#include "core/ImageTools.h"

using namespace aircase;

namespace {

std::string
WithCheck(const std::string& body)
{
	// Mod-10 with weights 3,1,3... from the right.
	int sum = 0;
	int n = (int)body.size();
	for (int i = n - 1, weight = 3; i >= 0; i--, weight = 4 - weight)
		sum += (body[i] - '0') * weight;
	return body + (char)('0' + (10 - sum % 10) % 10);
}


struct Scene {
	double scale = 3.0;		// pixels per module
	double angle = 0;		// degrees
	double blur = 0;		// gaussian sigma in pixels
	double noise = 0;		// gaussian noise sigma in grey levels
	double contrast = 1.0;	// 1 = black on white
	double perspective = 0;	// change of scale from left to right
	int width = 960;
	int height = 540;
	unsigned seed = 1;
};


void
GaussianBlur(GrayImage& image, double sigma)
{
	if (sigma <= 0.01)
		return;
	int radius = (int)std::ceil(sigma * 3);
	std::vector<float> kernel(radius * 2 + 1);
	float total = 0;
	for (int i = -radius; i <= radius; i++) {
		kernel[i + radius] = std::exp(-(i * i) / (2 * sigma * sigma));
		total += kernel[i + radius];
	}
	for (float& k : kernel)
		k /= total;
	std::vector<float> temp(image.pixels.size());
	for (int y = 0; y < image.height; y++) {
		for (int x = 0; x < image.width; x++) {
			float sum = 0;
			for (int i = -radius; i <= radius; i++) {
				int sx = std::clamp(x + i, 0, image.width - 1);
				sum += kernel[i + radius] * image.At(sx, y);
			}
			temp[(size_t)y * image.width + x] = sum;
		}
	}
	for (int y = 0; y < image.height; y++) {
		for (int x = 0; x < image.width; x++) {
			float sum = 0;
			for (int i = -radius; i <= radius; i++) {
				int sy = std::clamp(y + i, 0, image.height - 1);
				sum += kernel[i + radius] * temp[(size_t)sy * image.width + x];
			}
			image.At(x, y) = (uint8_t)std::clamp(sum + 0.5f, 0.0f, 255.0f);
		}
	}
}


// The code drawn into a picture of a cover: grey clutter, the code on a
// white label, rotated, scaled, blurred and noisy like a webcam frame.
GrayImage
MakeScene(BarcodeFormat format, const std::string& digits, const Scene& scene)
{
	GrayImage code;
	RenderBarcode(format, digits, 1, 1, code);
	std::mt19937 random(scene.seed);
	GrayImage out;
	out.SetSize(scene.width, scene.height);
	// Clutter: blocks of grey, like cover art and text.
	std::uniform_int_distribution<int> coin(0, 255);
	for (int y = 0; y < out.height; y++) {
		for (int x = 0; x < out.width; x++)
			out.At(x, y) = (uint8_t)(90 + ((x / 37 + y / 23) % 5) * 25);
	}
	for (int i = 0; i < 40; i++) {
		int x = coin(random) * out.width / 256, y = coin(random) * out.height / 256;
		int w = 5 + coin(random) / 4, h = 3 + coin(random) / 16;
		uint8_t value = (uint8_t)coin(random);
		for (int yy = y; yy < std::min(out.height, y + h); yy++) {
			for (int xx = x; xx < std::min(out.width, x + w); xx++)
				out.At(xx, yy) = value;
		}
	}
	double radians = scene.angle * M_PI / 180;
	double c = std::cos(radians), s = std::sin(radians);
	double codeWidth = code.width, codeHeight = codeWidth * 0.45;
	double cx = out.width / 2.0, cy = out.height / 2.0;
	for (int y = 0; y < out.height; y++) {
		for (int x = 0; x < out.width; x++) {
			// Into the code's frame (inverse rotation and scale).
			double rx = (x - cx) * c + (y - cy) * s;
			double ry = -(x - cx) * s + (y - cy) * c;
			double localScale = scene.scale * (1 + scene.perspective * rx / out.width);
			double u = rx / localScale + codeWidth / 2;
			double v = ry / localScale + codeHeight / 2;
			if (u < -4 || v < -4 || u >= codeWidth + 4 || v >= codeHeight + 4)
				continue;
			int iu = (int)std::floor(u);
			bool dark = iu >= 0 && iu < code.width && v >= 0 && v < codeHeight
				&& code.At(iu, 0) == 0;
			double light = 235, ink = 235 - 215 * scene.contrast;
			out.At(x, y) = (uint8_t)(dark ? ink : light);
		}
	}
	GaussianBlur(out, scene.blur);
	if (scene.noise > 0) {
		std::normal_distribution<double> gauss(0, scene.noise);
		for (uint8_t& value : out.pixels)
			value = (uint8_t)std::clamp(value + gauss(random), 0.0, 255.0);
	}
	return out;
}


bool
Reads(BarcodeFormat format, const std::string& digits, const Scene& scene,
	const std::string& expected)
{
	GrayImage image = MakeScene(format, digits, scene);
	BarcodeResult result = DecodeBarcode(image);
	if (result.text != expected) {
		fprintf(stderr, "    %s: read '%s' (scale %.1f angle %.0f blur %.1f "
			"noise %.0f contrast %.2f)\n", expected.c_str(), result.text.c_str(),
			scene.scale, scene.angle, scene.blur, scene.noise, scene.contrast);
		return false;
	}
	return true;
}

}	// namespace


TEST(CheckDigits)
{
	CHECK(CheckEan13("9780141036144"));
	CHECK(!CheckEan13("9780141036145"));
	CHECK(CheckUpcA("036000291452"));
	CHECK(CheckEan8("96385074"));
	CHECK_EQ(ExpandUpcE("04252614"), std::string("042100005264"));
	CHECK_EQ(IsbnTo10("9780141036144"), std::string("0141036141"));
	CHECK_EQ(NormalizeCode("0-14-103614-1"), std::string("9780141036144"));
	CHECK_EQ(NormalizeCode("978-0-14-103614-4"), std::string("9780141036144"));
	CHECK_EQ(NormalizeCode("0 36000 29145 2"), std::string("036000291452"));
	CHECK_EQ(NormalizeCode("12345"), std::string(""));
	CHECK_EQ(NormalizeCode("080442957X"), std::string("9780804429573"));
}


TEST(DecodesCleanCodes)
{
	Scene scene;
	CHECK(Reads(BarcodeFormat::EAN13, "9780141036144", scene, "9780141036144"));
	CHECK(Reads(BarcodeFormat::UPCA, "036000291452", scene, "036000291452"));
	CHECK(Reads(BarcodeFormat::EAN8, "96385074", scene, "96385074"));
	CHECK(Reads(BarcodeFormat::UPCE, "04252614", scene, "04252614"));
	for (const char* body : { "501234567890", "400638133393", "761234567890",
			"884977554419", "506006901422", "000000000000" }) {
		std::string code = WithCheck(body);
		std::string expected = code[0] == '0' ? code.substr(1) : code;
		CHECK(Reads(BarcodeFormat::EAN13, code, scene, expected));
	}
}


TEST(DecodesRotatedAndUpsideDown)
{
	for (double angle : { 5.0, -12.0, 20.0, -28.0, 90.0, 97.0, 180.0, 270.0,
			185.0, 44.0 }) {
		Scene scene;
		scene.angle = angle;
		scene.width = 900;
		scene.height = 900;
		CHECK(Reads(BarcodeFormat::EAN13, "9780141036144", scene, "9780141036144"));
	}
}


TEST(DecodesWebcamLikeFrames)
{
	// Soft focus, sensor noise, low contrast, small modules.
	struct { double scale, blur, noise, contrast, angle; } cases[] = {
		{ 3.0, 1.2, 6, 0.8, 3 },
		{ 2.4, 0.9, 5, 0.7, -6 },
		{ 4.0, 2.0, 8, 0.6, 10 },
		{ 5.5, 3.0, 10, 0.7, -15 },
		{ 2.0, 0.7, 4, 0.9, 0 },
		{ 3.2, 1.5, 12, 0.5, 8 },
	};
	int i = 0;
	for (auto& entry : cases) {
		Scene scene;
		scene.scale = entry.scale;
		scene.blur = entry.blur;
		scene.noise = entry.noise;
		scene.contrast = entry.contrast;
		scene.angle = entry.angle;
		scene.seed = 7 + i++;
		CHECK(Reads(BarcodeFormat::UPCA, "724384960650", scene, "724384960650"));
	}
}


TEST(DecodesWithPerspective)
{
	Scene scene;
	scene.scale = 3.5;
	scene.perspective = 0.35;
	scene.blur = 0.8;
	scene.noise = 4;
	CHECK(Reads(BarcodeFormat::EAN13, "5099902987620", scene, "5099902987620"));
}


TEST(FindsNothingInClutter)
{
	std::mt19937 random(3);
	std::uniform_int_distribution<int> coin(0, 255);
	int falseReads = 0;
	for (int round = 0; round < 12; round++) {
		GrayImage image;
		image.SetSize(640, 480);
		for (int y = 0; y < image.height; y++) {
			for (int x = 0; x < image.width; x++) {
				// Stripes of random widths: the worst case for false reads.
				image.At(x, y) = (uint8_t)(((x * 7 + (x * x) / 31 + round * 13
					+ (y / 40) * 17) / (3 + round % 5)) % 2 ? 30 : 220);
			}
		}
		for (uint8_t& value : image.pixels)
			value = (uint8_t)std::clamp(value + coin(random) / 8 - 16, 0, 255);
		if (DecodeBarcode(image).IsValid())
			falseReads++;
	}
	CHECK_EQ(falseReads, 0);
}


TEST(SteadyMeterFillsWhenStill)
{
	Scene scene;
	scene.width = 320;
	scene.height = 180;
	scene.scale = 1.5;
	GrayImage sharp = MakeScene(BarcodeFormat::EAN13, "9780141036144", scene);
	SteadyMeter meter;
	SteadyMeter::Reading reading;
	// Moving: shifted copies.
	for (int i = 0; i < 10; i++) {
		GrayImage moved = sharp;
		for (int y = 0; y < moved.height; y++) {
			for (int x = 0; x < moved.width; x++)
				moved.At(x, y) = sharp.At((x + i * 9) % sharp.width, y);
		}
		reading = meter.Add(moved);
	}
	CHECK(reading.progress < 0.2);
	for (int i = 0; i < 30; i++)
		reading = meter.Add(sharp);
	CHECK(reading.progress >= 1.0);
	// Blurred and still does not count once the meter has seen sharp ones.
	meter.Reset();
	meter.Add(sharp);
	scene.blur = 4;
	GrayImage soft = MakeScene(BarcodeFormat::EAN13, "9780141036144", scene);
	for (int i = 0; i < 30; i++)
		reading = meter.Add(soft);
	CHECK(reading.progress < 0.5);
}


// Not a check: prints how far the decoder goes (FILTER=Sweep).
TEST(SweepLimits)
{
	if (getenv("AIRCASE_SWEEP") == nullptr)
		return;
	for (double scale : { 1.5, 2.0, 2.5, 3.0, 4.0 }) {
		for (double blur : { 0.5, 1.0, 1.5, 2.0, 2.5, 3.0 }) {
			int ok = 0, total = 0;
			auto start = std::chrono::steady_clock::now();
			for (unsigned seed = 1; seed <= 6; seed++) {
				Scene scene;
				scene.scale = scale;
				scene.blur = blur;
				scene.noise = 6;
				scene.contrast = 0.7;
				scene.angle = (seed * 7) % 21 - 10;
				scene.seed = seed;
				GrayImage image = MakeScene(BarcodeFormat::EAN13, "9780141036144", scene);
				if (DecodeBarcode(image).text == "9780141036144")
					ok++;
				total++;
			}
			double ms = std::chrono::duration<double, std::milli>(
				std::chrono::steady_clock::now() - start).count() / total;
			printf("scale %.1f blur %.1f: %d/%d  (%.0f ms incl. scene)\n", scale, blur,
				ok, total, ms);
		}
	}
}


// A cassette's small code in a 1920x1080 camera frame, about two pixels a
// module: the scanner's every-other-frame full-size crop of the middle reads
// it, where the halved whole frame (one pixel a module) may not.
TEST(DecodesSmallCodesInLargeFrames)
{
	int halvedReads = 0, cropReads = 0, tries = 0;
	for (double scale : { 2.0, 2.4 }) {
		for (double angle : { 0.0, 6.0, -10.0 }) {
			Scene scene;
			scene.width = 1920;
			scene.height = 1080;
			scene.scale = scale;
			scene.angle = angle;
			scene.blur = 0.7;
			scene.noise = 4;
			GrayImage frame = MakeScene(BarcodeFormat::UPCA, "075992563420", scene);
			tries++;
			// As the analyzer does: every second pixel...
			GrayImage halved;
			halved.SetSize(frame.width / 2, frame.height / 2);
			for (int y = 0; y < halved.height; y++) {
				for (int x = 0; x < halved.width; x++)
					halved.At(x, y) = frame.At(x * 2, y * 2);
			}
			if (DecodeBarcode(halved).text == "075992563420")
				halvedReads++;
			// ...or the middle, every pixel.
			int left = frame.width * 12 / 100, top = frame.height / 10;
			GrayImage crop;
			crop.SetSize(frame.width - 2 * left, frame.height - 2 * top);
			for (int y = 0; y < crop.height; y++) {
				for (int x = 0; x < crop.width; x++)
					crop.At(x, y) = frame.At(x + left, y + top);
			}
			bool read = DecodeBarcode(crop).text == "075992563420";
			if (read)
				cropReads++;
			else {
				fprintf(stderr, "    crop missed scale %.1f angle %.0f\n", scale,
					angle);
			}
		}
	}
	fprintf(stderr, "    small codes: halved frame read %d of %d, crop %d of %d\n",
		halvedReads, tries, cropReads, tries);
	CHECK_EQ(cropReads, tries);
}
