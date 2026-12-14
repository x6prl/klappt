#pragma once

#include <SDL3/SDL_log.h>
#include <clay/clay.h>

#include "app/app_context.h"
#include "app/sizes.h"
#include "app/themes.h"
#include "app/worker.h"
#include "base/profiler.h"
#include "base/str_view.h"

namespace Icons {
constexpr auto COPY = ""_v;
constexpr auto EDIT = ""_v;
constexpr auto REMOVE = ""_v;
constexpr auto NEXT = ""_v;
constexpr auto PLAY = ""_v;
constexpr auto STOP = ""_v;
constexpr auto SAVE = ""_v;
constexpr auto CIRCLE_HALF = ""_v;
constexpr auto CIRCLE_FILLED = ""_v;
constexpr auto CIRCLE_CHECK = ""_v;
constexpr auto CIRCLE_EXCLAMATION = ""_v;
constexpr auto ROTATE_LEFT = ""_v;
constexpr auto CHEVRON_UP = ""_v;
constexpr auto CHEVRON_DOWN = ""_v;
constexpr auto ROTATE = ""_v;
constexpr auto BACK = ""_v;
constexpr auto CLEAR = ""_v;
constexpr auto ENVELOPE = ""_v;
} // namespace Icons

struct MobileButtonStyle {
	bool fill_width{false};
	float min_width{0.0f};
	float height{
		  0.0f}; // Resolved in factory from sizes()->dim.min_touch_target
	uint16_t padding_x{0};     // Resolved in factory from sizes()->space.lg
	uint16_t padding_y{0};     // Resolved in factory from sizes()->space.sm
	float corner_radius{0.0f}; // Resolved in factory from sizes()->radius.md
	uint16_t font_size{0};     // Resolved in factory from sizes()->font.body_md
	uint16_t font_id{FontID::MAIN};
	uint16_t border_width{0};
	Clay_LayoutAlignmentX text_align{CLAY_ALIGN_X_CENTER};
	Clay_Color background{};
	Clay_Color background_pressed{};
	Clay_Color border{};
	Clay_Color border_pressed{};
	Clay_Color text{};
	Clay_Color text_pressed{};
};

struct MobileButtonResult {
	bool held{};
	bool tapped{};
	bool long_tapped{};

	bool activated() const {
		if (tapped) {
			Worker::send_haptic_feedback(tctx()->app_ctx);
		}
		return tapped || long_tapped;
	}
};

inline Clay_Color mobile_button_mix(Clay_Color lhs, Clay_Color rhs, float t) {
	if (t < 0.0f) {
		t = 0.0f;
	} else if (t > 1.0f) {
		t = 1.0f;
	}

	auto mix = [t](float a, float b) -> float { return a + (b - a) * t; };

	return {mix(lhs.r, rhs.r), mix(lhs.g, rhs.g), mix(lhs.b, rhs.b),
	        mix(lhs.a, rhs.a)};
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"

inline MobileButtonStyle mobile_button_style_base() {
	const Sizes *s = sizes();
	return {
		  .height = s->dim.min_touch_target,
		  .padding_x = s->space.lg,
		  .padding_y = s->space.sm,
		  .corner_radius = s->radius.md.topLeft,
		  .font_size = s->font.body_md,
		  .font_id = FontID::MAIN,
		  .border_width = 0,
		  .text_align = CLAY_ALIGN_X_CENTER,
	};
}

inline MobileButtonStyle mobile_button_style_primary() {
	const Theme *t = theme();
	MobileButtonStyle style = mobile_button_style_base();
	style.background = t->primary;
	style.background_pressed = mobile_button_mix(t->primary, t->shadow, 0.24f);
	style.border = t->primary;
	style.border_pressed = mobile_button_mix(t->primary, t->shadow, 0.32f);
	style.text = t->onPrimary;
	style.text_pressed = t->onPrimary;
	return style;
}

inline MobileButtonStyle mobile_button_style_surface_container_high() {
	const Theme *t = theme();
	MobileButtonStyle style = mobile_button_style_base();
	style.border_width = 1;
	style.background = t->surfaceContainerHigh;
	style.background_pressed = mobile_button_mix(
		  t->surfaceContainerHigh, t->onSurfaceContainerHigh, 0.12f);
	style.border = t->outline;
	style.border_pressed =
		  mobile_button_mix(t->outline, t->onSurfaceContainerHigh, 0.24f);
	style.text = t->onSurfaceContainerHigh;
	style.text_pressed = t->onSurfaceContainerHigh;
	return style;
}

inline MobileButtonStyle mobile_button_style_app_bar() {
	const Theme *t = theme();
	const Sizes *s = sizes();

	return {
		  .min_width = s->dim.action_btn_size,
		  .height = s->dim.action_btn_size,
		  .padding_x = s->space.xs,
		  .padding_y = s->space.xs,
		  .corner_radius = s->radius.md.topLeft,
		  .font_size = static_cast<uint16_t>(s->dim.icon_md),
		  .font_id = FontID::ICONS,
		  .border_width = 0,
		  .background = {0, 0, 0, 0},
		  .background_pressed =
				mobile_button_mix(t->onPrimary, t->primary, 0.82f),
		  .border = {0, 0, 0, 0},
		  .border_pressed = {0, 0, 0, 0},
		  .text = t->onSurfaceContainerLow,
		  .text_pressed = t->onSurfaceContainerLow,
	};
}
inline MobileButtonResult mobile_button_state(const AppContext *ctx,
                                              Clay_ElementId id) {
	const bool hit = Clay_PointerOver(id);
	const bool held = hit && (ctx->tslt.state == TapScrollLongTap::FingerDown ||
	                          ctx->tslt.state == TapScrollLongTap::LongTap);
	return {
		  .held = held,
		  .tapped = hit && ctx->tslt.is_tap(),
		  .long_tapped = hit && ctx->tslt.is_longtap(),
	};
}

inline MobileButtonResult
mobile_button(AppContext *ctx, Clay_ElementId id, StrView label,
              const MobileButtonStyle &style =
                    mobile_button_style_surface_container_high()) {
	KLAPPT_PROFILE_SCOPE_N("mobile_button");
	const uint16_t padding_x = style.padding_x;
	const uint16_t padding_y = style.padding_y;
	const uint16_t border_width = style.border_width;
	const uint16_t font_size = style.font_size;
	const float min_width = style.min_width;
	const float height = style.height;
	const float corner_radius = style.corner_radius;

	const auto state = mobile_button_state(ctx, id);
	if (label.data && label.size > 0) {
		KLAPPT_PROFILE_NAME(label.data, static_cast<size_t>(label.size));
	}
	if (state.activated()) {
		ctx->push_one_frame();
	}
	CLAY(id, {
				   .layout =
						 {
							   .sizing =
									 {
										   style.fill_width
												 ? CLAY_SIZING_GROW(min_width)
												 : CLAY_SIZING_FIT(min_width),
										   CLAY_SIZING_FIXED(height),
									 },
							   .padding = {padding_x, padding_x, padding_y,
	                                       padding_y},
							   .childAlignment = {style.text_align,
	                                              CLAY_ALIGN_Y_CENTER},
						 },
				   .backgroundColor = state.held ? style.background_pressed
	                                             : style.background,
				   .cornerRadius = CLAY_CORNER_RADIUS(corner_radius),
				   .border =
						 {
							   .color = state.held ? style.border_pressed
	                                               : style.border,
							   .width = {border_width, border_width,
	                                     border_width, border_width, 0},
						 },
			 }) {
		CLAY_TEXT(
			  label.to_clay_string(),
			  CLAY_TEXT_CONFIG({
					.textColor = state.held ? style.text_pressed : style.text,
					.fontId = style.font_id,
					.fontSize = font_size,
			  }));
	}

	return state;
}

template <bool primary = true>
inline MobileButtonResult mobile_icon_button(AppContext *ctx, Clay_ElementId id,
                                             StrView icon) {
	MobileButtonStyle style;
	if constexpr (primary) {
		style = mobile_button_style_primary();
	} else {
		style = mobile_button_style_surface_container_high();
	}

	const Sizes *s = sizes();
	style.font_id = FontID::ICONS;
	style.font_size = static_cast<uint16_t>(s->dim.icon_md);
	style.height = s->dim.action_btn_size;
	style.min_width = s->dim.action_btn_size;
	style.padding_x = s->space.xs;
	style.padding_y = s->space.xs;
	style.corner_radius = s->radius.sm.topLeft;
	style.border_width = 0;

	return mobile_button(ctx, id, icon, style);
}
#pragma GCC diagnostic pop
