#include "textcache.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_surface.h>
#include <SDL3_ttf/SDL_ttf.h>

#include <cassert>

#include "base/profiler.h"

namespace {
constexpr SDL_Color WHITE{255, 255, 255, 255};

// Murmur3
uint32_t hash_glyph_key(uint32_t cp, uint16_t font_id, uint16_t font_size) {
	uint32_t h = cp ^ (static_cast<uint32_t>(font_id) << 16) ^
	             (static_cast<uint32_t>(font_size) << 21);
	h ^= h >> 16;
	h *= 0x85ebca6b;
	h ^= h >> 13;
	h *= 0xc2b2ae35;
	h ^= h >> 16;

	return h;
}
} // namespace

void TextCache::atlas_flush_all() {
	for (uint16_t page = 0; page < atlas_page_count; ++page) {
		atlas_flush_one_page(page);
	}
}

void TextCache::atlas_flush_one_page(uint16_t page_index) {
	if (page_index >= atlas_page_count)
		return;

	AtlasPage &page = atlas_pages[page_index];
	if (!page.dirty)
		return;

	// Additional SDL textures are created here, on the render thread. Their
	// CPU pages can be allocated and populated by glyph loading beforehand.
	if (!page.tex && !atlas_create_texture(page_index))
		return;

	const int height = static_cast<int>(page.dirty_max_y - page.dirty_min_y);
	if (height <= 0) {
		page.dirty = false;
		page.dirty_min_y = ATLAS_SIZE;
		page.dirty_max_y = 0;
		return;
	}

	SDL_Rect upload{0, page.dirty_min_y, ATLAS_SIZE, height};
	const void *src =
		  page.pixels + (static_cast<size_t>(page.dirty_min_y) * ATLAS_SIZE);
	if (!SDL_UpdateTexture(page.tex, &upload, src,
	                       ATLAS_SIZE * static_cast<int>(sizeof(uint32_t)))) {
		SDL_LogError(SDL_LOG_CATEGORY_ERROR,
		             "Glyph atlas page %u upload failed: %s", page_index,
		             SDL_GetError());
		return;
	}

	page.dirty = false;
	page.dirty_min_y = ATLAS_SIZE;
	page.dirty_max_y = 0;
}

bool TextCache::atlas_create_page(uint16_t page_index) {
	if (page_index < atlas_page_count) {
		return atlas_pages[page_index].pixels != nullptr;
	}
	if (page_index != atlas_page_count || page_index >= ATLAS_PAGE_MAX) {
		return false;
	}

	AtlasPage &page = atlas_pages[page_index];
	// CPU buffer
	page.pixels = static_cast<uint32_t *>(SDL_calloc(
		  static_cast<size_t>(ATLAS_SIZE) * ATLAS_SIZE, sizeof(uint32_t)));
	if (!page.pixels) {
		SDL_LogError(SDL_LOG_CATEGORY_ERROR,
		             "Failed to allocate CPU atlas page %u: %s", page_index,
		             SDL_GetError());
		return false;
	}

	page.skyline[0] = {0, 0, ATLAS_SIZE};
	page.skyline_count = 1;
	page.dirty_min_y = ATLAS_SIZE;
	page.dirty_max_y = 0;
	page.dirty = false;
	++atlas_page_count;
	return true;
}

bool TextCache::atlas_create_texture(uint16_t page_index) {
	if (page_index >= atlas_page_count || !renderer) {
		return false;
	}

	AtlasPage &page = atlas_pages[page_index];
	if (page.tex) {
		return true;
	}
	if (!page.pixels) {
		return false;
	}
	// GPU texture
	SDL_PropertiesID props = SDL_CreateProperties();
	if (!props) {
		SDL_LogError(SDL_LOG_CATEGORY_ERROR,
		             "Cannot create atlas texture properties: %s",
		             SDL_GetError());
		return false;
	}

	SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER,
	                      SDL_PIXELFORMAT_RGBA32);
	SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER,
	                      SDL_TEXTUREACCESS_STATIC);
	SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER,
	                      ATLAS_SIZE);
	SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER,
	                      ATLAS_SIZE);
	page.tex = SDL_CreateTextureWithProperties(renderer, props);
	SDL_DestroyProperties(props);

	if (!page.tex) {
		SDL_LogError(SDL_LOG_CATEGORY_ERROR,
		             "Glyph atlas page %u texture allocation failed: %s",
		             page_index, SDL_GetError());
		return false;
	}

	SDL_SetTextureBlendMode(page.tex, atlas_blend);
	SDL_SetTextureScaleMode(page.tex, SDL_SCALEMODE_LINEAR);
	// complete CPU page on first creation, this includes glyphs
	// loaded before the render thread needed page's texture
	if (!SDL_UpdateTexture(page.tex, nullptr, page.pixels,
	                       ATLAS_SIZE * static_cast<int>(sizeof(uint32_t)))) {
		SDL_LogError(SDL_LOG_CATEGORY_ERROR,
		             "Initial atlas page %u upload failed: %s", page_index,
		             SDL_GetError());
		SDL_DestroyTexture(page.tex);
		page.tex = nullptr;
		return false;
	}

	page.dirty = false;
	page.dirty_min_y = ATLAS_SIZE;
	page.dirty_max_y = 0;
	return true;
}

void TextCache::atlas_init(SDL_Renderer *r) {
	KLAPPT_PROFILE_SCOPE_N("TextCache::atlas_init");
	assert(r);
	assert(!renderer);

	renderer = r;
	atlas_blend = SDL_BLENDMODE_BLEND;

	// Keep the first page eagerly initialized, matching the original startup
	// behavior. Further pages allocate CPU storage only when they are needed;
	// their SDL textures are created lazily by atlas_flush() on this thread.
	if (!atlas_create_page(0) || !atlas_create_texture(0)) {
		SDL_LogError(SDL_LOG_CATEGORY_ERROR,
		             "Failed to initialize the first glyph atlas page");
		exit(-6);
	}
}

namespace {

// Find the lowest skyline height that can hold the rectangle at this node.
// waste is the area below the chosen top edge that becomes unusable.
bool skyline_fit(const TextCache::AtlasPage &atlas, uint32_t node_index,
                 uint16_t width, uint16_t height, uint16_t &out_y,
                 uint32_t &out_waste) {
	const auto &first = atlas.skyline[node_index];
	if (static_cast<uint32_t>(first.x) + width > TextCache::ATLAS_SIZE)
		return false;

	uint32_t y = first.y;
	uint32_t remaining = width;
	uint32_t waste = 0;

	for (uint32_t i = node_index; remaining > 0; ++i) {
		if (i >= atlas.skyline_count)
			return false;

		const auto &node = atlas.skyline[i];
		y = SDL_max(y, static_cast<uint32_t>(node.y));
		if (y + height > TextCache::ATLAS_SIZE)
			return false;

		const uint32_t covered =
			  SDL_min(remaining, static_cast<uint32_t>(node.width));
		waste += (y - node.y) * covered;
		remaining -= covered;
	}

	out_y = static_cast<uint16_t>(y);
	out_waste = waste;
	return true;
}

inline void skyline_remove_node(TextCache::AtlasPage &atlas, uint32_t index) {
	for (uint32_t i = index; i + 1 < atlas.skyline_count; ++i)
		atlas.skyline[i] = atlas.skyline[i + 1];
	--atlas.skyline_count;
}

} // namespace

namespace {

bool skyline_alloc(TextCache::AtlasPage &atlas, uint16_t w, uint16_t h,
                   uint16_t &rx, uint16_t &ry) {
	if (!atlas.skyline_count ||
	    atlas.skyline_count >= TextCache::AtlasPage::SKYLINE_NODE_MAX)
		return false;

	uint32_t best_index = UINT32_MAX;
	uint32_t best_top = UINT32_MAX;
	uint32_t best_waste = UINT32_MAX;
	uint32_t best_x = UINT32_MAX;

	for (uint32_t i = 0; i < atlas.skyline_count; ++i) {
		uint16_t fit_y = 0;
		uint32_t waste = 0;
		if (!skyline_fit(atlas, i, w, h, fit_y, waste))
			continue;

		const uint32_t top = static_cast<uint32_t>(fit_y) + h;
		const uint32_t x = atlas.skyline[i].x;
		if (top < best_top || (top == best_top && waste < best_waste) ||
		    (top == best_top && waste == best_waste && x < best_x)) {
			best_index = i;
			best_top = top;
			best_waste = waste;
			best_x = x;
		}
	}

	if (best_index == UINT32_MAX)
		return false;

	for (uint32_t i = atlas.skyline_count; i > best_index; --i)
		atlas.skyline[i] = atlas.skyline[i - 1];

	atlas.skyline[best_index] = {static_cast<uint16_t>(best_x),
	                             static_cast<uint16_t>(best_top), w};
	++atlas.skyline_count;

	for (uint32_t i = best_index + 1; i < atlas.skyline_count;) {
		const auto &previous = atlas.skyline[i - 1];
		auto &current = atlas.skyline[i];
		const int overlap =
			  static_cast<int>(previous.x) + previous.width - current.x;
		if (overlap <= 0)
			break;
		if (overlap >= current.width) {
			skyline_remove_node(atlas, i);
		} else {
			current.x = static_cast<uint16_t>(current.x + overlap);
			current.width = static_cast<uint16_t>(current.width - overlap);
			break;
		}
	}

	for (uint32_t i = 0; i + 1 < atlas.skyline_count;) {
		auto &left = atlas.skyline[i];
		const auto &right = atlas.skyline[i + 1];
		if (left.y == right.y) {
			left.width = static_cast<uint16_t>(left.width + right.width);
			skyline_remove_node(atlas, i + 1);
		} else {
			++i;
		}
	}

	rx = static_cast<uint16_t>(best_x + 1u);
	ry = static_cast<uint16_t>(best_top - h + 1u);
	return true;
}

} // namespace

bool TextCache::atlas_alloc(uint16_t w, uint16_t h, uint16_t &page_index,
                            uint16_t &rx, uint16_t &ry) {
	KLAPPT_PROFILE_SCOPE_N("TextCache::atlas_alloc");
	// 1px border on each side
	const uint32_t packed_w = static_cast<uint32_t>(w) + 2u;
	const uint32_t packed_h = static_cast<uint32_t>(h) + 2u;
	if (!packed_w || !packed_h || packed_w > ATLAS_SIZE ||
	    packed_h > ATLAS_SIZE || !renderer)
		return false;

	for (uint16_t i = 0; i < atlas_page_count; ++i) {
		if (skyline_alloc(atlas_pages[i], static_cast<uint16_t>(packed_w),
		                  static_cast<uint16_t>(packed_h), rx, ry)) {
			page_index = i;
			return true;
		}
	}

	if (atlas_page_count >= ATLAS_PAGE_MAX) {
		SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Glyph atlas is full (%u pages)",
		             ATLAS_PAGE_MAX);
		return false;
	}

	const uint16_t new_page = atlas_page_count;
	if (!atlas_create_page(new_page))
		return false;
	if (!skyline_alloc(atlas_pages[new_page], static_cast<uint16_t>(packed_w),
	                   static_cast<uint16_t>(packed_h), rx, ry)) {
		SDL_LogError(SDL_LOG_CATEGORY_ERROR,
		             "Failed to allocate glyph in new atlas page %u", new_page);
		return false;
	}

	page_index = new_page;
	return true;
}

TTF_Font *TextCache::get_font(uint16_t font_id, uint16_t font_size) {
	if (font_id < FontID::COUNT && font_size < FAST_FONT_MAX) {
		TTF_Font *cached = fast_fonts[font_id][font_size];
		if (cached) {
			return cached;
		}
	}

	for (auto &it : fonts) {
		if (it.second && it.first.font_size == font_size &&
		    it.first.font_id == font_id) {
			if (font_id < FontID::COUNT && font_size < FAST_FONT_MAX) {
				fast_fonts[font_id][font_size] = it.second;
			}
			return it.second;
		}
	}

	for (auto &it : fonts) {
		if (!it.second) {
			TTF_Font *font = TTF_CopyFont(base_fonts[font_id]);
			if (!font) {
				SDL_LogError(SDL_LOG_CATEGORY_ERROR,
				             "Cannot copy font id %u size %u: %s", font_id,
				             font_size, SDL_GetError());
				exit(-6);
			}
			TTF_SetFontSize(font, font_size);
			TTF_SetFontHinting(font, TTF_HINTING_NONE);

			it.first = {font_id, font_size};
			it.second = font;
			if (font_id < FontID::COUNT && font_size < FAST_FONT_MAX) {
				fast_fonts[font_id][font_size] = font;
			}
			return font;
		}
	}
	SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Font cache capacity exhausted");
	exit(-6);
}

int TextCache::get_font_ascent(uint16_t font_id, uint16_t font_size) {
	TTF_Font *font = get_font(font_id, font_size);
	return TTF_GetFontAscent(font);
}

int TextCache::get_font_height(uint16_t font_id, uint16_t font_size) {
	TTF_Font *font = get_font(font_id, font_size);
	return TTF_GetFontHeight(font);
}

const TextCache::GlyphEntry *TextCache::load_glyph(uint32_t codepoint,
                                                   uint16_t font_id,
                                                   uint16_t font_size) {
	KLAPPT_PROFILE_SCOPE_N("TextCache::load_glyph");

	if (glyph_pool_count >= GLYPH_POOL_MAX) {
		SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Glyph pool capacity exhausted!");
		return nullptr;
	}

	TTF_Font *font = get_font(font_id, font_size);

	int minx = 0, maxx = 0, miny = 0, maxy = 0, advance = 0;
	if (!TTF_GetGlyphMetrics(font, codepoint, &minx, &maxx, &miny, &maxy,
	                         &advance)) {
		advance = font_size / 2;
	}

	GlyphEntry g{};
	g.codepoint = codepoint;
	g.font_id = font_id;
	g.font_size = font_size;
	g.minx = static_cast<int16_t>(minx);
	g.maxy = static_cast<int16_t>(maxy);
	g.advance = static_cast<int16_t>(advance);

	// NOTE: space characters return null
	SDL_Surface *surf = TTF_RenderGlyph_Blended(font, codepoint, WHITE);
	if (surf && surf->w > 0 && surf->h > 0) {
		uint16_t page_index = ATLAS_PAGE_NONE;
		uint16_t rx = 0, ry = 0;
		if (atlas_alloc(static_cast<uint16_t>(surf->w),
		                static_cast<uint16_t>(surf->h), page_index, rx, ry)) {
			AtlasPage &page = atlas_pages[page_index];
			const auto *src_row = static_cast<const uint8_t *>(surf->pixels);
			uint32_t *dst_row =
				  page.pixels + (static_cast<size_t>(ry) * ATLAS_SIZE + rx);
			const size_t row_bytes =
				  static_cast<size_t>(surf->w) * sizeof(uint32_t);

			for (int y = 0; y < surf->h; ++y) {
				SDL_memcpy(dst_row, src_row, row_bytes);
				src_row += surf->pitch;
				dst_row += ATLAS_SIZE;
			}

			if (ry < page.dirty_min_y) {
				page.dirty_min_y = ry;
			}
			if (static_cast<uint32_t>(ry) + surf->h > page.dirty_max_y) {
				page.dirty_max_y = static_cast<uint16_t>(ry + surf->h);
			}
			page.dirty = true;

			g.page = page_index;
			g.rx = rx;
			g.ry = ry;
			g.w = static_cast<uint16_t>(surf->w);
			g.h = static_cast<uint16_t>(surf->h);
		}
		SDL_DestroySurface(surf);
	}

	const uint32_t pool_idx = glyph_pool_count++;
	glyph_pool[pool_idx] = g;
	const GlyphEntry *stable_ptr = &glyph_pool[pool_idx];

	constexpr uint32_t mask = GLYPH_HASH_SIZE - 1;
	uint32_t slot = hash_glyph_key(codepoint, font_id, font_size) & mask;
	while (glyph_hash_table[slot].pool_index != 0) {
		slot = (slot + 1) & mask;
	}

	glyph_hash_table[slot] = {.codepoint = codepoint,
	                          .font_id = font_id,
	                          .font_size = font_size,
	                          .pool_index = pool_idx};

	// if (codepoint < FAST_ASCII_MAX && font_id < FontID::COUNT &&
	//     font_size < FAST_FONT_MAX) {
	// 	// fast_ascii[font_id][font_size][codepoint] = stable_ptr;
	// 	fast_ascii[font_id][font_size][codepoint] = pool_idx;
	// }

	return stable_ptr;
}

const TextCache::GlyphEntry *
TextCache::get_glyph(uint32_t codepoint, uint16_t font_id, uint16_t font_size) {
	// if (codepoint < FAST_ASCII_MAX && font_id < FontID::COUNT &&
	//     font_size < FAST_FONT_MAX) {
	// 	const GlyphEntry *g = fast_ascii[font_id][font_size][codepoint];
	// 	if (g)
	// 		return g;
	// 	return load_glyph(codepoint, font_id, font_size);
	// }
	//
	// // Non-ASCII pathxpr uint32_t mask = GLYPH_HASH_SIZE - 1;
	constexpr uint32_t mask = GLYPH_HASH_SIZE - 1;
	uint32_t slot = hash_glyph_key(codepoint, font_id, font_size) & mask;

	while (glyph_hash_table[slot].pool_index != 0) {
		const auto &entry = glyph_hash_table[slot];

		if (entry.codepoint == codepoint && entry.font_id == font_id &&
		    entry.font_size == font_size) {
			return &glyph_pool[entry.pool_index];
		}

		slot = (slot + 1) & mask;
	}

	return load_glyph(codepoint, font_id, font_size);
}

Clay_Dimensions TextCache::measure_text(Clay_StringSlice slice,
                                        Clay_TextElementConfig *config) {
	if (slice.length <= 0) [[unlikely]] {
		return {0.0f, static_cast<float>(config->fontSize)};
	}

	if (slice.length == 1 && slice.chars[0] == ' ') {
		const auto font_size = config->fontSize;
		const auto *g = get_glyph(' ', config->fontId, font_size);
		return {static_cast<float>(g ? g->advance : (font_size / 3.0f)),
		        static_cast<float>(font_size)};
	}

	KLAPPT_PROFILE_SCOPE_N("TextCache::measure_text");
	const auto font_size = config->fontSize;

	float width = 0.0f;
	const char *ptr = slice.chars;
	size_t remaining = static_cast<size_t>(slice.length);

	while (remaining > 0) {
		const Uint32 cp = SDL_StepUTF8(&ptr, &remaining);
		if (!cp) [[unlikely]] {
			break;
		}
		const auto *g = get_glyph(cp, config->fontId, font_size);
		width += g ? static_cast<float>(g->advance)
		           : (static_cast<float>(font_size) * 0.5f);
	}

	return {width,
	        static_cast<float>(get_font_height(config->fontId, font_size))};
}

void TextCache::measure_string(StrView str, uint16_t font_id,
                               uint16_t font_size, int *out_w, int *out_h) {
	Clay_StringSlice slice{static_cast<int32_t>(str.size), str.data};
	Clay_TextElementConfig config{.fontId = font_id, .fontSize = font_size};
	const Clay_Dimensions dims = measure_text(slice, &config);
	if (out_w)
		*out_w = static_cast<int>(dims.width);
	if (out_h)
		*out_h = static_cast<int>(dims.height);
}

void TextCache::draw_string(SDL_Renderer *r, StrView str, uint16_t font_id,
                            uint16_t font_size, float x, float y,
                            SDL_Color color) {
	float pen_x = SDL_roundf(x);
	const float line_y = SDL_roundf(y);
	const SDL_FColor fc{color.r / 255.0f, color.g / 255.0f, color.b / 255.0f,
	                    color.a / 255.0f};

	constexpr float PW = static_cast<float>(ATLAS_SIZE);
	const char *ptr = str.data;
	size_t remaining = str.size;

	SDL_Vertex verts[4 * 64];
	int inds[6 * 64];
	int nv = 0, ni = 0;
	uint16_t batch_page = ATLAS_PAGE_NONE;

	auto flush = [&]() {
		if (ni == 0) {
			return;
		}

		atlas_flush_one_page(batch_page);
		if (batch_page < atlas_page_count && atlas_pages[batch_page].tex) {
			SDL_RenderGeometry(r, atlas_pages[batch_page].tex, verts, nv, inds,
			                   ni);
		}
		nv = 0;
		ni = 0;
		batch_page = ATLAS_PAGE_NONE;
	};

	while (remaining > 0) {
		const Uint32 cp = SDL_StepUTF8(&ptr, &remaining);
		if (!cp)
			break;
		const auto *g = get_glyph(cp, font_id, font_size);
		if (!g)
			continue;

		if (g->w > 0 && g->h > 0 && g->page != ATLAS_PAGE_NONE &&
		    g->page < atlas_page_count) {
			if (batch_page != ATLAS_PAGE_NONE && batch_page != g->page) {
				flush();
			}
			batch_page = g->page;

			const float gx =
				  pen_x + (g->minx < 0 ? static_cast<float>(g->minx) : 0.0f);
			const float gy = line_y;
			const float gw = static_cast<float>(g->w);
			const float gh = static_cast<float>(g->h);

			const float u0 = static_cast<float>(g->rx) / PW;
			const float v0 = static_cast<float>(g->ry) / PW;
			const float u1 = static_cast<float>(g->rx + g->w) / PW;
			const float v1 = static_cast<float>(g->ry + g->h) / PW;

			const int b = nv;
			verts[nv++] = SDL_Vertex{{gx, gy}, fc, {u0, v0}};
			verts[nv++] = SDL_Vertex{{gx + gw, gy}, fc, {u1, v0}};
			verts[nv++] = SDL_Vertex{{gx + gw, gy + gh}, fc, {u1, v1}};
			verts[nv++] = SDL_Vertex{{gx, gy + gh}, fc, {u0, v1}};

			inds[ni++] = b;
			inds[ni++] = b + 1;
			inds[ni++] = b + 2;
			inds[ni++] = b;
			inds[ni++] = b + 2;
			inds[ni++] = b + 3;

			if (nv >= 4 * 60) {
				flush();
			}
		}
		pen_x += static_cast<float>(g->advance);
	}

	flush();
}

bool TextCache::prewarm(Arr<uint16_t, 6> sizes, int count) {
	KLAPPT_PROFILE_SCOPE_N("TextCache::prewarm");
	static constexpr uint16_t fonts[] = {FontID::MAIN};
	static constexpr uint32_t german_chars[] = {
		  0x00E4u, 0x00F6u, 0x00FCu, 0x00C4u, 0x00D6u, 0x00DCu, 0x00DFu,
	};
	constexpr Size FONTS_COUNT = sizeof(fonts) / sizeof(fonts[0]);
	constexpr Size GERMAN_COUNT =
		  sizeof(german_chars) / sizeof(german_chars[0]);

	static Size font_idx = 0;
	static Size size_idx = 0;
	static uint32_t ch = 33; // from `!`
	static Size german_idx = 0;

	for (; font_idx < FONTS_COUNT; ++font_idx) {
		const auto font = fonts[font_idx];

		for (; size_idx < sizes.size(); ++size_idx) {
			const auto sz = sizes[size_idx];

			// some ASCII
			for (; ch <= 126 // to `~`
			       && count > 0;
			     ++ch, --count) {
				get_glyph(ch, font, sz);
			}
			if (count <= 0 && ch <= 126) {
				return true;
			}

			// ä, ö, ü, Ä, Ö, Ü, ß
			for (; german_idx < GERMAN_COUNT && count > 0;
			     ++german_idx, --count) {
				get_glyph(german_chars[german_idx], font, sz);
			}
			if (count <= 0 && german_idx < GERMAN_COUNT) {
				return true;
			}

			// reset cursor for the next font size
			ch = 32;
			german_idx = 0;
		}

		size_idx = 0;
	}

	return false;
}
