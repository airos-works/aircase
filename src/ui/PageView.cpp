/*
 * Copyright 2026, air/OS contributors.
 * Distributed under the terms of the MIT License.
 */
#include "PageView.h"

#include <Catalog.h>
#include <Cursor.h>
#include <DateFormat.h>
#include <GradientLinear.h>
#include <MenuField.h>
#include <MenuItem.h>
#include <PopUpMenu.h>
#include <Region.h>
#include <Shape.h>
#include <TextControl.h>
#include <TextView.h>
#include <TimeFormat.h>
#include <Url.h>
#include <Window.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>

#include "App.h"
#include "Cases.h"
#include "ImageCache.h"
#include "Messages.h"
#include "Skin.h"
#include "Touch.h"
#include "core/Barcode.h"

#undef B_TRANSLATION_CONTEXT
#define B_TRANSLATION_CONTEXT "Pages"

namespace aircase {

using skin::S;

namespace {

enum {
	kMsgFieldEdited = 'fled',	// "field"
	kMsgTypeChosen = 'tych',	// "type": string key
	kMsgConditionChosen = 'cnch',	// "condition"
	kMsgNotesTimer = 'ntim',
};

const char* kConditions[] = { "Mint", "Near mint", "Very good plus",
	"Very good", "Good", "Fair", "Poor", nullptr };

const rgb_color kInk = { 52, 40, 30, 255 };
const rgb_color kSoftInk = { 110, 92, 74, 255 };
const rgb_color kLink = { 30, 80, 150, 255 };


float
Base()
{
	return be_plain_font->Size();
}


font_height
Metrics(const BFont& font)
{
	font_height metrics;
	font.GetHeight(&metrics);
	return metrics;
}


float
LineHeight(const BFont& font, float spacing = 1.2f)
{
	font_height m = Metrics(font);
	return ceilf((m.ascent + m.descent + m.leading) * spacing);
}


// Draws text centred on `centerX`, wrapped to `width`; returns y below.
float
DrawCentered(BView* view, const char* text, float centerX, float width,
	float y, int maxLines)
{
	BFont font;
	view->GetFont(&font);
	BString* lines = new BString[maxLines];
	int count = skin::WrapText(font, text, width, maxLines, lines);
	font_height m = Metrics(font);
	float lineHeight = LineHeight(font, 1.12f);
	for (int i = 0; i < count; i++) {
		float w = font.StringWidth(lines[i].String());
		view->DrawString(lines[i].String(), BPoint(centerX - w / 2, y + m.ascent));
		y += lineHeight;
	}
	delete[] lines;
	return y;
}


std::string
CountryName(const std::string& code)
{
	static const std::map<std::string, std::string> kNames = {
		{ "XE", "Europe" }, { "XW", "Worldwide" }, { "XU", "Unknown" },
		{ "GB", "United Kingdom" }, { "US", "United States" },
		{ "DE", "Germany" }, { "FR", "France" }, { "JP", "Japan" },
		{ "AU", "Australia" }, { "NZ", "New Zealand" }, { "CA", "Canada" },
		{ "IT", "Italy" }, { "ES", "Spain" }, { "NL", "Netherlands" },
		{ "SE", "Sweden" }, { "NO", "Norway" }, { "DK", "Denmark" },
		{ "FI", "Finland" }, { "BE", "Belgium" }, { "AT", "Austria" },
		{ "CH", "Switzerland" }, { "IE", "Ireland" }, { "BR", "Brazil" },
		{ "MX", "Mexico" }, { "AR", "Argentina" }, { "KR", "South Korea" },
		{ "TW", "Taiwan" }, { "HK", "Hong Kong" }, { "CN", "China" },
		{ "RU", "Russia" }, { "SU", "Soviet Union" }, { "PL", "Poland" },
		{ "CZ", "Czechia" }, { "PT", "Portugal" }, { "GR", "Greece" },
		{ "ZA", "South Africa" }, { "IN", "India" }, { "IL", "Israel" },
		{ "YU", "Yugoslavia" }, { "XG", "East Germany" },
	};
	auto found = kNames.find(code);
	return found != kNames.end() ? found->second : code;
}


// "Side A" for vinyl and tape positions like A1, B3.
std::string
SideOf(const std::string& position)
{
	size_t letters = 0;
	while (letters < position.size() && isalpha((unsigned char)position[letters]))
		letters++;
	if (letters == 0 || letters > 2 || letters == position.size())
		return std::string();
	return position.substr(0, letters);
}


// "today at 21:40", "yesterday", "on Tuesday", "on 3 December 2026".
BString
PlayedWhen(time_t when, time_t now)
{
	struct tm today;
	localtime_r(&now, &today);
	today.tm_hour = today.tm_min = today.tm_sec = 0;
	time_t midnight = mktime(&today);
	BString text;
	if (when >= midnight) {
		BString time;
		BTimeFormat().Format(time, when, B_SHORT_TIME_FORMAT);
		text = B_TRANSLATE("today at %time%");
		text.ReplaceFirst("%time%", time);
	} else if (when >= midnight - 24 * 3600)
		text = B_TRANSLATE("yesterday");
	else {
		BString date;
		if (when >= midnight - 6 * 24 * 3600) {
			struct tm local;
			localtime_r(&when, &local);
			char day[32];
			strftime(day, sizeof(day), "%A", &local);
			date = day;
		} else
			BDateFormat().Format(date, when, B_LONG_DATE_FORMAT);
		text = B_TRANSLATE("on %date%");
		text.ReplaceFirst("%date%", date);
	}
	return text;
}


void
DrawStar(BView* view, BPoint center, float radius, bool filled)
{
	BPoint points[10];
	for (int i = 0; i < 10; i++) {
		float angle = (float)M_PI * (i / 5.0f) - (float)M_PI / 2;
		float r = i % 2 == 0 ? radius : radius * 0.45f;
		points[i] = center + BPoint(cosf(angle) * r, sinf(angle) * r);
	}
	if (filled) {
		view->SetHighColor(make_color(214, 150, 30));
		view->FillPolygon(points, 10);
	}
	view->SetHighColor(make_color(150, 100, 30));
	view->StrokePolygon(points, 10);
}


void
DrawHeart(BView* view, BPoint center, float size, bool filled)
{
	BPoint points[] = {
		center + BPoint(0, size * 0.85f),
		center + BPoint(-size * 0.9f, -size * 0.05f),
		center + BPoint(-size * 0.75f, -size * 0.6f),
		center + BPoint(-size * 0.3f, -size * 0.75f),
		center + BPoint(0, -size * 0.35f),
		center + BPoint(size * 0.3f, -size * 0.75f),
		center + BPoint(size * 0.75f, -size * 0.6f),
		center + BPoint(size * 0.9f, -size * 0.05f),
	};
	if (filled) {
		view->SetHighColor(make_color(196, 40, 50));
		view->FillPolygon(points, 8);
	}
	view->SetHighColor(make_color(150, 40, 40));
	view->StrokePolygon(points, 8);
}

}	// namespace


PageView::PageView(App& app, PageSide side, const MediaItem& item,
	BBitmap* cover)
	:
	BView(side == PageSide::Left ? "left page" : "right page",
		B_WILL_DRAW | B_FRAME_EVENTS),
	fApp(app),
	fSide(side),
	fCover(nullptr),
	fTab(kTabTracks),
	fScroll(0),
	fContentHeight(0),
	fRecordHits(false),
	fTurnPage(-1),
	fSwipeX(0),
	fSwipeY(0),
	fMouseDown(false),
	fDragging(false),
	fDownScroll(0),
	fTypeMenu(nullptr),
	fTypeField(nullptr),
	fConditionMenu(nullptr),
	fConditionField(nullptr),
	fLocation(nullptr),
	fAcquired(nullptr),
	fPrice(nullptr),
	fTags(nullptr),
	fNotes(nullptr),
	fNotesFrame(nullptr)
{
	SetViewColor(B_TRANSPARENT_COLOR);
	SetItem(item, cover);
}


PageView::~PageView()
{
}


void
PageView::SetItem(const MediaItem& item, BBitmap* cover)
{
	fItem = item;
	SetCover(cover);
	_SyncControls();
	Invalidate();
}


void
PageView::SetCover(BBitmap* cover)
{
	fCover = cover;
	rgb_color average = skin::AverageColor(cover);
	// A deep version of the cover's colour for bands and rules.
	float luma = (average.red * 0.3f + average.green * 0.59f
		+ average.blue * 0.11f) / 255;
	fAccent = skin::Shade(average, luma > 0.5f ? 0.55f : 0.9f);
	if (luma < 0.12f)
		fAccent = make_color(70, 62, 56);
	Invalidate();
}


void
PageView::ImageLoaded(const std::string& path)
{
	for (const Person& person : fItem.creators) {
		if (fApp.GetLibrary().PathFor(person.imageFile) == path)
			Invalidate();
	}
}


void
PageView::SetTab(int32 tab)
{
	if (fSide != PageSide::Right || tab < 0 || tab >= kTabCount || tab == fTab)
		return;
	fTab = tab;
	fScroll = 0;
	if (Window() != nullptr) {
		if (fTab == kTabNotes)
			_BuildControls();
		else
			_RemoveControls();
	}
	Invalidate();
}


void
PageView::ScrollBy(float delta)
{
	BRect frame = _ContentFrame(Bounds());
	float maximum = std::max(0.0f, fContentHeight - frame.Height() + S(20));
	float next = std::clamp(fScroll + delta, 0.0f, maximum);
	if (next == fScroll)
		return;
	fScroll = next;
	_LayoutControls();
	Invalidate();
}


BRect
PageView::_ContentFrame(BRect bounds) const
{
	BRect frame = bounds;
	float margin = std::max(S(18), floorf(bounds.Width() * 0.07f));
	frame.left += margin + (fSide == PageSide::Right ? S(6) : 0);
	frame.right -= margin + (fSide == PageSide::Left ? S(6) : 0);
	frame.top += fSide == PageSide::Right ? BandHeight() + S(12) : S(16);
	frame.bottom -= S(14);
	// The turn button sits below the text.
	if (!fTurnLabel.empty())
		frame.bottom -= touch::Target() + S(10);
	return frame;
}


void
PageView::DrawPaperSurface(BView* target, BRect bounds, PageSide side,
	MediaType type)
{
	skin::FillTiled(target, bounds, skin::Paper(), BPoint(0, 0));
	target->PushState();
	target->SetDrawingMode(B_OP_ALPHA);
	target->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	// Each kind of item has its own stock: a record's gatefold is matte
	// card, a CD booklet bright, a cassette's J-card slightly blue.
	rgb_color tint = make_color(0, 0, 0, 0);
	switch (type) {
		case MediaType::Vinyl: tint = make_color(150, 130, 100, 30); break;
		case MediaType::CD: tint = make_color(255, 255, 255, 60); break;
		case MediaType::Tape: tint = make_color(200, 215, 235, 50); break;
		case MediaType::MiniDisc: tint = make_color(225, 230, 240, 50); break;
		default: break;
	}
	if (tint.alpha > 0) {
		target->SetHighColor(tint);
		target->FillRect(bounds);
	}
	// The gutter: darker towards the spine.
	float gutter = bounds.Width() * 0.12f;
	BRect shade = side == PageSide::Left
		? BRect(bounds.right - gutter, bounds.top, bounds.right, bounds.bottom)
		: BRect(bounds.left, bounds.top, bounds.left + gutter, bounds.bottom);
	BGradientLinear gradient(side == PageSide::Left ? shade.RightTop() : shade.LeftTop(),
		side == PageSide::Left ? shade.LeftTop() : shade.RightTop());
	gradient.AddColor(make_color(60, 40, 20, 90), 0);
	gradient.AddColor(make_color(60, 40, 20, 20), 70);
	gradient.AddColor(make_color(60, 40, 20, 0), 255);
	target->FillRect(shade, gradient);
	target->PopState();
}


float
PageView::BandHeight()
{
	return skin::TouchSize(S(32)) + S(8);
}


void
PageView::DrawPaper(BView* target, BRect bounds, PageSide side, MediaType type,
	rgb_color accent)
{
	DrawPaperSurface(target, bounds, side, type);
	target->PushState();
	target->SetDrawingMode(B_OP_ALPHA);
	target->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
	// Outer edge: a hint of the page block.
	target->SetHighColor(make_color(150, 130, 100, 120));
	if (side == PageSide::Left)
		target->StrokeLine(bounds.LeftTop(), bounds.LeftBottom());
	else
		target->StrokeLine(bounds.RightTop(), bounds.RightBottom());
	target->StrokeLine(bounds.LeftBottom(), bounds.RightBottom());
	if (side == PageSide::Right) {
		// The band the tabs stand in: the cover's colour, lit from above,
		// with a fine dark edge the open tab cuts through.
		BRect band(bounds.left, bounds.top, bounds.right,
			bounds.top + BandHeight() - 1);
		target->SetHighColor(skin::WithAlpha(accent, 235));
		target->FillRect(band);
		BGradientLinear sheen(band.LeftTop(), band.LeftBottom());
		sheen.AddColor(make_color(255, 255, 255, 46), 0);
		sheen.AddColor(make_color(255, 255, 255, 0), 120);
		sheen.AddColor(make_color(0, 0, 0, 50), 255);
		target->FillRect(band, sheen);
		target->SetHighColor(make_color(0, 0, 0, 70));
		target->StrokeLine(band.LeftBottom(), band.RightBottom());
	}
	target->PopState();
}


void
PageView::DrawContent(BView* target, BRect bounds)
{
	bool live = target == this;
	fRecordHits = live;
	if (live)
		fHits.clear();
	target->PushState();
	DrawPaper(target, bounds, fSide, fItem.type, fAccent);

	BRect frame = _ContentFrame(bounds);
	target->PushState();
	BRegion clip(frame.InsetByCopy(0, -S(8)));
	target->ConstrainClippingRegion(&clip);
	float top = frame.top - fScroll;
	float bottom;
	if (fSide == PageSide::Left)
		bottom = _DrawLeft(target, frame, top);
	else if (fTab == kTabTracks)
		bottom = _DrawTracks(target, frame, top);
	else if (fTab == kTabDetails)
		bottom = _DrawDetails(target, frame, top);
	else
		bottom = _DrawNotes(target, frame, top);
	fContentHeight = bottom - top;
	target->PopState();

	if (fSide == PageSide::Right)
		_DrawTabs(target, bounds);

	if (!fTurnLabel.empty()) {
		// In the page's outer corner: forward on the left page, back on the
		// right one.
		float height = touch::Target();
		BFont font(be_bold_font);
		font.SetSize(be_plain_font->Size() * 0.95f);
		float width = std::max(height * 1.6f,
			font.StringWidth(fTurnLabel.c_str()) + S(34));
		float y = bounds.bottom - S(12) - height;
		float x = fSide == PageSide::Left ? bounds.right - S(14) - width
			: bounds.left + S(14);
		BRect button(floorf(x), floorf(y), floorf(x + width), floorf(y + height));
		skin::DrawLeatherButton(target, button, fTurnLabel.c_str(), false, false);
		if (fRecordHits) {
			int32 page = fTurnPage;
			fHits.push_back({ button, [this, page]() {
				BMessage turn(kMsgTurnPage);
				turn.AddInt32("page", page);
				Window()->PostMessage(&turn, Parent());
			} });
		}
	}

	// A small scroll hint when there is more below.
	if (fContentHeight > frame.Height() + S(20)) {
		float maximum = fContentHeight - frame.Height() + S(20);
		float barHeight = std::max(S(24), frame.Height() * frame.Height()
			/ fContentHeight);
		float barTop = frame.top + (frame.Height() - barHeight) * (fScroll / maximum);
		target->SetDrawingMode(B_OP_ALPHA);
		target->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
		target->SetHighColor(make_color(90, 70, 50, 90));
		float x = fSide == PageSide::Left ? bounds.left + S(5) : bounds.right - S(8);
		target->FillRoundRect(BRect(x, barTop, x + S(3), barTop + barHeight),
			S(1.5f), S(1.5f));
	}
	target->PopState();
	fRecordHits = false;
}


float
PageView::_Heading(BView* target, const char* text, BRect frame, float y)
{
	BFont font(be_bold_font);
	font.SetSize(Base() * 0.78f);
	target->SetFont(&font);
	target->SetHighColor(skin::Mix(fAccent, kSoftInk, 0.4f));
	BString upper(text);
	upper.ToUpper();
	font_height m = Metrics(font);
	y += S(14);
	target->DrawString(upper.String(), BPoint(frame.left, y + m.ascent));
	float width = font.StringWidth(upper.String());
	float lineY = y + m.ascent * 0.6f;
	target->SetHighColor(skin::WithAlpha(skin::Mix(fAccent, kSoftInk, 0.4f), 120));
	target->SetDrawingMode(B_OP_ALPHA);
	if (frame.left + width + S(8) < frame.right)
		target->StrokeLine(BPoint(frame.left + width + S(8), lineY),
			BPoint(frame.right, lineY));
	target->SetDrawingMode(B_OP_COPY);
	return y + LineHeight(font) + S(4);
}


void
PageView::_AddLink(BRect rect, const std::string& url)
{
	if (!fRecordHits || url.empty())
		return;
	fHits.push_back({ rect, [url]() {
		BUrl link(url.c_str(), true);
		link.OpenWithPreferredApplication(false);
	} });
}


float
PageView::_DrawLeft(BView* target, BRect frame, float y)
{
	float centerX = (frame.left + frame.right) / 2;
	float width = frame.Width();

	// The cover, large.
	BSize shelfSize = cases::ShelfSize(fItem.type, fCover);
	float aspect = shelfSize.height / shelfSize.width;
	float coverWidth = std::min(width * 0.68f, frame.Height() * 0.46f / aspect);
	if (fItem.type == MediaType::Book || fItem.type == MediaType::Tape)
		coverWidth = std::min(width * 0.5f, frame.Height() * 0.5f / aspect);
	BRect cover(floorf(centerX - coverWidth / 2), y + S(8),
		floorf(centerX + coverWidth / 2), floorf(y + S(8) + coverWidth * aspect));
	cases::DrawItem(target, cover, fItem.type, fCover, false);
	y = cover.bottom + S(16);

	BFont title = skin::SerifFont(Base() * 1.55f, B_BOLD_FACE);
	target->SetFont(&title);
	target->SetHighColor(kInk);
	y = DrawCentered(target, fItem.title.c_str(), centerX, width, y, 3);

	BFont creator = skin::SerifFont(Base() * 1.12f, B_ITALIC_FACE);
	target->SetFont(&creator);
	target->SetHighColor(kSoftInk);
	if (!fItem.creator.empty())
		y = DrawCentered(target, fItem.creator.c_str(), centerX, width, y + S(2), 2);

	// "12" Vinyl · 1973 · Harvest"
	BString meta;
	auto add = [&meta](const std::string& part) {
		if (part.empty())
			return;
		if (meta.Length() > 0)
			meta << "  \xc2\xb7  ";
		meta << part.c_str();
	};
	add(fItem.format.empty() ? MediaTypeName(fItem.type) : fItem.format);
	if (fItem.Year() > 0)
		add(std::to_string(fItem.Year()));
	add(fItem.label);
	BFont small(be_plain_font);
	small.SetSize(Base() * 0.85f);
	target->SetFont(&small);
	target->SetHighColor(kSoftInk);
	y = DrawCentered(target, meta.String(), centerX, width, y + S(6), 2);

	// Rating, if given.
	if (fItem.user.rating > 0 || fItem.user.favorite) {
		float starSize = S(6);
		float total = fItem.user.rating * starSize * 2.6f
			+ (fItem.user.favorite ? starSize * 3 : 0);
		float x = centerX - total / 2 + starSize;
		for (int i = 0; i < fItem.user.rating; i++, x += starSize * 2.6f)
			DrawStar(target, BPoint(x, y + S(10)), starSize, true);
		if (fItem.user.favorite)
			DrawHeart(target, BPoint(x + starSize * 0.4f, y + S(10)), starSize, true);
		y += S(22);
	}

	y = _DrawPlayed(target, frame, y);

	// Who made it.
	if (!fItem.creators.empty()) {
		const char* heading = fItem.type == MediaType::Book
			? (fItem.creators.size() > 1 ? B_TRANSLATE("About the authors")
				: B_TRANSLATE("About the author"))
			: (fItem.creators.size() > 1 ? B_TRANSLATE("About the artists")
				: B_TRANSLATE("About the artist"));
		y = _Heading(target, heading, frame, y + S(4));
	}
	for (const Person& person : fItem.creators) {
		float photoSize = std::min(S(92), width * 0.3f);
		BBitmap* photo = person.imageFile.empty() ? nullptr
			: fApp.Images().Get(fApp.GetLibrary().PathFor(person.imageFile));
		float textLeft = frame.left;
		float blockTop = y;
		if (photo != nullptr) {
			// A photo print with a white border.
			BRect bounds = photo->Bounds();
			float photoAspect = (bounds.Height() + 1) / (bounds.Width() + 1);
			photoAspect = std::clamp(photoAspect, 0.7f, 1.4f);
			BRect print(frame.left, y, frame.left + photoSize,
				y + photoSize * photoAspect);
			BRect border = print.InsetByCopy(-S(4), -S(4));
			skin::DrawSoftShadow(target, border, 1, S(3), 90, BPoint(S(1), S(2)));
			target->SetHighColor(make_color(252, 252, 248));
			target->FillRect(border);
			cases::DrawCover(target, photo, print);
			textLeft = border.right + S(12);
			blockTop = border.bottom + S(8);
		}
		BFont name = skin::SerifFont(Base() * 1.15f, B_BOLD_FACE);
		target->SetFont(&name);
		target->SetHighColor(kInk);
		font_height nm = Metrics(name);
		float ny = y + nm.ascent;
		BString nameText(person.name.c_str());
		name.TruncateString(&nameText, B_TRUNCATE_END, frame.right - textLeft);
		target->DrawString(nameText.String(), BPoint(textLeft, ny));
		ny += LineHeight(name, 1.0f);
		BFont detail(be_plain_font);
		detail.SetSize(Base() * 0.82f);
		target->SetFont(&detail);
		target->SetHighColor(kSoftInk);
		BString facts;
		if (!person.kind.empty() && person.kind != "Person" && person.kind != "Author")
			facts << person.kind.c_str();
		if (!person.lifeSpan.empty()) {
			if (facts.Length() > 0)
				facts << " \xc2\xb7 ";
			facts << person.lifeSpan.c_str();
		}
		if (!person.area.empty()) {
			if (facts.Length() > 0)
				facts << " \xc2\xb7 ";
			facts << person.area.c_str();
		}
		if (facts.Length() > 0) {
			ny = skin::DrawWrapped(target, facts.String(),
				BRect(textLeft, ny - Metrics(detail).ascent + S(2), frame.right,
					ny + 200), 3) + Metrics(detail).ascent;
		}
		y = std::max(blockTop, ny + S(4));
		if (!person.summary.empty()) {
			BFont body = skin::SerifFont(Base() * 0.98f);
			target->SetFont(&body);
			target->SetHighColor(kInk);
			y = skin::DrawWrapped(target, person.summary.c_str(),
				BRect(frame.left, y + S(4), frame.right, y + 100000), 60, 1.25f);
		} else {
			target->SetHighColor(kSoftInk);
			y = skin::DrawWrapped(target, B_TRANSLATE("No biography was found."),
				BRect(frame.left, y + S(4), frame.right, y + 1000), 2);
		}
		if (!person.pageUrl.empty()) {
			BFont link(be_plain_font);
			link.SetSize(Base() * 0.85f);
			target->SetFont(&link);
			target->SetHighColor(kLink);
			BString text(person.summarySource == "Wikipedia"
				? B_TRANSLATE("Read more on Wikipedia")
				: B_TRANSLATE("More about them"));
			text << " \xe2\x80\xba";
			font_height lm = Metrics(link);
			float ly = y + S(6) + lm.ascent;
			target->DrawString(text.String(), BPoint(frame.left, ly));
			_AddLink(BRect(frame.left, ly - lm.ascent, frame.left
				+ link.StringWidth(text.String()), ly + lm.descent), person.pageUrl);
			y = ly + lm.descent + S(10);
		}
		y += S(6);
	}
	if (fItem.creators.empty() && fItem.source == "manual") {
		BFont body = skin::SerifFont(Base() * 0.95f, B_ITALIC_FACE);
		target->SetFont(&body);
		target->SetHighColor(kSoftInk);
		y = skin::DrawWrapped(target, B_TRANSLATE("You entered this item by hand."),
			BRect(frame.left, y + S(10), frame.right, y + 1000), 2);
	}
	return y + S(10);
}


float
PageView::_DrawPlayed(BView* target, BRect frame, float y)
{
	// When it was last listened to (or read), and a button that says it
	// was just now. A mark made in the last ten minutes can be taken back.
	bool book = fItem.type == MediaType::Book;
	float centerX = (frame.left + frame.right) / 2;
	time_t now = time(nullptr);
	time_t last = (time_t)fItem.user.LastPlayed();
	BString status;
	if (last == 0)
		status = book ? B_TRANSLATE("Not read yet") : B_TRANSLATE("Not listened to yet");
	else {
		status = book ? B_TRANSLATE("Last read %when%")
			: B_TRANSLATE("Last listened to %when%");
		status.ReplaceFirst("%when%", PlayedWhen(last, now));
		size_t count = fItem.user.played.size();
		if (count > 1) {
			BString times(B_TRANSLATE("%count% times"));
			times.ReplaceFirst("%count%", std::to_string(count).c_str());
			status << "  \xc2\xb7  " << times;
		}
	}
	BFont note = skin::SerifFont(Base() * 0.92f, B_ITALIC_FACE);
	target->SetFont(&note);
	target->SetHighColor(kSoftInk);
	y = DrawCentered(target, status.String(), centerX, frame.Width(), y + S(4), 2);

	const char* label = book ? B_TRANSLATE("Mark as read")
		: B_TRANSLATE("Mark as listened");
	BFont buttonFont(be_bold_font);
	buttonFont.SetSize(be_plain_font->Size() * 0.95f);
	float buttonWidth = std::min(frame.Width(), std::max(skin::TouchSize(0) * 2,
		buttonFont.StringWidth(label) + S(32)));
	float buttonHeight = skin::TouchSize(S(26));
	bool canUndo = last != 0 && now - last < 600;
	BFont link(be_plain_font);
	link.SetSize(Base() * 0.85f);
	const char* undo = B_TRANSLATE("Undo");
	float undoWidth = canUndo ? std::max(skin::TouchSize(0),
		link.StringWidth(undo) + S(14)) : 0;
	float left = floorf(centerX - (buttonWidth + undoWidth) / 2);
	BRect button(left, y + S(6), left + buttonWidth, y + S(6) + buttonHeight);
	skin::DrawLeatherButton(target, button, label, false, false);
	if (fRecordHits) {
		fHits.push_back({ button, [this]() {
			fItem.user.played.push_back((int64_t)time(nullptr));
			_EditField("played", "now");
			Invalidate();
		} });
	}
	if (canUndo) {
		target->SetFont(&link);
		font_height lm = Metrics(link);
		float baseline = (button.top + button.bottom + lm.ascent - lm.descent) / 2;
		float x = button.right + S(14);
		target->SetHighColor(kSoftInk);
		target->DrawString(undo, BPoint(x, baseline));
		target->StrokeLine(BPoint(x, baseline + S(2)),
			BPoint(x + link.StringWidth(undo), baseline + S(2)));
		if (fRecordHits) {
			fHits.push_back({ BRect(x - S(4), button.top, x + undoWidth, button.bottom),
				[this]() {
					if (!fItem.user.played.empty())
						fItem.user.played.pop_back();
					_EditField("played", "undo");
					Invalidate();
				} });
		}
	}
	return button.bottom + S(12);
}


void
PageView::TouchChanged()
{
	_LayoutControls();
	Invalidate();
}


void
PageView::SetTurn(const std::string& label, int32 page)
{
	if (label == fTurnLabel && page == fTurnPage)
		return;
	fTurnLabel = label;
	fTurnPage = page;
	_LayoutControls();
	Invalidate();
}


void
PageView::SetPlayed(const std::vector<int64_t>& played)
{
	if (fItem.user.played == played)
		return;
	fItem.user.played = played;
	Invalidate();
}


float
PageView::_DrawTracks(BView* target, BRect frame, float y)
{
	bool book = fItem.type == MediaType::Book;
	if (fItem.media.empty() || fItem.TrackCount() == 0) {
		// Books without contents: what the book is about instead.
		BFont body = skin::SerifFont(Base() * 1.0f);
		if (!fItem.description.empty()) {
			y = _Heading(target, book ? B_TRANSLATE("About this book")
				: B_TRANSLATE("About this album"), frame, y);
			target->SetFont(&body);
			target->SetHighColor(kInk);
			y = skin::DrawWrapped(target, fItem.description.c_str(),
				BRect(frame.left, y, frame.right, y + 100000), 200, 1.3f);
		} else {
			y = _Heading(target, book ? B_TRANSLATE("Contents")
				: B_TRANSLATE("Tracks"), frame, y);
			body.SetFace(B_ITALIC_FACE);
			target->SetFont(&body);
			target->SetHighColor(kSoftInk);
			y = skin::DrawWrapped(target, book
				? B_TRANSLATE("Open Library has no contents for this edition.")
				: B_TRANSLATE("MusicBrainz has no track list for this release."),
				BRect(frame.left, y, frame.right, y + 1000), 4);
		}
		return y;
	}

	BFont number(be_plain_font);
	number.SetSize(Base() * 0.85f);
	BFont titleFont = skin::SerifFont(Base() * 1.0f);
	BFont artistFont = skin::SerifFont(Base() * 0.82f, B_ITALIC_FACE);
	BFont timeFont(be_plain_font);
	timeFont.SetSize(Base() * 0.88f);
	font_height tm = Metrics(titleFont);
	float numberWidth = std::max(number.StringWidth("B12"), S(24));
	float timeWidth = timeFont.StringWidth("00:00") + S(4);
	bool multiple = fItem.media.size() > 1;

	for (const Medium& medium : fItem.media) {
		std::string side;
		if (multiple || !medium.title.empty()) {
			BString heading;
			if (book)
				heading = B_TRANSLATE("Contents");
			else {
				const char* noun = fItem.type == MediaType::Vinyl
					? B_TRANSLATE("Record") : fItem.type == MediaType::Tape
					? B_TRANSLATE("Tape") : B_TRANSLATE("Disc");
				heading << noun << " " << medium.number;
				if (!medium.format.empty() && medium.format != MediaTypeName(fItem.type))
					heading << " \xc2\xb7 " << medium.format.c_str();
			}
			if (!medium.title.empty())
				heading << ": " << medium.title.c_str();
			y = _Heading(target, heading.String(), frame, y);
		}
		for (const Track& track : medium.tracks) {
			std::string trackSide = SideOf(track.position);
			if (!trackSide.empty() && trackSide != side && !book) {
				side = trackSide;
				BString heading(B_TRANSLATE("Side %side%"));
				heading.ReplaceFirst("%side%", side.c_str());
				y = _Heading(target, heading.String(), frame, y);
			}
			float lineTop = y;
			float baseline = y + tm.ascent + S(3);
			// Position.
			target->SetFont(&number);
			target->SetHighColor(kSoftInk);
			float w = number.StringWidth(track.position.c_str());
			target->DrawString(track.position.c_str(),
				BPoint(frame.left + numberWidth - w, baseline));
			// Title, wrapped up to two lines.
			float titleLeft = frame.left + numberWidth + S(10);
			float titleRight = frame.right - (track.lengthMs > 0 || book
				? timeWidth + S(10) : 0);
			target->SetFont(&titleFont);
			target->SetHighColor(kInk);
			BString lines[2];
			int count = skin::WrapText(titleFont, track.title.c_str(),
				titleRight - titleLeft, 2, lines);
			for (int i = 0; i < count; i++) {
				target->DrawString(lines[i].String(), BPoint(titleLeft,
					baseline + i * LineHeight(titleFont, 1.1f)));
			}
			float lastLineEnd = titleLeft + titleFont.StringWidth(
				lines[std::max(0, count - 1)].String());
			float lastBaseline = baseline + (count - 1) * LineHeight(titleFont, 1.1f);
			// Duration with a dotted leader.
			std::string time = book ? track.position.empty() ? "" : ""
				: FormatDuration(track.lengthMs);
			if (!time.empty()) {
				target->SetFont(&timeFont);
				target->SetHighColor(kSoftInk);
				float tw = timeFont.StringWidth(time.c_str());
				target->DrawString(time.c_str(),
					BPoint(frame.right - tw, lastBaseline));
				target->SetHighColor(make_color(170, 150, 130));
				for (float x = lastLineEnd + S(6); x < frame.right - tw - S(6);
						x += S(5))
					target->FillRect(BRect(x, lastBaseline - 1, x, lastBaseline - 1)
						.InsetByCopy(-0.5f, -0.5f));
			}
			y = lastBaseline + tm.descent + S(3);
			if (!track.artist.empty()) {
				target->SetFont(&artistFont);
				target->SetHighColor(kSoftInk);
				BString artist(track.artist.c_str());
				artistFont.TruncateString(&artist, B_TRUNCATE_END,
					titleRight - titleLeft);
				target->DrawString(artist.String(), BPoint(titleLeft,
					y + Metrics(artistFont).ascent));
				y += LineHeight(artistFont, 1.05f);
			}
			y += S(5);
			(void)lineTop;
		}
	}
	// Totals.
	if (!book) {
		BString total;
		int tracks = fItem.TrackCount();
		total << tracks << (tracks == 1 ? B_TRANSLATE(" track") : B_TRANSLATE(" tracks"));
		if (fItem.TotalLengthMs() > 0)
			total << "  \xc2\xb7  " << FormatDuration(fItem.TotalLengthMs()).c_str();
		target->SetHighColor(make_color(170, 150, 130));
		target->StrokeLine(BPoint(frame.left, y + S(4)), BPoint(frame.right, y + S(4)));
		BFont font(be_bold_font);
		font.SetSize(Base() * 0.85f);
		target->SetFont(&font);
		target->SetHighColor(kSoftInk);
		float tw = font.StringWidth(total.String());
		target->DrawString(total.String(),
			BPoint(frame.right - tw, y + S(8) + Metrics(font).ascent));
		y += S(12) + LineHeight(font);
	}
	return y;
}


float
PageView::_DrawDetails(BView* target, BRect frame, float y)
{
	bool book = fItem.type == MediaType::Book;
	BFont label(be_bold_font);
	label.SetSize(Base() * 0.78f);
	BFont value = skin::SerifFont(Base() * 0.98f);
	float labelWidth = std::min(frame.Width() * 0.36f, S(120));
	font_height vm = Metrics(value);
	y += S(10);

	auto row = [&](const char* name, const std::string& text) {
		if (text.empty())
			return;
		target->SetFont(&label);
		target->SetHighColor(kSoftInk);
		BString upper(name);
		upper.ToUpper();
		target->DrawString(upper.String(), BPoint(frame.left, y + vm.ascent));
		target->SetFont(&value);
		target->SetHighColor(kInk);
		y = skin::DrawWrapped(target, text.c_str(), BRect(frame.left + labelWidth,
			y, frame.right, y + 1000), 4, 1.15f) + S(7);
	};

	std::string released = FormatReleaseDate(fItem.released);
	if (!fItem.firstReleased.empty()) {
		row(book ? B_TRANSLATE("First published") : B_TRANSLATE("First released"),
			FormatReleaseDate(fItem.firstReleased));
		row(B_TRANSLATE("This edition"), released);
	} else
		row(book ? B_TRANSLATE("Published") : B_TRANSLATE("Released"), released);
	row(B_TRANSLATE("Format"), fItem.format.empty()
		? std::string(MediaTypeName(fItem.type)) : fItem.format);
	row(book ? B_TRANSLATE("Publisher") : B_TRANSLATE("Label"), fItem.label);
	row(B_TRANSLATE("Catalogue no."), fItem.catalogNumber);
	if (!fItem.barcode.empty()) {
		std::string code = fItem.barcode;
		if (book) {
			std::string isbn10 = IsbnTo10(code);
			if (!isbn10.empty())
				code += "  (ISBN-10 " + isbn10 + ")";
		}
		row(book ? "ISBN" : B_TRANSLATE("Barcode"), code);
	}
	row(B_TRANSLATE("Country"), CountryName(fItem.country));
	row(B_TRANSLATE("Language"), fItem.language);
	if (fItem.pages > 0)
		row(B_TRANSLATE("Pages"), std::to_string(fItem.pages));
	if (fItem.TotalLengthMs() > 0)
		row(B_TRANSLATE("Length"), FormatDuration(fItem.TotalLengthMs()));
	row(B_TRANSLATE("Edition"), fItem.edition);
	if (!fItem.basedOn.empty()) {
		BString note(B_TRANSLATE("This edition is not listed: the details are "
			"from the %edition%."));
		note.ReplaceFirst("%edition%", fItem.basedOn.c_str());
		row(B_TRANSLATE("Details"), note.String());
	}
	if (!fItem.genres.empty()) {
		std::string genres;
		for (const std::string& genre : fItem.genres) {
			if (!genres.empty())
				genres += ", ";
			genres += genre;
		}
		row(book ? B_TRANSLATE("Subjects") : B_TRANSLATE("Genres"), genres);
	}
	time_t added = (time_t)fItem.added;
	struct tm local;
	localtime_r(&added, &local);
	char addedText[64];
	strftime(addedText, sizeof(addedText), "%e %B %Y", &local);
	row(B_TRANSLATE("Added"), Trim(addedText));
	if (!fItem.user.played.empty()) {
		// The latest few days, newest first; a day played more than once
		// says how often.
		std::vector<std::pair<std::string, int>> days;
		for (auto when = fItem.user.played.rbegin();
				when != fItem.user.played.rend(); when++) {
			BString date;
			BDateFormat().Format(date, (time_t)*when, B_MEDIUM_DATE_FORMAT);
			if (!days.empty() && days.back().first == date.String())
				days.back().second++;
			else
				days.push_back({ date.String(), 1 });
		}
		std::string history;
		size_t shown = std::min(days.size(), (size_t)6);
		for (size_t i = 0; i < shown; i++) {
			if (!history.empty())
				history += ", ";
			history += days[i].first;
			if (days[i].second > 1)
				history += " (" + std::to_string(days[i].second) + "\xc3\x97)";
		}
		if (days.size() > shown) {
			BString rest(B_TRANSLATE(" and %count% more days"));
			rest.ReplaceFirst("%count%", std::to_string(days.size() - shown).c_str());
			history += rest.String();
		}
		row(book ? B_TRANSLATE("Read") : B_TRANSLATE("Listened to"), history);
	}

	// What the album or book is about (when the first tab has the tracks).
	if (!fItem.description.empty() && !fItem.media.empty()) {
		y = _Heading(target, book ? B_TRANSLATE("About this book")
			: B_TRANSLATE("About this album"), frame, y);
		target->SetFont(&value);
		target->SetHighColor(kInk);
		y = skin::DrawWrapped(target, fItem.description.c_str(),
			BRect(frame.left, y, frame.right, y + 100000), 120, 1.28f);
	}

	// Where it came from, and what can be done.
	BFont link(be_plain_font);
	link.SetSize(Base() * 0.85f);
	target->SetFont(&link);
	font_height lm = Metrics(link);
	y += S(14);
	if (!fItem.sourceUrl.empty()) {
		BString text;
		if (fItem.source.compare(0, 12, "musicbrainz:") == 0)
			text = B_TRANSLATE("This release on MusicBrainz");
		else if (fItem.source.compare(0, 12, "openlibrary:") == 0)
			text = B_TRANSLATE("This book on Open Library");
		else
			text = B_TRANSLATE("Source");
		text << " \xe2\x80\xba";
		target->SetHighColor(kLink);
		target->DrawString(text.String(), BPoint(frame.left, y + lm.ascent));
		_AddLink(BRect(frame.left, y, frame.left + link.StringWidth(text.String()),
			y + lm.ascent + lm.descent), fItem.sourceUrl);
		y += LineHeight(link) + S(6);
	}

	float buttonHeight = skin::TouchSize(S(28));
	std::string id = fItem.id;
	BRect refresh(frame.left, y + S(6), frame.left + std::min(frame.Width() * 0.48f,
		S(170)), y + S(6) + buttonHeight);
	BRect remove(refresh.right + S(10), refresh.top,
		std::min(frame.right, refresh.right + S(10) + refresh.Width()), refresh.bottom);
	if (fItem.pending) {
		// The details are on their way (added from the Find window).
		BFont note = skin::SerifFont(be_plain_font->Size(), B_ITALIC_FACE);
		target->SetFont(&note);
		target->SetHighColor(make_color(110, 85, 60));
		font_height nm;
		note.GetHeight(&nm);
		target->DrawString(B_TRANSLATE("Looking up the details" B_UTF8_ELLIPSIS),
			BPoint(refresh.left, refresh.top + (refresh.Height() + nm.ascent
				- nm.descent) / 2));
	} else if (fItem.source != "manual") {
		skin::DrawLeatherButton(target, refresh, B_TRANSLATE("Look up again"),
			false, false);
		if (fRecordHits) {
			fHits.push_back({ refresh, [id]() {
				BMessage message(kMsgRefreshItem);
				message.AddString("id", id.c_str());
				be_app->PostMessage(&message);
			} });
		}
	} else
		remove.OffsetTo(refresh.LeftTop());
	skin::DrawLeatherButton(target, remove, B_TRANSLATE("Remove" B_UTF8_ELLIPSIS),
		false, false);
	if (fRecordHits) {
		BWindow* window = Window();
		fHits.push_back({ remove, [id, window]() {
			BMessage message(kMsgRemoveItem);
			message.AddString("id", id.c_str());
			window->PostMessage(&message);
		} });
	}
	return refresh.bottom + S(16);
}


float
PageView::_DrawNotes(BView* target, BRect frame, float y)
{
	bool live = target == this;
	fFieldSlots.clear();
	BFont label(be_bold_font);
	label.SetSize(Base() * 0.78f);
	font_height lm = Metrics(label);
	float labelWidth = std::min(frame.Width() * 0.32f, S(110));
	float rowHeight = std::max(skin::TouchSize(S(30)),
		LineHeight(*be_plain_font) + S(12));
	y += S(10);

	auto rowLabel = [&](const char* name) {
		target->SetFont(&label);
		target->SetHighColor(kSoftInk);
		BString upper(name);
		upper.ToUpper();
		target->DrawString(upper.String(), BPoint(frame.left,
			y + (rowHeight + lm.ascent - lm.descent) / 2));
	};

	// Rating and favourite, drawn and clicked here.
	rowLabel(B_TRANSLATE("Rating"));
	float starSize = S(8);
	// A finger apart under MobileShell.
	float starStep = std::max(starSize * 2.7f, skin::TouchSize(0) * 0.8f);
	float x = frame.left + labelWidth + starSize;
	std::string id = fItem.id;
	for (int i = 1; i <= 5; i++, x += starStep) {
		BPoint center(x, y + rowHeight / 2);
		DrawStar(target, center, starSize, i <= fItem.user.rating);
		if (fRecordHits) {
			int rating = i == fItem.user.rating ? 0 : i;	// again: clear
			float reach = std::max(starSize * 1.3f, starStep / 2);
			fHits.push_back({ BRect(center.x - reach, center.y - reach,
				center.x + reach, center.y + reach),
				[this, rating]() {
					fItem.user.rating = rating;
					_EditField("rating", std::to_string(rating));
					Invalidate();
				} });
		}
	}
	BPoint heart(x + starSize * 1.5f, y + rowHeight / 2);
	DrawHeart(target, heart, starSize, fItem.user.favorite);
	if (fRecordHits) {
		fHits.push_back({ BRect(heart.x - starSize * 1.4f, heart.y - starSize * 1.4f,
			heart.x + starSize * 1.4f, heart.y + starSize * 1.4f), [this]() {
				fItem.user.favorite = !fItem.user.favorite;
				_EditField("favorite", fItem.user.favorite ? "1" : "0");
				Invalidate();
			} });
	}
	y += rowHeight + S(4);

	// The fields: text drawn for the animation, controls on top when live.
	BFont value = skin::SerifFont(Base() * 0.98f);
	struct Field {
		const char* name;
		const char* label;
		std::string value;
	};
	Field fields[] = {
		{ "type", B_TRANSLATE("Kind"), MediaTypeName(fItem.type) },
		{ "condition", B_TRANSLATE("Condition"), fItem.user.condition },
		{ "location", B_TRANSLATE("Where"), fItem.user.location },
		{ "acquired", B_TRANSLATE("Acquired"), fItem.user.acquired },
		{ "price", B_TRANSLATE("Paid"), fItem.user.price },
		{ "tags", B_TRANSLATE("Tags"), fItem.user.tags },
	};
	for (const Field& field : fields) {
		rowLabel(field.label);
		BRect slot(frame.left + labelWidth, y + S(2), frame.right, y + rowHeight - S(2));
		fFieldSlots.push_back({ field.name, slot.OffsetByCopy(0, fScroll) });
		if (!live) {
			target->SetFont(&value);
			target->SetHighColor(kInk);
			target->DrawString(field.value.c_str(), BPoint(slot.left + S(4),
				slot.top + (slot.Height() + Metrics(value).ascent) / 2));
		}
		y += rowHeight;
	}
	rowLabel(B_TRANSLATE("Notes"));
	y += rowHeight - S(4);
	float notesHeight = std::max(S(110), frame.bottom + fScroll - (y + fScroll) - S(8));
	BRect notes(frame.left, y, frame.right, y + notesHeight);
	fFieldSlots.push_back({ "notes", notes.OffsetByCopy(0, fScroll) });
	// Ruled lines, like a notebook.
	target->SetHighColor(make_color(196, 210, 226));
	float line = LineHeight(value, 1.2f);
	for (float ly = notes.top + line; ly < notes.bottom; ly += line)
		target->StrokeLine(BPoint(notes.left, ly), BPoint(notes.right, ly));
	if (!live) {
		target->SetFont(&value);
		target->SetHighColor(kInk);
		skin::DrawWrapped(target, fItem.user.notes.c_str(),
			notes.InsetByCopy(S(4), S(2)), 40, 1.2f);
	}
	return notes.bottom + S(10);
}


void
PageView::_DrawTabs(BView* target, BRect bounds)
{
	const char* labels[kTabCount] = {
		fItem.type == MediaType::Book ? B_TRANSLATE("Contents")
			: B_TRANSLATE("Tracks"),
		B_TRANSLATE("Details"),
		B_TRANSLATE("My notes")
	};
	BFont font(be_bold_font);
	font.SetSize(Base() * 0.9f);
	target->SetFont(&font);
	font_height m = Metrics(font);
	float bandBottom = bounds.top + BandHeight();
	float top = bounds.top + S(8);
	float radius = S(7);
	float flare = S(6);
	float x = bounds.left + std::max(S(18), floorf(bounds.Width() * 0.07f)) + S(6);

	// Tab outlines: rounded on top; the open one flares into the page.
	auto tabShape = [&](BRect tab, bool joined) {
		BShape* shape = new BShape;
		float l = tab.left, r = tab.right, b = bandBottom;
		const float k = 0.45f;
		if (joined) {
			shape->MoveTo(BPoint(l - flare, b + S(2)));
			shape->LineTo(BPoint(l - flare, b));
			BPoint in[3] = { BPoint(l - flare * k, b), BPoint(l, b - flare * k),
				BPoint(l, b - flare) };
			shape->BezierTo(in);
		} else
			shape->MoveTo(BPoint(l, b));
		shape->LineTo(BPoint(l, top + radius));
		BPoint c1[3] = { BPoint(l, top + radius * k), BPoint(l + radius * k, top),
			BPoint(l + radius, top) };
		shape->BezierTo(c1);
		shape->LineTo(BPoint(r - radius, top));
		BPoint c2[3] = { BPoint(r - radius * k, top), BPoint(r, top + radius * k),
			BPoint(r, top + radius) };
		shape->BezierTo(c2);
		if (joined) {
			shape->LineTo(BPoint(r, b - flare));
			BPoint out[3] = { BPoint(r, b - flare * k), BPoint(r + flare * k, b),
				BPoint(r + flare, b) };
			shape->BezierTo(out);
			shape->LineTo(BPoint(r + flare, b + S(2)));
		} else
			shape->LineTo(BPoint(r, b));
		shape->Close();
		return shape;
	};

	for (int32 i = 0; i < kTabCount; i++) {
		float width = std::max(skin::TouchSize(0) * 1.6f,
			font.StringWidth(labels[i]) + S(28));
		BRect tab(x, top, x + width, bandBottom);
		bool selected = i == fTab;
		target->PushState();
		target->SetDrawingMode(B_OP_ALPHA);
		target->SetBlendingMode(B_PIXEL_ALPHA, B_ALPHA_OVERLAY);
		BShape* shape = tabShape(tab, selected);
		if (selected) {
			// Paper over the tab's whole box (the same sheet as the page)...
			float l = tab.left, r = tab.right, b = bandBottom;
			const float k = 0.45f;
			BRect box(l - flare, top, r + flare, b + S(2));
			target->PushState();
			BRegion boxClip(box);
			target->ConstrainClippingRegion(&boxClip);
			DrawPaperSurface(target, bounds, fSide, fItem.type);
			target->PopState();
			// ...then the band again in the corners outside its outline.
			std::vector<BShape*> corners;
			BShape* piece = new BShape;	// top left
			float over = S(2);	// past the box (clipped): no seams at its edges
			piece->MoveTo(BPoint(l - over, top - over));
			piece->LineTo(BPoint(l + radius, top - over));
			piece->LineTo(BPoint(l + radius, top));
			BPoint tl[3] = { BPoint(l + radius * k, top), BPoint(l, top + radius * k),
				BPoint(l, top + radius) };
			piece->BezierTo(tl);
			piece->LineTo(BPoint(l - over, top + radius));
			piece->Close();
			corners.push_back(piece);
			piece = new BShape;	// top right
			piece->MoveTo(BPoint(r + over, top - over));
			piece->LineTo(BPoint(r + over, top + radius));
			piece->LineTo(BPoint(r, top + radius));
			BPoint tr[3] = { BPoint(r, top + radius * k), BPoint(r - radius * k, top),
				BPoint(r - radius, top) };
			piece->BezierTo(tr);
			piece->LineTo(BPoint(r - radius, top - over));
			piece->Close();
			corners.push_back(piece);
			piece = new BShape;	// left of the tab, above the flare
			piece->MoveTo(BPoint(l - flare - over, top - over));
			piece->LineTo(BPoint(l, top - over));
			piece->LineTo(BPoint(l, b - flare));
			BPoint lf[3] = { BPoint(l, b - flare * k), BPoint(l - flare * k, b),
				BPoint(l - flare, b) };
			piece->BezierTo(lf);
			piece->LineTo(BPoint(l - flare - over, b));
			piece->Close();
			corners.push_back(piece);
			piece = new BShape;	// right of the tab
			piece->MoveTo(BPoint(r + flare + over, top - over));
			piece->LineTo(BPoint(r + flare + over, b));
			piece->LineTo(BPoint(r + flare, b));
			BPoint rf[3] = { BPoint(r + flare * k, b), BPoint(r, b - flare * k),
				BPoint(r, b - flare) };
			piece->BezierTo(rf);
			piece->LineTo(BPoint(r, top - over));
			piece->Close();
			corners.push_back(piece);
			BRect band(bounds.left, bounds.top, bounds.right, b - 1);
			BGradientLinear sheen(band.LeftTop(), band.LeftBottom());
			sheen.AddColor(make_color(255, 255, 255, 46), 0);
			sheen.AddColor(make_color(255, 255, 255, 0), 120);
			sheen.AddColor(make_color(0, 0, 0, 50), 255);
			target->PushState();
			BRegion cornerClip(BRect(box.left, box.top, box.right, b - 1));
			target->ConstrainClippingRegion(&cornerClip);
			for (BShape* corner : corners) {
				target->SetHighColor(skin::WithAlpha(fAccent, 235));
				skin::FillShape(target, corner);
				skin::FillShape(target, corner, sheen);
				delete corner;
			}
			target->PopState();
			// A soft shadow along its outline, above the page only.
			target->PushState();
			BRegion above(BRect(bounds.left, bounds.top, bounds.right, b - 1));
			target->ConstrainClippingRegion(&above);
			target->SetLineMode(B_ROUND_CAP, B_ROUND_JOIN);
			const float widths[] = { S(4), S(2.5f), S(1.2f) };
			const uint8 alphas[] = { 12, 18, 30 };
			for (int pass = 0; pass < 3; pass++) {
				target->SetPenSize(widths[pass]);
				target->SetHighColor(make_color(0, 0, 0, alphas[pass]));
				skin::StrokeShape(target, shape);
			}
			target->PopState();
			// Lit along its top edge.
			BGradientLinear light(BPoint(0, top), BPoint(0, top + S(8)));
			light.AddColor(make_color(255, 255, 255, 110), 0);
			light.AddColor(make_color(255, 255, 255, 0), 255);
			target->FillRect(BRect(l + S(2), top + S(1), r - S(2), top + S(8)), light);
			target->SetHighColor(skin::Mix(fAccent, kInk, 0.35f));
		} else {
			// Tabs behind: a little lighter than the band.
			target->SetHighColor(make_color(255, 255, 255, 26));
			skin::FillShape(target, shape);
			target->SetHighColor(make_color(0, 0, 0, 40));
			skin::StrokeShape(target, shape);
			target->SetHighColor(make_color(255, 250, 240, 230));
		}
		delete shape;
		target->DrawString(labels[i], BPoint(tab.left + S(14),
			top + (bandBottom - top + m.ascent - m.descent) / 2 + S(1)));
		target->PopState();
		if (fRecordHits) {
			int32 index = i;
			fHits.push_back({ tab, [this, index]() { SetTab(index); } });
		}
		x += width + S(4);
	}
}


// #pragma mark - live page


void
PageView::AttachedToWindow()
{
	BView::AttachedToWindow();
	if (fTab == kTabNotes)
		_BuildControls();
}


void
PageView::DetachedFromWindow()
{
	fNotesSaver.reset();
	BView::DetachedFromWindow();
}


void
PageView::Draw(BRect updateRect)
{
	DrawContent(this, Bounds());
}


void
PageView::FrameResized(float width, float height)
{
	Invalidate();
	// The slots are found while drawing; place the controls after it.
	if (fTab == kTabNotes && Window() != nullptr) {
		DrawContent(this, Bounds());
		_LayoutControls();
	}
}


void
PageView::_BuildControls()
{
	if (fLocation != nullptr || fSide != PageSide::Right)
		return;
	// Find the slots.
	DrawContent(this, Bounds());

	fTypeMenu = new BPopUpMenu("kind");
	for (int t = 0; t < kMediaTypeCount; t++) {
		BMessage* message = new BMessage(kMsgTypeChosen);
		message->AddString("type", MediaTypeKey((MediaType)t));
		BMenuItem* item = new BMenuItem(MediaTypeName((MediaType)t), message);
		item->SetMarked((MediaType)t == fItem.type);
		fTypeMenu->AddItem(item);
	}
	fTypeField = new BMenuField("type", nullptr, fTypeMenu);
	fConditionMenu = new BPopUpMenu(B_TRANSLATE("Not graded"));
	for (int i = 0; kConditions[i] != nullptr; i++) {
		BMessage* message = new BMessage(kMsgConditionChosen);
		message->AddString("condition", kConditions[i]);
		BMenuItem* item = new BMenuItem(B_TRANSLATE_NOCOLLECT(kConditions[i]), message);
		item->SetMarked(fItem.user.condition == kConditions[i]);
		fConditionMenu->AddItem(item);
	}
	fConditionField = new BMenuField("condition", nullptr, fConditionMenu);

	auto makeText = [this](const char* name, const std::string& text) {
		BMessage* message = new BMessage(kMsgFieldEdited);
		message->AddString("field", name);
		BTextControl* control = new BTextControl(name, nullptr, text.c_str(), message);
		BMessage* modified = new BMessage(kMsgFieldEdited);
		modified->AddString("field", name);
		modified->AddBool("typing", true);
		control->SetModificationMessage(modified);
		return control;
	};
	fLocation = makeText("location", fItem.user.location);
	fAcquired = makeText("acquired", fItem.user.acquired);
	fPrice = makeText("price", fItem.user.price);
	fTags = makeText("tags", fItem.user.tags);

	fNotesFrame = new BView("notes frame", B_WILL_DRAW);
	fNotesFrame->SetViewColor(make_color(253, 251, 245));
	fNotes = new BTextView("notes");
	fNotes->SetViewColor(make_color(253, 251, 245));
	fNotes->SetLowColor(make_color(253, 251, 245));
	BFont font = skin::SerifFont(Base() * 0.98f);
	rgb_color ink = kInk;
	fNotes->SetFontAndColor(&font, B_FONT_ALL, &ink);
	fNotes->SetStylable(false);
	fNotes->SetWordWrap(true);
	fNotes->SetText(fItem.user.notes.c_str());
	fNotesFrame->AddChild(fNotes);

	for (BView* view : { (BView*)fTypeField, (BView*)fConditionField,
			(BView*)fLocation, (BView*)fAcquired, (BView*)fPrice, (BView*)fTags,
			fNotesFrame })
		AddChild(view);
	for (BView* view : { (BView*)fTypeField, (BView*)fConditionField,
			(BView*)fLocation, (BView*)fAcquired, (BView*)fPrice, (BView*)fTags }) {
		BControl* control = dynamic_cast<BControl*>(view);
		if (control != nullptr)
			control->SetTarget(this);
	}
	fTypeMenu->SetTargetForItems(this);
	fConditionMenu->SetTargetForItems(this);
	BMessage tick(kMsgNotesTimer);
	fNotesSaver.reset(new BMessageRunner(BMessenger(this), &tick, 1000000));
	_LayoutControls();
}


void
PageView::_RemoveControls()
{
	fNotesSaver.reset();
	if (fNotes != nullptr && fItem.user.notes != fNotes->Text())
		_EditField("notes", fNotes->Text());
	for (BView* view : { (BView*)fTypeField, (BView*)fConditionField,
			(BView*)fLocation, (BView*)fAcquired, (BView*)fPrice, (BView*)fTags,
			fNotesFrame }) {
		if (view != nullptr) {
			view->RemoveSelf();
			delete view;
		}
	}
	fTypeField = fConditionField = nullptr;
	fTypeMenu = fConditionMenu = nullptr;
	fLocation = fAcquired = fPrice = fTags = nullptr;
	fNotes = nullptr;
	fNotesFrame = nullptr;
}


void
PageView::_LayoutControls()
{
	if (fLocation == nullptr)
		return;
	BRect visible = _ContentFrame(Bounds());
	for (auto& slot : fFieldSlots) {
		BView* view = nullptr;
		if (slot.first == "type")
			view = fTypeField;
		else if (slot.first == "condition")
			view = fConditionField;
		else if (slot.first == "location")
			view = fLocation;
		else if (slot.first == "acquired")
			view = fAcquired;
		else if (slot.first == "price")
			view = fPrice;
		else if (slot.first == "tags")
			view = fTags;
		else if (slot.first == "notes")
			view = fNotesFrame;
		if (view == nullptr)
			continue;
		BRect rect = slot.second.OffsetByCopy(0, -fScroll);
		float height = rect.Height();
		if (view != fNotesFrame) {
			float preferred;
			view->GetPreferredSize(nullptr, &preferred);
			height = std::min(rect.Height(), std::max(preferred, S(22)));
		}
		view->MoveTo(rect.left, rect.top + (rect.Height() - height) / 2);
		view->ResizeTo(rect.Width(), height);
		bool shown = rect.top >= visible.top - S(4)
			&& rect.top + std::min(height, S(30)) <= visible.bottom + S(4);
		if (shown && view->IsHidden(this))
			view->Show();
		else if (!shown && !view->IsHidden(this))
			view->Hide();
		if (view == fNotesFrame) {
			fNotes->MoveTo(S(4), S(2));
			fNotes->ResizeTo(rect.Width() - S(8), rect.Height() - S(4));
			fNotes->SetTextRect(BRect(0, 0, rect.Width() - S(8), rect.Height() - S(4)));
		}
	}
}


void
PageView::_SyncControls()
{
	if (fLocation == nullptr)
		return;
	for (int32 i = 0; i < fTypeMenu->CountItems(); i++)
		fTypeMenu->ItemAt(i)->SetMarked(i == (int32)fItem.type);
}


void
PageView::_EditField(const char* field, const std::string& value)
{
	BMessage message(kMsgUserDataEdited);
	message.AddString("id", fItem.id.c_str());
	message.AddString("field", field);
	message.AddString("value", value.c_str());
	be_app->PostMessage(&message);
}


void
PageView::MouseDown(BPoint where)
{
	MakeFocus(true);
	fMouseDown = true;
	fDragging = false;
	fDownPoint = where;
	fDownScroll = fScroll;
	SetMouseEventMask(B_POINTER_EVENTS, B_LOCK_WINDOW_FOCUS);
}


void
PageView::MouseMoved(BPoint where, uint32 transit, const BMessage* drag)
{
	if (fMouseDown) {
		if (!fDragging && fabsf(where.y - fDownPoint.y) > S(6))
			fDragging = true;
		if (fDragging)
			ScrollBy(fDownScroll - (where.y - fDownPoint.y) - fScroll);
		return;
	}
	// A hand over links and buttons.
	bool overHit = false;
	for (const HitArea& hit : fHits) {
		if (hit.rect.Contains(where))
			overHit = true;
	}
	BCursor cursor(overHit ? B_CURSOR_ID_FOLLOW_LINK : B_CURSOR_ID_SYSTEM_DEFAULT);
	SetViewCursor(&cursor);
}


void
PageView::MouseUp(BPoint where)
{
	if (!fMouseDown)
		return;
	fMouseDown = false;
	if (fDragging) {
		fDragging = false;
		return;
	}
	for (const HitArea& hit : fHits) {
		if (hit.rect.Contains(where)) {
			auto action = hit.action;
			action();
			return;
		}
	}
}


void
PageView::MessageReceived(BMessage* message)
{
	switch (message->what) {
		case B_MOUSE_WHEEL_CHANGED:
		{
			float dx, dy;
			bool ended;
			if (touch::PixelScroll(message, dx, dy, ended)) {
				// A finger: up and down scrolls; across turns the page on a
				// phone.
				if (touch::IsMomentum(message)) {
					ScrollBy(dy);
					break;
				}
				fSwipeX += dx;
				fSwipeY += dy;
				if (fabsf(fSwipeX) < fabsf(fSwipeY) * 1.5f || fTurnLabel.empty())
					ScrollBy(dy);
				if (ended) {
					bool forward = fSide == PageSide::Left;
					// A finger moving left scrolls right: forward.
					if (!fTurnLabel.empty() && fabsf(fSwipeX) > S(60)
						&& fabsf(fSwipeX) > fabsf(fSwipeY) * 1.5f
						&& (fSwipeX > 0) == forward) {
						BMessage turn(kMsgTurnPage);
						turn.AddInt32("page", fTurnPage);
						Window()->PostMessage(&turn, Parent());
					}
					fSwipeX = fSwipeY = 0;
				}
				break;
			}
			float delta = 0;
			if (message->FindFloat("be:wheel_delta_y", &delta) == B_OK)
				ScrollBy(delta * S(50));
			break;
		}
		case kMsgFieldEdited:
		{
			std::string field = message->GetString("field", "");
			BTextControl* control = field == "location" ? fLocation
				: field == "acquired" ? fAcquired : field == "price" ? fPrice
				: field == "tags" ? fTags : nullptr;
			if (control == nullptr)
				break;
			std::string text = control->Text();
			std::string* stored = field == "location" ? &fItem.user.location
				: field == "acquired" ? &fItem.user.acquired
				: field == "price" ? &fItem.user.price : &fItem.user.tags;
			if (*stored == text)
				break;
			*stored = text;
			_EditField(field.c_str(), text);
			break;
		}
		case kMsgTypeChosen:
		{
			std::string key = message->GetString("type", "cd");
			MediaType type = MediaTypeFromKey(key, fItem.type);
			if (type != fItem.type) {
				fItem.type = type;
				_EditField("type", key);
				Invalidate();
			}
			break;
		}
		case kMsgConditionChosen:
			fItem.user.condition = message->GetString("condition", "");
			_EditField("condition", fItem.user.condition);
			break;
		case kMsgNotesTimer:
			if (fNotes != nullptr && fItem.user.notes != fNotes->Text()) {
				fItem.user.notes = fNotes->Text();
				_EditField("notes", fItem.user.notes);
			}
			break;
		default:
			BView::MessageReceived(message);
	}
}

}	// namespace aircase
