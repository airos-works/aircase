/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "Barcode.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <map>

namespace aircase {

namespace {

// Widths of the four elements of a digit, in modules. L codes start with a
// space; R codes have the same widths starting with a bar; G codes are the
// L codes reversed.
const int kDigitWidths[10][4] = {
	{ 3, 2, 1, 1 }, { 2, 2, 2, 1 }, { 2, 1, 2, 2 }, { 1, 4, 1, 1 },
	{ 1, 1, 3, 2 }, { 1, 2, 3, 1 }, { 1, 1, 1, 4 }, { 1, 3, 1, 2 },
	{ 1, 2, 1, 3 }, { 3, 1, 1, 2 }
};

// EAN-13: the first digit, from the L (0) / G (1) parity of the left six,
// first digit in the highest bit.
const int kFirstDigitParity[10] = {
	0x00, 0x0B, 0x0D, 0x0E, 0x13, 0x19, 0x1C, 0x15, 0x16, 0x1A
};

// UPC-E: number system 0 and 1 and the check digit, from the parity of the
// six digits (G = 1).
const int kUpcEParity[2][10] = {
	{ 0x38, 0x34, 0x32, 0x31, 0x2C, 0x26, 0x23, 0x2A, 0x29, 0x25 },
	{ 0x07, 0x0B, 0x0D, 0x0E, 0x13, 0x19, 0x1C, 0x15, 0x16, 0x1A }
};

// The sum of absolute differences, in modules, a digit may be off by.
const float kMaxDigitError = 1.9f;
// A guard bar may be this far from one module.
const float kGuardLow = 0.4f;
const float kGuardHigh = 1.9f;


struct Runs {
	std::vector<float> widths;
	bool firstDark = false;

	bool IsDark(size_t index) const
		{ return (index % 2 == 0) == firstDark; }
	size_t Size() const { return widths.size(); }
};


// Matches four widths against the digit patterns. `reversed` reads them as
// G codes. Returns the digit or -1, and the error.
int
MatchDigit(const float* widths, bool reversed, float& error)
{
	float total = widths[0] + widths[1] + widths[2] + widths[3];
	if (total <= 0)
		return -1;
	float scale = 7.0f / total;
	int best = -1;
	float bestError = 1e9f;
	for (int digit = 0; digit < 10; digit++) {
		float sum = 0;
		for (int i = 0; i < 4; i++) {
			int pattern = reversed ? kDigitWidths[digit][3 - i]
				: kDigitWidths[digit][i];
			sum += std::fabs(widths[i] * scale - pattern);
		}
		if (sum < bestError) {
			bestError = sum;
			best = digit;
		}
	}
	error = bestError;
	return bestError <= kMaxDigitError ? best : -1;
}


// Whether `count` runs from `start` are all about one module of `module`.
bool
IsGuard(const Runs& runs, size_t start, int count, float module)
{
	if (start + count > runs.Size())
		return false;
	for (int i = 0; i < count; i++) {
		float modules = runs.widths[start + i] / module;
		if (modules < kGuardLow || modules > kGuardHigh)
			return false;
	}
	return true;
}


bool
HasQuietZone(const Runs& runs, long index, float module)
{
	if (index < 0 || index >= (long)runs.Size())
		return false;
	return runs.widths[index] >= module * 3.0f;
}


struct Candidate {
	BarcodeFormat format = BarcodeFormat::None;
	std::string digits;
	float error = 0;	// mean digit error
};


// Reads `count` digits from runs[start...], tracking the module width as it
// goes. `leftHalf` digits may be L or G (parity bit set for G); right-half
// digits are R codes (same widths as L). Returns false on a bad digit.
bool
ReadDigits(const Runs& runs, size_t start, int count, bool allowG,
	float& module, std::string& digits, int& parity, float& errorSum)
{
	parity = 0;
	for (int d = 0; d < count; d++) {
		size_t at = start + d * 4;
		if (at + 4 > runs.Size())
			return false;
		const float* widths = &runs.widths[at];
		float total = widths[0] + widths[1] + widths[2] + widths[3];
		float modules = total / module;
		if (modules < 5.0f || modules > 9.5f)
			return false;
		float errorL = 0, errorG = 1e9f;
		int digitL = MatchDigit(widths, false, errorL);
		int digitG = allowG ? MatchDigit(widths, true, errorG) : -1;
		int digit;
		bool g = false;
		if (digitG >= 0 && (digitL < 0 || errorG < errorL)) {
			digit = digitG;
			g = true;
			errorSum += errorG;
		} else if (digitL >= 0) {
			digit = digitL;
			errorSum += errorL;
		} else
			return false;
		parity = (parity << 1) | (g ? 1 : 0);
		digits += (char)('0' + digit);
		// Follow perspective: blend in this digit's module width.
		module = module * 0.5f + (total / 7.0f) * 0.5f;
	}
	return true;
}


bool
TryEan13(const Runs& runs, size_t start, Candidate& candidate)
{
	// start: first bar of the start guard.
	if (start + 59 > runs.Size())
		return false;
	float module = (runs.widths[start] + runs.widths[start + 1]
		+ runs.widths[start + 2]) / 3.0f;
	if (!IsGuard(runs, start, 3, module) || !HasQuietZone(runs, (long)start - 1, module))
		return false;
	std::string left, right;
	int parity = 0, unused = 0;
	float errorSum = 0;
	if (!ReadDigits(runs, start + 3, 6, true, module, left, parity, errorSum))
		return false;
	if (!IsGuard(runs, start + 27, 5, module))
		return false;
	if (!ReadDigits(runs, start + 32, 6, false, module, right, unused, errorSum))
		return false;
	if (!IsGuard(runs, start + 56, 3, module))
		return false;
	if (start + 59 < runs.Size() && runs.widths[start + 59] < module * 2.0f)
		return false;
	int first = -1;
	for (int i = 0; i < 10; i++) {
		if (kFirstDigitParity[i] == parity) {
			first = i;
			break;
		}
	}
	if (first < 0)
		return false;
	std::string digits = std::string(1, (char)('0' + first)) + left + right;
	if (!CheckEan13(digits))
		return false;
	candidate.format = BarcodeFormat::EAN13;
	candidate.digits = digits;
	candidate.error = errorSum / 12.0f;
	return true;
}


bool
TryEan8(const Runs& runs, size_t start, Candidate& candidate)
{
	if (start + 43 > runs.Size())
		return false;
	float module = (runs.widths[start] + runs.widths[start + 1]
		+ runs.widths[start + 2]) / 3.0f;
	if (!IsGuard(runs, start, 3, module) || !HasQuietZone(runs, (long)start - 1, module))
		return false;
	std::string left, right;
	int parity = 0;
	float errorSum = 0;
	if (!ReadDigits(runs, start + 3, 4, false, module, left, parity, errorSum))
		return false;
	if (!IsGuard(runs, start + 19, 5, module))
		return false;
	if (!ReadDigits(runs, start + 24, 4, false, module, right, parity, errorSum))
		return false;
	if (!IsGuard(runs, start + 40, 3, module))
		return false;
	if (!HasQuietZone(runs, (long)start + 43, module))
		return false;
	std::string digits = left + right;
	if (!CheckEan8(digits))
		return false;
	candidate.format = BarcodeFormat::EAN8;
	candidate.digits = digits;
	candidate.error = errorSum / 8.0f;
	return true;
}


bool
TryUpcE(const Runs& runs, size_t start, Candidate& candidate)
{
	if (start + 33 > runs.Size())
		return false;
	float module = (runs.widths[start] + runs.widths[start + 1]
		+ runs.widths[start + 2]) / 3.0f;
	if (!IsGuard(runs, start, 3, module) || !HasQuietZone(runs, (long)start - 1, module))
		return false;
	std::string middle;
	int parity = 0;
	float errorSum = 0;
	if (!ReadDigits(runs, start + 3, 6, true, module, middle, parity, errorSum))
		return false;
	if (!IsGuard(runs, start + 27, 6, module))
		return false;
	if (!HasQuietZone(runs, (long)start + 33, module))
		return false;
	for (int system = 0; system < 2; system++) {
		for (int check = 0; check < 10; check++) {
			if (kUpcEParity[system][check] != parity)
				continue;
			std::string digits = std::string(1, (char)('0' + system)) + middle
				+ (char)('0' + check);
			if (ExpandUpcE(digits).empty())
				return false;
			candidate.format = BarcodeFormat::UPCE;
			candidate.digits = digits;
			candidate.error = errorSum / 6.0f;
			return true;
		}
	}
	return false;
}


bool
DecodeRuns(const Runs& runs, Candidate& candidate)
{
	for (size_t i = 1; i + 33 <= runs.Size(); i++) {
		if (!runs.IsDark(i))
			continue;
		if (TryEan13(runs, i, candidate) || TryEan8(runs, i, candidate)
			|| TryUpcE(runs, i, candidate))
			return true;
	}
	return false;
}


// Turns samples into runs with a threshold halfway between the local
// minimum and maximum over +-window, at sub-pixel precision.
void
MakeRuns(const std::vector<float>& s, int window, Runs& runs)
{
	size_t n = s.size();
	runs.widths.clear();
	if (n < 16)
		return;
	float globalMin = *std::min_element(s.begin(), s.end());
	float globalMax = *std::max_element(s.begin(), s.end());
	float globalMid = (globalMin + globalMax) * 0.5f;
	float minContrast = std::max(12.0f, (globalMax - globalMin) * 0.2f);

	std::vector<float> threshold(n);
	if (window <= 0) {
		std::fill(threshold.begin(), threshold.end(), globalMid);
	} else {
		// Sliding minimum and maximum with monotonic queues.
		std::deque<size_t> low, high;
		size_t next = 0;
		for (size_t i = 0; i < n; i++) {
			size_t end = std::min(n, i + window + 1);
			while (next < end) {
				while (!low.empty() && s[low.back()] >= s[next])
					low.pop_back();
				low.push_back(next);
				while (!high.empty() && s[high.back()] <= s[next])
					high.pop_back();
				high.push_back(next);
				next++;
			}
			size_t begin = i >= (size_t)window ? i - window : 0;
			while (low.front() < begin)
				low.pop_front();
			while (high.front() < begin)
				high.pop_front();
			float lo = s[low.front()], hi = s[high.front()];
			threshold[i] = hi - lo >= minContrast ? (lo + hi) * 0.5f : globalMid;
		}
	}

	bool dark = s[0] < threshold[0];
	runs.firstDark = dark;
	float last = 0;
	for (size_t i = 0; i + 1 < n; i++) {
		float a = s[i] - threshold[i];
		float b = s[i + 1] - threshold[i + 1];
		bool nextDark = b < 0;
		if (nextDark == dark)
			continue;
		float position = i + (a != b ? a / (a - b) : 0.5f);
		runs.widths.push_back(std::max(0.05f, position - last));
		last = position;
		dark = nextDark;
	}
	runs.widths.push_back(std::max(0.05f, (float)(n - 1) - last));
}


// Boosts thin bars that blur has washed out: s + amount * (s - blur(s)).
void
Sharpen(const std::vector<float>& in, int radius, float amount,
	std::vector<float>& out)
{
	size_t n = in.size();
	std::vector<float> blurred(in), temp(n);
	// Two box passes: close enough to a Gaussian.
	for (int pass = 0; pass < 2; pass++) {
		float sum = 0;
		int count = 0;
		size_t head = 0, tail = 0;
		for (size_t i = 0; i < n; i++) {
			size_t end = std::min(n, i + radius + 1);
			while (head < end) {
				sum += blurred[head++];
				count++;
			}
			size_t begin = i >= (size_t)radius ? i - radius : 0;
			while (tail < begin) {
				sum -= blurred[tail++];
				count--;
			}
			temp[i] = sum / count;
		}
		blurred.swap(temp);
	}
	out.resize(n);
	for (size_t i = 0; i < n; i++)
		out[i] = in[i] + amount * (in[i] - blurred[i]);
}


bool
DecodeRunsBothWays(Runs& runs, Candidate& candidate)
{
	if (DecodeRuns(runs, candidate))
		return true;
	// Upside down.
	std::reverse(runs.widths.begin(), runs.widths.end());
	runs.firstDark = runs.widths.size() % 2 == 1 ? runs.firstDark
		: !runs.firstDark;
	return DecodeRuns(runs, candidate);
}


bool
DecodeSamples(const std::vector<float>& samples, Candidate& candidate)
{
	// Light smoothing against sensor noise.
	std::vector<float> s(samples.size());
	for (size_t i = 0; i < samples.size(); i++) {
		float before = samples[i > 0 ? i - 1 : i];
		float after = samples[i + 1 < samples.size() ? i + 1 : i];
		s[i] = (before + 2 * samples[i] + after) * 0.25f;
	}
	Runs runs;
	for (int window : { 14, 28, 6, 0 }) {
		MakeRuns(s, window, runs);
		if (DecodeRunsBothWays(runs, candidate))
			return true;
	}
	// Soft focus: sharpen at a few scales and try again.
	std::vector<float> sharp;
	static const struct { int radius; float amount; } kSharpen[] = {
		{ 1, 1.5f }, { 2, 2.0f }, { 3, 2.5f }, { 5, 3.0f }
	};
	for (const auto& level : kSharpen) {
		Sharpen(s, level.radius, level.amount, sharp);
		for (int window : { 14, 28 }) {
			MakeRuns(sharp, window, runs);
			if (DecodeRunsBothWays(runs, candidate))
				return true;
		}
	}
	return false;
}


float
Sample(const GrayImage& image, float x, float y)
{
	int x0 = (int)x, y0 = (int)y;
	if (x0 < 0 || y0 < 0 || x0 + 1 >= image.width || y0 + 1 >= image.height)
		return image.At(std::clamp(x0, 0, image.width - 1),
			std::clamp(y0, 0, image.height - 1));
	float fx = x - x0, fy = y - y0;
	float a = image.At(x0, y0), b = image.At(x0 + 1, y0);
	float c = image.At(x0, y0 + 1), d = image.At(x0 + 1, y0 + 1);
	return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy;
}


void
SampleLine(const GrayImage& image, float x0, float y0, float dx, float dy,
	std::vector<float>& samples)
{
	samples.clear();
	// Walk back to the edge of the picture, then forward across it.
	float x = x0, y = y0;
	while (x - dx >= 0 && x - dx <= image.width - 1 && y - dy >= 0
		&& y - dy <= image.height - 1) {
		x -= dx;
		y -= dy;
	}
	while (x >= 0 && x <= image.width - 1 && y >= 0 && y <= image.height - 1) {
		samples.push_back(Sample(image, x, y));
		x += dx;
		y += dy;
	}
}


void
AddAngle(std::vector<float>& angles, float degrees)
{
	while (degrees < 0)
		degrees += 180;
	while (degrees >= 180)
		degrees -= 180;
	for (float existing : angles) {
		if (std::fabs(existing - degrees) < 0.5f)
			return;
	}
	angles.push_back(degrees);
}

}	// namespace


const char*
BarcodeFormatName(BarcodeFormat format)
{
	switch (format) {
		case BarcodeFormat::EAN13: return "EAN-13";
		case BarcodeFormat::UPCA: return "UPC-A";
		case BarcodeFormat::EAN8: return "EAN-8";
		case BarcodeFormat::UPCE: return "UPC-E";
		default: return "";
	}
}


std::string
BarcodeResult::Ean13() const
{
	switch (format) {
		case BarcodeFormat::EAN13: return text;
		case BarcodeFormat::UPCA: return "0" + text;
		case BarcodeFormat::UPCE:
		{
			std::string upca = ExpandUpcE(text);
			return upca.empty() ? std::string() : "0" + upca;
		}
		default: return std::string();
	}
}


std::string
BarcodeResult::UpcA() const
{
	switch (format) {
		case BarcodeFormat::UPCA: return text;
		case BarcodeFormat::EAN13:
			return text.size() == 13 && text[0] == '0' ? text.substr(1)
				: std::string();
		case BarcodeFormat::UPCE: return ExpandUpcE(text);
		default: return std::string();
	}
}


bool
BarcodeResult::IsIsbn() const
{
	return format == BarcodeFormat::EAN13
		&& (text.compare(0, 3, "978") == 0 || text.compare(0, 3, "979") == 0);
}


bool
DecodeScanline(const std::vector<float>& samples, BarcodeResult& result)
{
	Candidate candidate;
	if (!DecodeSamples(samples, candidate))
		return false;
	result.format = candidate.format;
	result.text = candidate.digits;
	if (result.format == BarcodeFormat::EAN13 && result.text[0] == '0') {
		result.format = BarcodeFormat::UPCA;
		result.text = result.text.substr(1);
	}
	result.lines = 1;
	result.quality = std::max(0.0, 1.0 - candidate.error / kMaxDigitError);
	return true;
}


std::vector<BarcodeResult>
DecodeBarcodes(const GrayImage& image, const BarcodeOptions& options)
{
	std::vector<BarcodeResult> found;
	if (image.width < 40 || image.height < 10)
		return found;
	std::vector<float> angles;
	for (int a = 0; a <= options.maxAngleDegrees; a += options.angleStepDegrees) {
		AddAngle(angles, (float)a);
		AddAngle(angles, (float)-a);
		AddAngle(angles, 90.0f + a);
		AddAngle(angles, 90.0f - a);
	}
	if (options.tryDiagonals) {
		AddAngle(angles, 45);
		AddAngle(angles, 135);
	}

	struct Tally {
		BarcodeResult result;
		double qualitySum = 0;
	};
	std::map<std::string, Tally> tallies;
	std::vector<float> samples;
	float cx = image.width * 0.5f, cy = image.height * 0.5f;
	float halfDiagonal = std::sqrt(cx * cx + cy * cy);
	for (float degrees : angles) {
		float radians = degrees * (float)M_PI / 180.0f;
		float dx = std::cos(radians), dy = std::sin(radians);
		// Normal to the scan direction.
		float nx = -dy, ny = dx;
		// Lines from the middle outwards, so a centred code is read first.
		int lines = options.linesPerAngle;
		for (int i = 0; i < lines; i++) {
			int k = (i + 1) / 2 * (i % 2 == 0 ? 1 : -1);
			float offset = k * (halfDiagonal * 1.6f / lines);
			float x = cx + nx * offset, y = cy + ny * offset;
			if (x < 0 || y < 0 || x > image.width - 1 || y > image.height - 1)
				continue;
			SampleLine(image, x, y, dx, dy, samples);
			if (samples.size() < 60)
				continue;
			BarcodeResult result;
			if (!DecodeScanline(samples, result))
				continue;
			Tally& tally = tallies[result.text];
			if (tally.result.lines == 0)
				tally.result = result;
			else
				tally.result.lines++;
			tally.qualitySum += result.quality;
		}
	}
	for (auto& entry : tallies) {
		BarcodeResult result = entry.second.result;
		result.quality = entry.second.qualitySum / result.lines;
		// The short codes have no middle guard or few digits to check: they
		// must be read more than once.
		int needed = options.minLines;
		if (result.format == BarcodeFormat::UPCE
			|| result.format == BarcodeFormat::EAN8)
			needed = std::max(needed, 2);
		if (result.lines >= needed)
			found.push_back(result);
	}
	std::sort(found.begin(), found.end(),
		[](const BarcodeResult& a, const BarcodeResult& b) {
			if (a.lines != b.lines)
				return a.lines > b.lines;
			return a.quality > b.quality;
		});
	return found;
}


BarcodeResult
DecodeBarcode(const GrayImage& image, const BarcodeOptions& options)
{
	std::vector<BarcodeResult> found = DecodeBarcodes(image, options);
	return found.empty() ? BarcodeResult() : found.front();
}


// #pragma mark - check digits


namespace {

bool
AllDigits(const std::string& text, size_t length)
{
	if (text.size() != length)
		return false;
	for (char c : text) {
		if (c < '0' || c > '9')
			return false;
	}
	return true;
}


// Weights 3,1,3,1... from the digit before the check digit backwards.
bool
CheckMod10(const std::string& digits)
{
	int sum = 0;
	int n = (int)digits.size();
	for (int i = n - 2, weight = 3; i >= 0; i--, weight = 4 - weight)
		sum += (digits[i] - '0') * weight;
	return (10 - sum % 10) % 10 == digits[n - 1] - '0';
}

}	// namespace


bool
CheckEan13(const std::string& digits)
{
	return AllDigits(digits, 13) && CheckMod10(digits);
}


bool
CheckEan8(const std::string& digits)
{
	return AllDigits(digits, 8) && CheckMod10(digits);
}


bool
CheckUpcA(const std::string& digits)
{
	return AllDigits(digits, 12) && CheckMod10(digits);
}


std::string
ExpandUpcE(const std::string& upce)
{
	if (!AllDigits(upce, 8) || (upce[0] != '0' && upce[0] != '1'))
		return std::string();
	const std::string d = upce.substr(1, 6);
	std::string body;
	switch (d[5]) {
		case '0': case '1': case '2':
			body = d.substr(0, 2) + d[5] + "0000" + d.substr(2, 3);
			break;
		case '3':
			body = d.substr(0, 3) + "00000" + d.substr(3, 2);
			break;
		case '4':
			body = d.substr(0, 4) + "00000" + d[4];
			break;
		default:
			body = d.substr(0, 5) + "0000" + d[5];
			break;
	}
	std::string upca = upce.substr(0, 1) + body + upce[7];
	return CheckUpcA(upca) ? upca : std::string();
}


std::string
IsbnTo10(const std::string& isbn13)
{
	if (!CheckEan13(isbn13) || isbn13.compare(0, 3, "978") != 0)
		return std::string();
	std::string body = isbn13.substr(3, 9);
	int sum = 0;
	for (int i = 0; i < 9; i++)
		sum += (body[i] - '0') * (10 - i);
	int check = (11 - sum % 11) % 11;
	return body + (check == 10 ? 'X' : (char)('0' + check));
}


std::string
NormalizeCode(const std::string& typed)
{
	std::string digits;
	for (char c : typed) {
		if (c >= '0' && c <= '9')
			digits += c;
		else if ((c == 'x' || c == 'X') && digits.size() == 9)
			digits += 'X';
	}
	if (digits.size() == 10) {
		// ISBN-10: check it, then make it an EAN-13.
		int sum = 0;
		for (int i = 0; i < 10; i++) {
			int value = digits[i] == 'X' ? 10 : digits[i] - '0';
			if (digits[i] == 'X' && i != 9)
				return std::string();
			sum += value * (10 - i);
		}
		if (sum % 11 != 0)
			return std::string();
		std::string ean = "978" + digits.substr(0, 9);
		int total = 0;
		for (int i = 0; i < 12; i++)
			total += (ean[i] - '0') * (i % 2 == 0 ? 1 : 3);
		ean += (char)('0' + (10 - total % 10) % 10);
		return ean;
	}
	if (digits.find('X') != std::string::npos)
		return std::string();
	if (CheckEan13(digits) || CheckUpcA(digits) || CheckEan8(digits))
		return digits;
	if (digits.size() == 8 && !ExpandUpcE(digits).empty())
		return ExpandUpcE(digits);
	return std::string();
}


// #pragma mark - rendering


namespace {

void
AppendModules(std::vector<bool>& modules, const int* widths, bool startDark,
	bool reversed)
{
	bool dark = startDark;
	for (int i = 0; i < 4; i++) {
		int width = reversed ? widths[3 - i] : widths[i];
		for (int m = 0; m < width; m++)
			modules.push_back(dark);
		dark = !dark;
	}
}


void
AppendGuard(std::vector<bool>& modules, const char* pattern)
{
	for (const char* p = pattern; *p != '\0'; p++)
		modules.push_back(*p == '1');
}

}	// namespace


bool
RenderBarcode(BarcodeFormat format, const std::string& digits, int moduleWidth,
	int height, GrayImage& out)
{
	std::vector<bool> modules;
	std::string code = digits;
	if (format == BarcodeFormat::UPCA) {
		if (!CheckUpcA(code))
			return false;
		code = "0" + code;
		format = BarcodeFormat::EAN13;
	}
	if (format == BarcodeFormat::EAN13) {
		if (!CheckEan13(code))
			return false;
		int parity = kFirstDigitParity[code[0] - '0'];
		AppendGuard(modules, "101");
		for (int i = 0; i < 6; i++) {
			bool g = (parity >> (5 - i)) & 1;
			AppendModules(modules, kDigitWidths[code[1 + i] - '0'], false, g);
		}
		AppendGuard(modules, "01010");
		for (int i = 0; i < 6; i++)
			AppendModules(modules, kDigitWidths[code[7 + i] - '0'], true, false);
		AppendGuard(modules, "101");
	} else if (format == BarcodeFormat::EAN8) {
		if (!CheckEan8(code))
			return false;
		AppendGuard(modules, "101");
		for (int i = 0; i < 4; i++)
			AppendModules(modules, kDigitWidths[code[i] - '0'], false, false);
		AppendGuard(modules, "01010");
		for (int i = 0; i < 4; i++)
			AppendModules(modules, kDigitWidths[code[4 + i] - '0'], true, false);
		AppendGuard(modules, "101");
	} else if (format == BarcodeFormat::UPCE) {
		if (ExpandUpcE(code).empty())
			return false;
		int parity = kUpcEParity[code[0] - '0'][code[7] - '0'];
		AppendGuard(modules, "101");
		for (int i = 0; i < 6; i++) {
			bool g = (parity >> (5 - i)) & 1;
			AppendModules(modules, kDigitWidths[code[1 + i] - '0'], false, g);
		}
		AppendGuard(modules, "010101");
	} else
		return false;

	const int quiet = 11;
	int width = (int)(modules.size() + 2 * quiet) * moduleWidth;
	out.SetSize(width, height);
	std::fill(out.pixels.begin(), out.pixels.end(), 255);
	for (size_t m = 0; m < modules.size(); m++) {
		if (!modules[m])
			continue;
		for (int y = 0; y < height; y++) {
			for (int x = 0; x < moduleWidth; x++)
				out.At((int)(quiet + m) * moduleWidth + x, y) = 0;
		}
	}
	return true;
}

}	// namespace aircase
