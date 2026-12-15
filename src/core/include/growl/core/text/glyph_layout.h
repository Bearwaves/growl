#pragma once

#include <memory>
#include <string>
#include <vector>

namespace Growl {

class FontFace;

struct HBData;

struct LayoutInfo {
	int glyph_id;
	int x;
	int y;
	int w;
	int h;
};

struct GraphemeInfo {
	int x; // Right side of grapheme extent
	int line;
	int char_idx;
};

enum class GlyphLayoutAlignment { Auto, Left, Right, Center };

class GlyphLayout {
public:
	GlyphLayout(
		FontFace& font, std::string text, int width,
		GlyphLayoutAlignment align = GlyphLayoutAlignment::Auto,
		std::string lang = "en") noexcept
		: GlyphLayout{font, text, width, 0, align, lang} {}

	GlyphLayout(
		FontFace& font, std::string text, int width, int size,
		GlyphLayoutAlignment align = GlyphLayoutAlignment::Auto,
		std::string lang = "en") noexcept;

	~GlyphLayout() noexcept;

	void layout() noexcept;

	void setText(std::string text);

	std::string getText() {
		return text;
	}

	void setWidth(int width);

	// For Bitmap fonts this does nothing; set the size on the FontFace.
	void setFontSize(int size);

	const int getWidth() const {
		return width;
	}

	const int getHeight() const {
		return height;
	}

	const int getOriginOffset() const {
		return origin_offset;
	}

	const std::vector<LayoutInfo>& getLayout() const {
		return layout_info;
	}

	const int getFontSize() const {
		return size;
	}

	const int getDescender() const {
		return descender;
	}

	const int getAscender() const {
		return ascender;
	}

	const int getLineHeight() const {
		return line_height;
	}

	int getGraphemeCount() {
		return graphemes.size();
	}

	const int getLineCount() const {
		return num_lines;
	}

	const std::vector<GraphemeInfo>& getGraphemes() const {
		return graphemes;
	}

private:
	std::string text;
	std::string lang;
	GlyphLayoutAlignment align;
	int width;
	int size;
	int requested_width;
	int height;
	int origin_offset;
	int descender;
	int ascender;
	int line_height;
	int num_lines;
	FontFace& font_face;
	std::unique_ptr<HBData> hb_data;
	std::vector<LayoutInfo> layout_info;
	std::vector<char> line_breaks;
	std::vector<GraphemeInfo> graphemes;
};

} // namespace Growl
