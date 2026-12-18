/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
// Reads the product barcodes printed on records, CDs, tapes, MiniDiscs and
// books: EAN-13 (and ISBN, which is EAN-13 starting 978 or 979), UPC-A,
// EAN-8 and UPC-E.
//
// The decoder samples the picture along many parallel scan lines at a set
// of angles (so a tilted or upright item still reads), turns each line into
// bar and space widths with a local threshold at sub-pixel precision, and
// matches the widths against the symbologies' digit patterns, digit by
// digit, with each digit's own module width (so perspective does not
// matter much). A code must pass its check digit; codes found on several
// lines win over those found once.
#pragma once

#include <string>
#include <vector>

#include "ImageTools.h"

namespace aircase {

enum class BarcodeFormat {
	None = 0,
	EAN13,
	UPCA,
	EAN8,
	UPCE
};

const char* BarcodeFormatName(BarcodeFormat format);

struct BarcodeResult {
	BarcodeFormat format = BarcodeFormat::None;
	std::string text;			// the digits; UPC-A as 12, UPC-E as 8 digits
	int lines = 0;				// scan lines that read it
	double quality = 0;			// 0..1, how well the widths matched

	bool IsValid() const { return format != BarcodeFormat::None; }
	// The code as 13 digits (EAN-13; UPC-A gets a leading 0, UPC-E is
	// expanded first). Empty for EAN-8.
	std::string Ean13() const;
	// The 12-digit UPC-A form, or "" when it is not one.
	std::string UpcA() const;
	bool IsIsbn() const;		// EAN-13 starting 978 or 979
};

struct BarcodeOptions {
	int angleStepDegrees = 8;	// scan angles around horizontal and vertical
	int maxAngleDegrees = 32;	// how far from them to try
	int linesPerAngle = 28;
	bool tryDiagonals = true;	// also 45 and 135 degrees
	int minLines = 1;			// lines that must agree
};

// The best code in the picture, if any.
BarcodeResult DecodeBarcode(const GrayImage& image,
	const BarcodeOptions& options = BarcodeOptions());

// Every code found, most often read first.
std::vector<BarcodeResult> DecodeBarcodes(const GrayImage& image,
	const BarcodeOptions& options = BarcodeOptions());

// Decodes one line of samples (exposed for tests).
bool DecodeScanline(const std::vector<float>& samples, BarcodeResult& result);

// Check digits.
bool CheckEan13(const std::string& digits);
bool CheckEan8(const std::string& digits);
bool CheckUpcA(const std::string& digits);
// UPC-E (8 digits, number system 0 or 1) to UPC-A (12 digits); "" if invalid.
std::string ExpandUpcE(const std::string& upce);
// ISBN-13 to ISBN-10 ("" for 979 numbers, which have none).
std::string IsbnTo10(const std::string& isbn13);
// Accepts what a user types (spaces, dashes, ISBN-10 with X) and gives the
// digits to look up: EAN-13 for ISBN-10s, the digits otherwise; "" when it
// is not a valid code.
std::string NormalizeCode(const std::string& typed);

// Draws a code as black and white modules (for tests and for the test
// camera): `moduleWidth` pixels a module, `height` pixels high, with quiet
// zones. Returns false when the digits are not a valid code of the format.
bool RenderBarcode(BarcodeFormat format, const std::string& digits,
	int moduleWidth, int height, GrayImage& out);

}	// namespace aircase
