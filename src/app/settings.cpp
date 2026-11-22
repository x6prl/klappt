#include "settings.h"
#include "SDL3/SDL_log.h"
#include <algorithm>
#include <cstdint>

namespace settings_v0 {

struct Settings {
	uint8_t version{0};
	uint8_t _reserved[3]{};
	Theme::Type theme_type{};
	Lang tr_language = lang_ru;

	/*
	 * FEATURES
	 */
	// subdicts
	bool is_subdict_de{false};
	bool is_subdict_en{false};
	// global features
	bool is_using_suggestions{false};
	// displaying
	bool is_mark_verb_aux_sein{true};
	bool is_mark_verb_irregular{true};
	bool is_mark_verb_separable_prefix{true};
	bool is_mark_verb_type{false};
	bool is_mark_adj_type{false};
	bool is_show_ipa{false};
	bool is_show_origin{false};
	bool is_show_noun_plural_as_suffix{false};
	bool is_show_dictionary_search_only_translations_button{false};
	// modules
	bool is_module_tts{true};
	bool is_module_asr{false};

	uint8_t exercise_round_size{5};

	uint8_t default_screen{0};

	DensityMode density{DensityMode::Normal};
	FontScaleLevel font_scale{FontScaleLevel::Normal};

	int32_t onboarding_stage{0};
};
} // namespace settings_v0

static_assert(std::is_trivially_copyable_v<settings_v0::Settings>);
static_assert(std::is_trivially_copyable_v<Settings>);

bool Settings::decode(const void *src, Size size, Settings *dst) {
	uint8_t got_ver_byte = *(uint8_t *)src;
	switch (*(uint8_t *)src) {
	case 0: {
		SDL_Log("Migrating settings.dat from version %d to version %d",
		        (int)got_ver_byte, (int)CURRENT_VERSION);
		if (size != sizeof(settings_v0::Settings)) {
			SDL_Log("Invalid v0 settings size: expected %" PRSize
			        ", got %" PRSize,
			        sizeof(settings_v0::Settings), size);
			return false;
		}

		settings_v0::Settings old{};
		memcpy(&old, src, size);

		// fields shared
		dst->theme_type = old.theme_type;
		dst->tr_language = old.tr_language;

		dst->is_subdict_de = old.is_subdict_de;
		dst->is_subdict_en = old.is_subdict_en;
		dst->is_using_suggestions = old.is_using_suggestions;

		dst->is_mark_verb_aux_sein = old.is_mark_verb_aux_sein;
		dst->is_mark_verb_irregular = old.is_mark_verb_irregular;
		dst->is_mark_verb_separable_prefix = old.is_mark_verb_separable_prefix;
		dst->is_mark_verb_type = old.is_mark_verb_type;
		dst->is_mark_adj_type = old.is_mark_adj_type;

		dst->is_show_ipa = old.is_show_ipa;
		dst->is_show_origin = old.is_show_origin;
		dst->is_show_noun_plural_as_suffix = old.is_show_noun_plural_as_suffix;
		dst->is_show_dictionary_search_only_translations_button =
			  old.is_show_dictionary_search_only_translations_button;

		dst->is_module_tts = old.is_module_tts;
		dst->is_module_asr = old.is_module_asr;

		dst->exercise_round_size = old.exercise_round_size;
		dst->default_screen = old.default_screen;
		dst->density = old.density;
		dst->font_scale = old.font_scale;
		dst->onboarding_stage = old.onboarding_stage;

		// new fields retain their default values
		// because it is default-initialized in AppContext
		// only set new version
		// dst->version = CURRENT_VERSION;

		SDL_Log("Migrated settings.dat from version %d to version %d",
		        (int)got_ver_byte, (int)CURRENT_VERSION);

		return true;
		break;
	}
	case CURRENT_VERSION: {
		if (size != sizeof(Settings)) {
			SDL_Log("Invalid settings v%d size: expected %" PRSize
			        ", got %" PRSize,
			        CURRENT_VERSION, sizeof(Settings), size);
			return false;
		}

		memcpy(dst, src, std::min(sizeof(Settings), (size_t)size));
		return true;
	}
	default:
		SDL_Log("Unsupported settings version: %d", (int)got_ver_byte);
		return false;
		break;
	}
	return false;
}
