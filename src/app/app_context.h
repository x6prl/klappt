#pragma once

#include <SDL3/SDL.h>
#include <SDL3/SDL_timer.h>
// #include <SDL3_mixer/SDL_mixer.h>
// #include <SDL3_ttf/SDL_ttf.h>

#include <clay/clay.h>

#include "app/app_status.h"
#include "app/audio_context.h"
#include "app/net_context.h" // TODO: exclude
#include "app/settings.h"
#include "app/textcache.h"
#include "app/tslt.h"
#include "app/worker.h"
#include "base/arena.h"
#include "base/profiler.h"
#include "base/str_view.h"
#include "domain/engine.h"
#include "domain/exercises.h"
#include "domain/word_store.h"
#include "domain/words.h"
#include "platform/audio.h"

#include "ui/components/download_data.h"
#include "ui/components/line_input_state.h"
// #include "ui/components/word_edit_state.h"
#include "ui/components/word_view_state.h"

#define DEBUG_SCREEN_CHANGE (1)

enum class Screen {
	Trainer = 0,
	Exercice,
	ExerciceResultSummary,
	ExerciseReview,
	Dictionary,
	LearningList,
	WordSuggestions,
	Settings,
	WordView,
	WordEdit,
	Onboarding,
	TTS_ASR,
	UpdateDicts,
	FontPerf,
	TsltTest,
};

inline const char *screen_name(Screen s) {
	switch (s) {
	case Screen::Trainer:
		return "Start";
	case Screen::Exercice:
		return "Exercise";
	case Screen::ExerciceResultSummary:
		return "ExerciseSummary";
	case Screen::ExerciseReview:
		return "ExerciseReview";
	case Screen::Dictionary:
		return "WordsList";
	case Screen::LearningList:
		return "LearningList";
	case Screen::WordSuggestions:
		return "WordSuggestions";
	case Screen::Settings:
		return "Settings";
	case Screen::WordView:
		return "WordView";
	case Screen::WordEdit:
		return "WordEdit";
	case Screen::Onboarding:
		return "Onboarding";
	case Screen::TTS_ASR:
		return "TTS/ASR";
	case Screen::UpdateDicts:
		return "UpdateDicts";
	case Screen::FontPerf:
		return "FontPerf";
	case Screen::TsltTest:
		return "TsltTest";
	}
	return "Unknown";
}

struct AppContext {

	using Idx = Size;
	static constexpr Idx STACK_SIZE{16};
	static constexpr Size MAIN_ARENA_SIZE = 48 << 20;
	static constexpr Size FRAME_ARENA_SIZE = 8 << 20;

	enum class ScreenChangeType { GO, PUSH, POP };

	SDL_Window *window{};
	SDL_Renderer *renderer{};
	AppStatus app_status;
	Clay_Arena clay_arena{};
	float scale{1.f};
	float window_width{1000.f};
	float window_height{1000.f};
	uint64_t ticks{};
	Arena arena{};
	Arena arena_frame{};
	TextCache *text{};
	Words *words{};
	WordStore word_store{};
	Engine::States states{};
	Engine::Exercises exercises{};
	DynArr<Word> suggestions_list{};

	// Word *word_edit{};

	Idx current{0};
	Arr<Screen, STACK_SIZE> stack{.data = {Screen::Onboarding}};
	Arena arena_screen_list[STACK_SIZE];
	bool (*on_app_bar_back_button_cb)(AppContext *ctx){nullptr};
	Arena &arena_screen() { return arena_screen_list[current]; }

	// used to burst high FPS for the next 1000ms
	bool animate{false};
	uint64_t animation_ticks_start{};
	SDL_TimerID animation_timer_id{0};

	TapScrollLongTap tslt{};
	UI_Audio_ASR_TTS audio_asr_tts_status;
	// SDL_AudioDeviceID audioDevice{};
	// MIX_Track *track{};
	LineInputState *focused_input{nullptr};
	uint32_t focused_input_id{0}; // Clay_ElementId.id
	LineInputState dictionary_search;
	LineInputState learning_search; // squash?
	LineInputState tts_input;       // squash?

	// MobileTextInputState mobile_text_input{};
	bool is_dictionary_search_translations_only{false};
	// MobileTextInputBuffer dictionary_search{}; // TODO: make them slim
	// MobileTextInputBuffer learning_search{};
	// MobileTextInputBuffer tts_input{};
	StrView asr_result{};
	DynArr<WordViewState> word_view_states{};
	// WordEditState *word_edit_state{};
	Settings settings{};

	JobQueue<Job> worker_job_queue{};

	DynArr<DownloadData> downloads{};
	NetContext *net{nullptr}; // NOTE: created by NetThread
	JobQueue<Size> net_worker_job_queue{};

	AudioContext *audio{nullptr}; //       created by AudioThread
	JobQueue<AudioJob> audio_worker_job_queue{};

#if NEURO
	NeuroContext *neuro{nullptr}; //       created by NeuroThread
	JobQueue<NeuroJob> neuro_worker_job_queue{};
#endif

	SDL_Semaphore *fonts_ready_sem{nullptr};

	// uint64_t last_ticks[10]{};
	// uint64_t last_ticksef[10]{};
	//
	explicit AppContext(Arena &&main_arena)
		  :                                                   //
			ticks{SDL_GetTicks()},                            //
			arena_frame(main_arena, FRAME_ARENA_SIZE),        //
			exercises{.a = Arena{main_arena, Size{1} << 20}}, //
			fonts_ready_sem{SDL_CreateSemaphore(0)}           //
	{
		arena = static_cast<Arena &&>(main_arena);
		for (int i{0}; i < STACK_SIZE; ++i) {
			arena_screen_list[i] = Arena{arena, Size{1} << 19};
		}
		text = new (arena.push(sizeof(TextCache))) TextCache{};
		// word_edit_state =
		// 	  new (arena.push(sizeof(WordEditState))) WordEditState{};
		downloads = DynArr<DownloadData>{
			  .data = arena.pushN<DownloadData>(NetContext::MAX_REQUESTS),
			  .size = 0,
			  .reserved = NetContext::MAX_REQUESTS,
		};
	}
	void anim() {
		KLAPPT_PROFILE_SCOPE_N("AppContext::anim");
		animate = true;
	}
	void push_one_frame() {
		anim(); // TODO: just push one frame
	}
	Screen screen() const { return stack[current]; }
	Screen screen_prev() const {
		if (current > 0) {
			return stack[current - 1];
		}
		return Screen::Trainer;
	}

	void on_screen_change_before(Screen from, Screen to,
	                             ScreenChangeType type) {
#if DEBUG_SCREEN_CHANGE
		SDL_Log("on_screen_change_before: %s FROM %s TO %s",
		        type == ScreenChangeType::POP    ? "POP"
		        : type == ScreenChangeType::PUSH ? "PUSH"
		                                         : "GO",
		        screen_name(from), screen_name(to));
#endif
		on_app_bar_back_button_cb = nullptr;

		if (focused_input) {
			focused_input = nullptr;
			focused_input_id = 0;
			if (SDL_TextInputActive(window)) {
				SDL_Log("Changing screens and have an active input -> "
				        "unfocusing and do SDL_StopTextInput()");
				SDL_StopTextInput(window);
			}
		}
		switch (from) {
		case Screen::TTS_ASR: {
			// stop recording and turn off micro
			// TODO: FINISH
			// if (UIAudioContext::TRUE ==
			//     SDL_GetAtomicInt(&sound_ctx->is_recording)) {
			// 	record_stop(this);
			// }
			// if (UIAudioContext::TRUE ==
			//     SDL_GetAtomicInt(&sound_ctx->is_initialized)) {
			// 	record_deinit(this);
			// }
			record_stop_then_do_nothing(this);
			record_deinit(this);
		} break;
		default:
			break;
		}
		switch (to) {
		// case Screen::WordView: {
		// 	if (type != ScreenChangeType::POP) {
		// 		SDL_Log("word_view_states.reset_size_reserved()");
		// 		word_view_states.reset_size_reserved();
		// 	}
		// } break;
		default:
			break;
		}
	}
	//
	// 	void on_screen_change_after(Screen from, Screen to, ScreenChangeType
	// type) { #if DEBUG_SCREEN_CHANGE 		SDL_Log("on_screen_change_after: %s FROM
	// %s TO %s", 		        type == ScreenChangeType::POP    ? "POP" 		        : type ==
	// ScreenChangeType::PUSH ? "PUSH" 		                                         : "GO", 		        screen_name(from),
	// screen_name(to)); #endif 		switch (from) { 		default: 			break;
	// 		}
	// 		switch (to) {
	// 		default:
	// 			break;
	// 		}
	// 	}
	/*
	 * NOTE:
	 * Do not use push method directly. Use transition functions instead.
	 */
	bool push(Screen s) {
		KLAPPT_PROFILE_SCOPE_N("AppContext::push");
		KLAPPT_PROFILE_NAME_F("AppContext::push -> %s", screen_name(s));
		const auto was = screen();
		on_screen_change_before(was, s, ScreenChangeType::PUSH);
		if (current + 1 >= STACK_SIZE) {
			// TODO: notify user
			// app_status.push_notification({.title})
			SDL_LogError(SDL_LOG_CATEGORY_ERROR, "Screen stack overflow");
			return false;
		}
		++current;
		stack[current] = s;
		push_one_frame();
		arena_screen_list[current].clear();
		// on_screen_change_after(was, screen(), ScreenChangeType::PUSH);
		return true;
	}
	/*
	 * NOTE:
	 * Do not use go method directly. Use transition functions instead.
	 */
	void go(Screen s) {
		KLAPPT_PROFILE_SCOPE_N("AppContext::go");
		KLAPPT_PROFILE_NAME_F("AppContext::go -> %s", screen_name(s));
		const auto was = screen();
		on_screen_change_before(was, s, ScreenChangeType::GO);
		if (s != Screen::Trainer && s != Screen::UpdateDicts) {
			current = 1;
			stack[0] = Screen::Trainer;
			stack[1] = s;
		} else {
			current = 0;
			stack[0] = s;
		}
		arena_screen_list[current].clear();
		// on_screen_change_after(was, screen(), ScreenChangeType::GO);
		push_one_frame();
	}
	bool pop() {
		KLAPPT_PROFILE_SCOPE_N("AppContext::pop");
		if (current <= 0) {
			return false;
		}
		KLAPPT_PROFILE_NAME_F("AppContext::pop -> %s",
		                      screen_name(stack[current - 1]));
		const auto was = screen();
		on_screen_change_before(was, stack[current - 1], ScreenChangeType::POP);
		--current;
		// on_screen_change_after(was, screen(), ScreenChangeType::POP);
		push_one_frame();
		return true;
	}
	bool is_backable() const { return current > 0; }
};
