#include "growl/ui/label.h"
#include "growl/core/graphics/batch.h"
#include "growl/core/text/glyph_layout.h"
#include "growl/ui/widget.h"

using Growl::Label;
using Growl::Widget;

Label::Label(
	std::string&& name, std::string text, FontTextureAtlas& font_tex,
	FontFace& font, Value font_size, bool wrap, Value max_width)
	: Widget{std::move(name)}
	, font_tex{font_tex}
	, glyph_layout{std::make_unique<GlyphLayout>(font, std::move(text), 0, 0)}
	, font_size{font_size}
	, wrap{wrap}
	, max_width{max_width}
	, y_offset{0} {}

void Label::onDraw(Batch& batch, float parent_alpha, glm::mat4x4 transform) {
	Widget::onDraw(batch, parent_alpha, transform);
	Color c = batch.getColor();
	batch.setColor(c.multiplyAlpha(parent_alpha));
	batch.draw(*glyph_layout, font_tex, 0, y_offset, transform);
	batch.setColor(c);
}

void Label::layout() {
	bool should_invalidate = false;
	float font_size_val = font_size.evaluate(this);
	glyph_layout->setFontSize(font_size_val);

	// Max width does nothing if wrapping is on
	if (wrap) {
		glyph_layout->setWidth(getWidth());
	} else if (max_width &&
			   glyph_layout->getWidth() > max_width.evaluate(this)) {
		font_size_val = glyph_layout->getFontSize() * max_width.evaluate(this) /
						glyph_layout->getWidth();
		glyph_layout->setFontSize(font_size_val);
	}

	if (font_size_val != last_font_size) {
		should_invalidate = true;
		last_font_size = font_size_val;
	}

	if (glyph_layout->getWidth() != pref_width) {
		pref_width = glyph_layout->getWidth();
		should_invalidate = true;
	}

	float height =
		wrap ? glyph_layout->getLineHeight() * glyph_layout->getLineCount()
			 : glyph_layout->getHeight();
	if (height != pref_height) {
		pref_height = height;
		should_invalidate = true;
	}

	y_offset = 0;
	if (wrap) {
		y_offset =
			glyph_layout->getAscender() - glyph_layout->getOriginOffset();
	}

	if (should_invalidate) {
		invalidateHierarchy();
	}
}

void Label::setText(std::string text) {
	if (text == glyph_layout->getText()) {
		return;
	}
	glyph_layout->setText(text);
	invalidateHierarchy();
}

#ifdef GROWL_IMGUI
void Label::renderDebug(Batch& batch, glm::mat4x4 transform) {
	Widget::renderDebug(batch, transform);
	if (!wrap) {
		return;
	}
	Color c = batch.getColor();
	batch.setColor(c.multiplyAlpha(0.5f));

	for (int i = 0; i < glyph_layout->getLineCount(); i++) {
		batch.drawRect(
			0,
			y_offset + glyph_layout->getLineHeight() * i +
				glyph_layout->getOriginOffset(),
			getWidth(), 5, transform);
	}

	batch.setColor(c);
}
#endif
