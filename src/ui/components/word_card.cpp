#include "word_card.h"

#include <SDL3/SDL_log.h>

#include "app/app_context.h"
#include "app/sizes.h"
#include "app/textcache.h"
#include "app/themes.h"
#include "app/tslt.h"
#include "base/profiler.h"
#include "base/str_builder.h"
#include "base/str_view.h"
#include "domain/grammar.h"
#include "domain/word.h"
#include "ui/components/button.h"
#include "ui/translations/langs.h"
#include "ui/trs.h"

namespace {

void word_main(Clay_ElementId id, AppContext *ctx, const Word &w,
               Clay_Color color, uint16_t font_size, uint16_t gap) {
	StrView pre{};
	StrView main{};
	StrView post{};
	switch (w.type) {
	case WordType::Noun:
		if (w.n.gender != Gender::none)
			pre = gender_to_article_nominative_strview(w.n.gender);
		main = w.n.lemma;
		post = w.n.plural_suffix;
		break;
	case WordType::Verb:
		if (ctx->settings.is_mark_verb_separable_prefix &&
		    w.v.separable_prefix_size) {
			auto i = w.v.infinitive;
			main = StrBuilder::concat(
				  ctx->arena_frame, i.slice(0, w.v.separable_prefix_size),
				  "|"_v, i.slice(w.v.separable_prefix_size));
		} else {
			main = w.v.infinitive;
		}
		if (ctx->settings.is_mark_verb_irregular &&
		    grammar::is_irrregular(w.v)) {
			post = "!"_v;
			// auto s = word_to_lexeme_str(ctx->arena_frame, ctx->arena_frame,
			// w);
			//
			// SDL_Log(StrView_Fmt, StrView_Arg(s));
		}
		if (ctx->settings.is_mark_verb_aux_sein && grammar::is_aux_sein(w.v)) {
			post = StrView::concat(ctx->arena_frame, post, "*"_v);
		}
		if (!post && ctx->settings.is_mark_verb_type) {
			post = "ᵛ"_v;
		}
		break;
	case WordType::Adj:
		main = w.a.lemma;
		if (ctx->settings.is_mark_adj_type) {
			post = "ᵃ"_v;
		}
		break;
	case WordType::Phrase:
		main = w.p.text;
		break;
	default:
		break;
	}
	CLAY(id, {
				   .layout =
						 {
							   .sizing = {CLAY_SIZING_PERCENT(0.5f),
	                                      CLAY_SIZING_GROW(0)},
							   .childGap = gap,
							   .childAlignment = {CLAY_ALIGN_X_LEFT,
	                                              CLAY_ALIGN_Y_CENTER},
						 },
				   .clip = {.horizontal = true},
			 }) {
		auto pcolor = color;
		pcolor.a *= 0.5f;
		if (pre)
			CLAY_TEXT(pre.to_clay_string(),
			          CLAY_TEXT_CONFIG({
							.textColor = pcolor,
							.fontId = FontID::MAIN,
							.fontSize = font_size,
							.wrapMode = CLAY_TEXT_WRAP_NONE,
					  }));
		if (main)
			CLAY_TEXT(main.to_clay_string(),
			          CLAY_TEXT_CONFIG({
							.textColor = color,
							.fontId = FontID::MAIN,
							// .fontId = FontID::MONOSPACE_REGULAR,
							.fontSize = font_size,
							.wrapMode = CLAY_TEXT_WRAP_NONE,
					  }));
		if (post)
			CLAY_TEXT(post.to_clay_string(),
			          CLAY_TEXT_CONFIG({
							.textColor = pcolor,
							.fontId = FontID::MAIN,
							.fontSize = font_size,
							.wrapMode = CLAY_TEXT_WRAP_NONE,
					  }));
	}
}

uint16_t translation_font_id(const AppContext *ctx) {
	return ctx->settings.tr_language == lang_ar ? FontID::ARABIC_MAIN
	                                            : FontID::MAIN;
}

void word_second_col(Arena &a, Clay_ElementId id, StrView translations_plain,
                     Clay_Color color, uint16_t font_size, uint16_t font_id) {
	CLAY(id,
	     {
			   .layout =
					 {
						   .sizing = {CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0)},
						   .childAlignment = {CLAY_ALIGN_X_LEFT,
	                                          CLAY_ALIGN_Y_CENTER},
					 },
			   .clip = {.horizontal = true},
		 }) {
		auto trs =
			  StrBuilder{word_translations_split_all(a, translations_plain)}
					.join(a, ", "_v);
		CLAY_TEXT(trs.to_clay_string(), CLAY_TEXT_CONFIG({
											  .textColor = color,
											  .fontId = font_id,
											  .fontSize = font_size,
											  .wrapMode = CLAY_TEXT_WRAP_NONE,
										}));
	}
}

} // namespace

TapScrollLongTap::State word_card_dictionary(AppContext *ctx, Clay_ElementId id,
                                             const Word &w) {
	KLAPPT_PROFILE_SCOPE_N("word_card_for_words_list");
	TapScrollLongTap::State ret{TapScrollLongTap::State::FingerUp};
	auto is_usual_card = !w.in_learning_list;

	uint16_t border_width =
		  is_usual_card ? 0u
						: static_cast<uint16_t>(
								sizes()->scale > 1.f ? sizes()->scale : 1u);
	CLAY(id,
	     {
			   .layout =
					 {
						   .sizing = {CLAY_SIZING_GROW(0),
	                                  CLAY_SIZING_FIXED(
											sizes()->dim.word_card_height)},
						   .padding = sizes()->pad.list_item,
						   .childGap = sizes()->space.sm,
						   .childAlignment = {CLAY_ALIGN_X_LEFT,
	                                          CLAY_ALIGN_Y_CENTER},
					 },
			   .backgroundColor = is_usual_card ? theme()->surfaceContainer
	                                            : theme()->surfaceContainerHigh,
			   .cornerRadius = sizes()->radius.md,
			   .border =
					 {
						   .color = is_usual_card ? theme()->surfaceContainer
	                                              : theme()->secondary,
						   .width = CLAY_BORDER_OUTSIDE(border_width),
					 },
		 }) {
		auto col = is_usual_card ? theme()->onSurfaceContainer
		                         : theme()->onSurfaceContainerHigh;
		word_main(CLAY_IDI("Main", w.word_id.value), ctx, w, col,
		          sizes()->font.body_md, sizes()->space.xs);

		auto tr_plain = w.translations_raw;
		word_second_col(ctx->arena_frame, CLAY_IDI("SecondCol", id.id),
		                tr_plain, col, sizes()->font.body_sm,
		                translation_font_id(ctx));

		if (ctx->tslt.is_tap_or_longtap()) {
			auto el_data = Clay_GetElementData(id);
			ret = el_data.found &&
			                  ctx->tslt.is_started_inside(
									el_data.boundingBox) &&
			                  Clay_Hovered()
			            ? ctx->tslt.state
			            : ret;
		}
	}
	return ret;
}

bool word_card_suggestions(AppContext *ctx, Clay_ElementId id, const Word &w) {
	KLAPPT_PROFILE_SCOPE_N("word_card_tap");
	bool ret{false};
	auto is_usual_card = !w.in_learning_list;

	uint16_t border_width =
		  is_usual_card ? 0u
						: static_cast<uint16_t>(
								sizes()->scale > 1.f ? sizes()->scale : 1u);
	CLAY(id,
	     {
			   .layout =
					 {
						   .sizing = {CLAY_SIZING_GROW(0),
	                                  CLAY_SIZING_FIXED(
											sizes()->dim.word_card_height)},
						   .padding = sizes()->pad.list_item,
						   .childGap = sizes()->space.sm,
						   .childAlignment = {CLAY_ALIGN_X_LEFT,
	                                          CLAY_ALIGN_Y_CENTER},
					 },
			   .backgroundColor = is_usual_card ? theme()->surfaceContainer
	                                            : theme()->surfaceContainerHigh,
			   .cornerRadius = sizes()->radius.md,
			   .border = {.color = is_usual_card ? theme()->surfaceContainer
	                                             : theme()->secondary,
	                      .width = CLAY_BORDER_OUTSIDE(border_width)},
		 }) {
		auto col = is_usual_card ? theme()->onSurfaceContainer
		                         : theme()->onSurfaceContainerHigh;
		word_main(CLAY_IDI("Main", w.word_id.value), ctx, w, col,
		          sizes()->font.body_md, sizes()->space.xs);

		auto trs_plain = w.translations_raw;
		word_second_col(ctx->arena_frame, CLAY_IDI("SecondCol", id.id),
		                trs_plain, col, sizes()->font.body_sm,
		                translation_font_id(ctx));

		if (ctx->tslt.is_tap()) {
			auto el_data = Clay_GetElementData(id);
			ret = el_data.found &&
			      ctx->tslt.is_started_and_ended_inside(el_data.boundingBox);
		}
	}
	return ret;
}

// tapped, longtapped
TapScrollLongTap::State word_card_learning_list(AppContext *ctx,
                                                Clay_ElementId id,
                                                const Word &w, int due_mark) {
	KLAPPT_PROFILE_SCOPE_N("word_card_with_due");
	TapScrollLongTap::State ret{TapScrollLongTap::State::FingerUp};

	CLAY(id,
	     {
			   .layout =
					 {
						   .sizing = {CLAY_SIZING_GROW(0),
	                                  CLAY_SIZING_FIXED(
											sizes()->dim.word_card_height)},
						   .padding = sizes()->pad.list_item,
						   .childGap = sizes()->space.sm,
						   .childAlignment = {CLAY_ALIGN_X_LEFT,
	                                          CLAY_ALIGN_Y_CENTER},
					 },
			   .backgroundColor = theme()->surfaceContainer,
			   .cornerRadius = sizes()->radius.md,
			   // .border = {.color = is_usual_card ? theme()->surfaceContainer
	           //                                         : theme()->secondary,
	           // .width = CLAY_BORDER_OUTSIDE(udpi(1.f))},
		 }) {
		auto col = theme()->onSurfaceContainer;
		word_main(CLAY_IDI("Main", w.word_id.value), ctx, w, col,
		          sizes()->font.body_md, sizes()->space.xs);

		CLAY(CLAY_IDI("SecondColWrapper", id.id),
		     {
				   .layout =
						 {
							   .sizing = {CLAY_SIZING_GROW(0),
		                                  CLAY_SIZING_FIXED(
												sizes()->dim.word_card_height)},
							   .padding = sizes()->pad.list_item,
							   .childAlignment = {CLAY_ALIGN_X_LEFT,
		                                          CLAY_ALIGN_Y_CENTER},
						 },
				   .backgroundColor = theme()->surfaceContainer,
			 }) {
			auto trs_plain = w.translations_raw;
			word_second_col(ctx->arena_frame, CLAY_IDI("SecondCol", id.id),
			                trs_plain, col, sizes()->font.body_sm,
			                translation_font_id(ctx));
		}
		StrView already_should_icon = Icons::ENVELOPE;
		if (due_mark < 0) {
			auto color_due = theme()->primary;
			color_due.a = 255.f;
			CLAY_TEXT(
				  already_should_icon.to_clay_string(),
				  CLAY_TEXT_CONFIG({
						.textColor = color_due,
						.fontId = FontID::ICONS,
						.fontSize = static_cast<uint16_t>(sizes()->dim.icon_sm),
						.wrapMode = CLAY_TEXT_WRAP_NONE,
				  }));
		} else {
			auto color_wait = theme()->secondary;
			color_wait.a = 255.f;
			// TODO: cache it
			auto min = due_mark / 60;
			auto hours = due_mark / (60 * 60);
			auto days = due_mark / (60 * 60 * 24);
			auto weeks = due_mark / (60 * 60 * 24 * 7);
			auto to_draw = min;
			StrView time_ch = tr()->ui_minute_1c;
			if (!weeks) {
				if (!days) {
					if (hours) {
						to_draw = hours;
						time_ch = tr()->ui_hour_1c;
					} else {
						if (!min) {
							to_draw = due_mark;
							time_ch = tr()->ui_second_1c;
						}
					}
				} else {
					to_draw = days;
					time_ch = tr()->ui_day_1c;
				}
			} else {
				to_draw = weeks;
				time_ch = tr()->ui_week_1c;
			}
			already_should_icon = StrView::concat(
				  ctx->arena_frame,
				  StrView::from_number(ctx->arena_frame, to_draw), time_ch);

			// SDL_Log("due_mark %d %d %d", due_mark, min, hours);
			// SDL_Log("already " StrView_Fmt, StrView_Arg(already));
			CLAY_TEXT(already_should_icon.to_clay_string(),
			          CLAY_TEXT_CONFIG({
							.textColor = color_wait,
							.fontId = FontID::MAIN,
							// .fontId = FontID::ICONS,
							.fontSize = sizes()->font.label_md,
							.wrapMode = CLAY_TEXT_WRAP_NONE,
					  }));
		}

		if (ctx->tslt.is_tap_or_longtap()) {
			auto el_data = Clay_GetElementData(id);
			ret = el_data.found && ctx->tslt.is_started_and_ended_inside(
										 el_data.boundingBox)
			            ? ctx->tslt.state
			            : ret;
		}
	}
	return ret;
}
