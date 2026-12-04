#pragma once

#include <SDL3/SDL.h>
#include <SDL3_ttf/SDL_ttf.h>
#include <clay/clay.h>

#include "base/arr.h"
#include "base/hash.h"
#include "base/pair.h"
#include "base/str_view.h"

namespace FontID {
constexpr uint16_t MAIN{0u};
constexpr uint16_t ICONS{1u};
constexpr uint16_t MONOSPACE_REGULAR{2u};
constexpr uint16_t MONOSPACE_BOLD{3u};
constexpr uint16_t ARABIC_MAIN{4u};
constexpr uint16_t COUNT{5u};
} // namespace FontID

struct TextCache {
	using Idx = Hash;
	using Size = uint32_t;

	constexpr static uint32_t GLYPH_HASH_SIZE = 1u << 13;
	constexpr static uint32_t GLYPH_POOL_MAX = GLYPH_HASH_SIZE / 2;

	constexpr static uint16_t ATLAS_PAGE_NONE = 0xFFFFu;
	constexpr static uint16_t ATLAS_SIZE = 1024u;
	constexpr static uint16_t ATLAS_PAGE_MAX = 8u;

	constexpr static uint16_t FAST_FONT_MAX = 1u << 7; // up to size 128
	// constexpr static uint32_t FAST_ASCII_MAX = 128u;

	// -------------------------------------------------------------------------
	// Glyph Representation
	// -------------------------------------------------------------------------
	struct GlyphEntry {
		uint32_t codepoint{0};
		uint16_t font_id{0};
		uint16_t font_size{0};
		uint16_t page{ATLAS_PAGE_NONE};
		uint16_t rx{0}, ry{0}; // Position in texture atlas
		uint16_t w{0}, h{0};   // Size in pixels
		int16_t minx{0};       // Left bearing offset from pen_x
		int16_t maxy{0};       // Top offset relative to baseline
		int16_t advance{0};    // Horizontal pen advance
	};

	// -------------------------------------------------------------------------
	// Atlas skyline allocator
	// -------------------------------------------------------------------------
	struct AtlasPage {
		constexpr static uint32_t SKYLINE_NODE_MAX = GLYPH_POOL_MAX;

		SDL_Texture *tex{nullptr};
		uint32_t *pixels{nullptr};

		struct SkylineNode {
			uint16_t x{0}, y{0}, width{0};
		};
		SkylineNode skyline[SKYLINE_NODE_MAX]{};
		uint32_t skyline_count{0};

		uint16_t dirty_min_y{ATLAS_SIZE};
		uint16_t dirty_max_y{0};
		bool dirty{false};
	};

	uint64_t current_ticks{0};
	uint64_t frame_index{0};

	void set_time(uint64_t ticks_ms) {
		current_ticks = ticks_ms;
		++frame_index;
	}

	GlyphEntry glyph_pool[GLYPH_POOL_MAX]{};
	uint32_t glyph_pool_count{1}; // Index 0 reserved for null

	struct HashSlot {
		uint32_t codepoint{0};
		uint16_t font_id{0};
		uint16_t font_size{0};
		uint32_t pool_index{0}; // 0 = empty
	};
	HashSlot glyph_hash_table[GLYPH_HASH_SIZE]{};

	// uint16_t fast_ascii[FontID::COUNT][FAST_FONT_MAX][FAST_ASCII_MAX]{};

	// -------------------------------------------------------------------------
	// Font Cache
	// -------------------------------------------------------------------------
	struct FontKey {
		uint16_t font_id;
		uint16_t font_size;
	};
	using FontEntry = Pair<FontKey, TTF_Font *>;
	TTF_Font *base_fonts[FontID::COUNT]{};
	Arr<FontEntry, 96> fonts{};
	TTF_Font *fast_fonts[FontID::COUNT][FAST_FONT_MAX]{};

	// -------------------------------------------------------------------------
	// Atlas Pages
	// -------------------------------------------------------------------------
	Arr<AtlasPage, ATLAS_PAGE_MAX> atlas_pages{};
	uint16_t atlas_page_count{0};
	SDL_Renderer *renderer{nullptr};
	SDL_BlendMode atlas_blend{SDL_BLENDMODE_BLEND};

	// flushing may lazily create SDL textures.
	void atlas_flush_all();
	void atlas_flush_one_page(uint16_t page);

	// -------------------------------------------------------------------------
	// API
	// -------------------------------------------------------------------------

	// initializes only the first page
	void atlas_init(SDL_Renderer *r);
	bool prewarm(Arr<uint16_t, 6> sizes, int count);

	TTF_Font *get_font(uint16_t font_id, uint16_t font_size);
	int get_font_ascent(uint16_t font_id, uint16_t font_size);
	int get_font_height(uint16_t font_id, uint16_t font_size);

	const GlyphEntry *get_glyph(uint32_t codepoint, uint16_t font_id,
	                            uint16_t font_size);

	Clay_Dimensions measure_text(Clay_StringSlice slice,
	                             Clay_TextElementConfig *config);
	void measure_string(StrView str, uint16_t font_id, uint16_t font_size,
	                    int *out_w, int *out_h);

	// Immediate string draw
	void draw_string(SDL_Renderer *r, StrView str, uint16_t font_id,
	                 uint16_t font_size, float x, float y, SDL_Color color);

	// -------------------------------------------------------------------------
	// Internals
	// -------------------------------------------------------------------------
	bool atlas_alloc(uint16_t w, uint16_t h, uint16_t &page, uint16_t &rx,
	                 uint16_t &ry);
	bool atlas_create_page(uint16_t page);
	bool atlas_create_texture(uint16_t page);
	const GlyphEntry *load_glyph(uint32_t codepoint, uint16_t font_id,
	                             uint16_t font_size);
};
