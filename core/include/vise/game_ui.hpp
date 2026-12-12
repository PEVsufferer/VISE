#ifndef VISE_GAME_UI_HPP
#define VISE_GAME_UI_HPP

/*
 * VISE native Game UI bridge, C ABI v1.
 *
 * One versioned table that reaches the title's own UI surfaces from native
 * code: HUD notices, world prompts and interaction groups, our own pages,
 * the phone, pause/Settings rows and the radio. The table always has an entry
 * for every surface; a surface that is not implemented yet (or whose game
 * code did not verify for this build) answers VISE_ERR_NOT_SUPPORTED.
 *
 * Rules that hold for every call:
 *  - Call only on the game's script thread (the thread VISE ticks on, inside
 *    a script). Calls from the render/UI thread are refused with
 *    VISE_ERR_UNAVAILABLE, never queued or run late.
 *  - Text is NUL-terminated UTF-8, at most 255 bytes, no control characters.
 *  - A fault in the game's code turns the affected surface off until the game
 *    restarts; the call returns an error and the game is never taken down.
 *
 * Build 1.0.2.1 is the only build whose addresses are in the table. HUD notices,
 * prompts, pages, pictures, pause rows and Settings rows are the implemented
 * surfaces; see docs/game-ui-native-bridge.md for the phases and for which
 * parts are verified by byte checks only.
 */

#include <stddef.h>
#include <stdint.h>

#include <vise.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VISE_GAMEUI_API_VERSION 1u

/* Notice kinds, in the order the handbook names them. They map to the
 * title's HUD message types: tip 4, toast 11, banner 0, big 1, card 12,
 * choice 7. `choice` is not implemented in this phase. */
typedef enum vise_gameui_notice_kind {
    VISE_GAMEUI_NOTICE_TIP = 0,
    VISE_GAMEUI_NOTICE_TOAST = 1,
    VISE_GAMEUI_NOTICE_BANNER = 2,
    VISE_GAMEUI_NOTICE_BIG = 3,
    VISE_GAMEUI_NOTICE_CARD = 4,
    VISE_GAMEUI_NOTICE_CHOICE = 5
} vise_gameui_notice_kind_t;

/* The UI kit's game atlas (game_atlas): the game's own font glyphs and button
 * icons, drawn from its files at run time into one picture. Rectangles are in
 * atlas pixels. */
typedef struct vise_gameui_glyph {
    uint32_t code;
    uint16_t x, y, w, h;
    int16_t xoff, advance;
} vise_gameui_glyph;

typedef struct vise_gameui_atlas_font {
    const char* face; /* plain, bold, condensed, heavy */
    uint32_t size;    /* the pixel size the glyphs were drawn at */
    int32_t line, ascent, descent, pad, cap_top, cap;
    uint32_t glyph_count;
    const vise_gameui_glyph* glyphs;
} vise_gameui_atlas_font;

typedef struct vise_gameui_atlas_rect {
    const char* name;
    uint16_t x, y, w, h;
} vise_gameui_atlas_rect;

typedef struct vise_gameui_atlas {
    uint64_t key;          /* the picture key to draw it with */
    uint32_t texture_hash; /* joaat of its name, vise_ui_kit_game_atlas */
    uint32_t width, height;
    uint32_t font_count;
    const vise_gameui_atlas_font* fonts;
    uint32_t shape_count; /* the kit's own drawn shapes: white, circle, ... */
    const vise_gameui_atlas_rect* shapes;
    uint32_t icon_count; /* lock, arrow_right, arrow_left, tick, btn_a, ... */
    const vise_gameui_atlas_rect* icons;
} vise_gameui_atlas;

typedef struct vise_gameui_api_v1 {
    /* sizeof(vise_gameui_api_v1) and VISE_GAMEUI_API_VERSION. */
    uint32_t size;
    uint32_t version;

    /* 1 when at least one surface verified for the running build. */
    uint32_t available;
    uint32_t reserved;

    /* Opaque owner, passed back as the first argument of every call. */
    void* ctx;

    /* Human-readable per-surface status; valid for the life of the table. */
    vise_status_t (VISE_CALL* status)(void* ctx, const char** out_text);

    /* Show a notice of one of the friendly kinds. `title` may be ""; `body`
     * may be "" where the kind has no body. `picture_key` is a 64-bit asset
     * key already loaded in the title's picture store (0 = no picture); only
     * banner and card use it. `seconds` <= 0 takes the kind's default (tip
     * 7.5, toast 5, banner 4, big 4, card 5, choice 8); the maximum is 60.
     * `answers` (1..4, `choice` only) become prompt-manager prompts; poll
     * them with hud_poll(). On success writes the title's message id, which
     * notice_cancel() accepts. */
    vise_status_t (VISE_CALL* notice_show)(
        void* ctx,
        int32_t kind,
        const char* title,
        const char* body,
        uint64_t picture_key,
        float seconds,
        const char* const* answers,
        uint32_t answer_count,
        uint32_t* out_id);
    vise_status_t (VISE_CALL* notice_cancel)(void* ctx, uint32_t id);

    /* Raw HUD message path. `type` is one of the title's types 0, 1, 3, 4,
     * 6, 7, 8, 11 or 12; 2 is refused by the title's own filter, and types
     * 5, 9, 10, 13 have no record/maker. Type 7 takes up to four answers as
     * prompt-manager prompts. hud_poll() reports a type 7 answer press. */
    vise_status_t (VISE_CALL* hud_show)(
        void* ctx,
        int32_t type,
        const char* title,
        const char* body,
        uint64_t picture_key,
        float seconds,
        const char* const* answers,
        uint32_t answer_count,
        uint32_t* out_id);
    vise_status_t (VISE_CALL* hud_poll)(void* ctx, uint32_t id, int32_t* out_answer);

    /* A prompt from the title's prompt manager (button + label near the
     * player). `desc` is the label; the button is the title's context A.
     * prompt_pressed() is a one-frame edge: call it once per tick. */
    vise_status_t (VISE_CALL* prompt_show)(void* ctx, const char* desc, uint32_t* out_id);
    vise_status_t (VISE_CALL* prompt_pressed)(void* ctx, uint32_t id, int32_t* out_pressed);
    vise_status_t (VISE_CALL* prompt_hide)(void* ctx, uint32_t id);

    /* Interaction groups: one prompt-manager prompt per choice, the observed
     * behavior of the handbook's group path (the title drew no menu). Each
     * label is "heading choice" when a heading is given. group_poll returns
     * the pressed choice (1..count) and hides the group; group_close hides
     * it without a choice. */
    vise_status_t (VISE_CALL* group_show)(
        void* ctx,
        const char* heading,
        const char* const* choices,
        uint32_t choice_count,
        uint32_t* out_id);
    vise_status_t (VISE_CALL* group_poll)(
        void* ctx,
        uint32_t id,
        int32_t* out_choice);
    vise_status_t (VISE_CALL* group_close)(void* ctx, uint32_t id);

    /* An alert-based page: heading and body are literal UTF-8, buttons are
     * 1..5 labels (A, B, X, Y, fifth). `priority` is 0..255 and `background`
     * 0..6 (0 = no art). Returns the title's alert handle. page_poll() returns
     * 1..5 for an A/B/X/Y/fifth press, or 0 when none. */
    vise_status_t (VISE_CALL* page_show)(
        void* ctx,
        const char* heading,
        const char* body,
        const char* const* buttons,
        uint32_t button_count,
        uint32_t priority,
        uint32_t background,
        uint64_t* out_handle);
    vise_status_t (VISE_CALL* page_close)(void* ctx, uint64_t handle);
    vise_status_t (VISE_CALL* page_update)(
        void* ctx,
        uint64_t handle,
        const char* heading,
        const char* body);
    vise_status_t (VISE_CALL* page_poll)(void* ctx, uint64_t handle, int32_t* out_slot);

    /* Home-grid apps require a nonzero icon key. app_add allocates a synthetic
     * id and inserts the tile during the title's grid fill. When the home is
     * closed, it returns VISE_ERR_UNAVAILABLE with the queued id in out_id.
     * wallpaper_set keeps the key and re-applies it at each phone open. */
    vise_status_t (VISE_CALL* phone_app_add)(
        void* ctx,
        const char* name,
        const char* label,
        uint64_t icon_key,
        uint32_t* out_id);
    vise_status_t (VISE_CALL* phone_app_remove)(void* ctx, uint32_t id);
    vise_status_t (VISE_CALL* phone_reminder_add)(
        void* ctx,
        const char* title,
        const char* body,
        uint32_t* out_id);
    vise_status_t (VISE_CALL* phone_message_send)(
        void* ctx,
        const char* thread,
        const char* body,
        uint32_t* out_id);
    vise_status_t (VISE_CALL* phone_feed_post)(
        void* ctx,
        const char* title,
        const char* body,
        uint64_t picture_key,
        uint32_t* out_id);
    vise_status_t (VISE_CALL* phone_wallpaper_set)(void* ctx, uint64_t picture_key);
    vise_status_t (VISE_CALL* phone_picture_set)(void* ctx, uint64_t picture_key);

    /* Pause-menu row and Settings section/row. A pause row opens one alert
     * page (heading = its label, body = its label, one Back button) when A is
     * pressed on it while the pause list is up; B/Back closes it and removing
     * the row closes an open page. A Settings row is a bool switch lent from
     * the Display tab's own bool rows; its state starts at `value` (0/1) and
     * `settings_row_poll` reports changes. `kind` must be 0 (bool switch). */
    vise_status_t (VISE_CALL* pause_row_add)(void* ctx, const char* label, uint32_t* out_id);
    vise_status_t (VISE_CALL* pause_row_remove)(void* ctx, uint32_t id);
    vise_status_t (VISE_CALL* settings_section_add)(
        void* ctx,
        const char* name,
        uint32_t* out_id);
    vise_status_t (VISE_CALL* settings_section_remove)(void* ctx, uint32_t id);
    vise_status_t (VISE_CALL* settings_row_add)(
        void* ctx,
        uint32_t section_id,
        const char* label,
        uint32_t* out_id);
    vise_status_t (VISE_CALL* settings_row_remove)(void* ctx, uint32_t id);
    /* Extended Settings row call for the Lua `kind?, value?` options. */
    vise_status_t (VISE_CALL* settings_row_add_ex)(
        void* ctx,
        uint32_t section_id,
        const char* label,
        int32_t kind,
        int32_t value,
        uint32_t* out_id);
    /* Current switch value and a one-shot changed flag (0/1). */
    vise_status_t (VISE_CALL* settings_row_poll)(
        void* ctx,
        uint32_t id,
        int32_t* out_value,
        int32_t* out_changed);

    /* Radio: a station in the title's station list and the wheel tile's
     * picture. Not implemented in this phase. */
    vise_status_t (VISE_CALL* radio_station_add)(
        void* ctx,
        const char* label,
        uint64_t picture_key,
        uint32_t* out_id);
    vise_status_t (VISE_CALL* radio_station_remove)(void* ctx, uint32_t id);
    vise_status_t (VISE_CALL* radio_tile_set)(
        void* ctx,
        uint32_t station_id,
        uint64_t picture_key);

    /* Pictures. picture_load() decodes a PNG/JPEG/BMP/GIF from inside the
     * scripts folder, inserts it into the title's TxdStore, and returns the
     * 64-bit dictionary key to pass as `picture_key` to a card. The key is
     * the low half of MurmurHash3 x64-128 of `name` (default: the file stem).
     * picture_release() removes only a picture this table inserted, when the
     * store's holder counts allow it.
     *
     * Paths outside the scripts folder, non-image extensions, oversized files,
     * duplicate keys and too many cached pictures are rejected. Loading needs
     * a Windows host with WIC; elsewhere it answers NOT_SUPPORTED. */
    vise_status_t (VISE_CALL* picture_load)(
        void* ctx,
        const char* path,
        const char* name,
        uint64_t* out_key);
    vise_status_t (VISE_CALL* picture_release)(void* ctx, uint64_t key);
    /* Answer an existing title asset id with one of our pictures. Useful for
     * replacing a stock phone icon or radio tile; the picture must be loaded
     * and the alias is removed with its picture. Picture key 0 removes the
     * alias of `asset_key` (NOT_FOUND when there is none). */
    vise_status_t (VISE_CALL* picture_bind)(
        void* ctx,
        uint64_t asset_key,
        uint64_t picture_key);
    /* The UI kit's game atlas, built once a session from the game's own
     * gfxfontlib_efigs.gfx and input_icons.gfx (nothing is stored on disk).
     * Call it from the game thread until it hands back the atlas:
     *   VISE_OK, *out_atlas NULL, reason "building": the first calls read the
     *     files and draw the atlas on a worker thread, a later one adds it as
     *     a picture;
     *   VISE_OK, *out_atlas set: ready; the same pointer for the session;
     *   VISE_ERR_NOT_FOUND and a reason: a game archive it reads is not open
     *     (the game opens some only when it needs them). Not final at first:
     *     a call 10 seconds or more after a failed try tries again, up to 60
     *     tries (about ten minutes); keep calling now and then until then;
     *   any other error and a reason: it cannot be built this session (the
     *     same answer every time). UNAVAILABLE off the game thread is not final.
     * The atlas picture belongs to VISE: picture_release refuses it. */
    vise_status_t (VISE_CALL* game_atlas)(
        void* ctx,
        const vise_gameui_atlas** out_atlas,
        const char** out_reason);

    /* Game texture sets (the game's own picture dictionaries), on the game
     * thread. set_key is the set's 64-bit name hash. texture_set_request asks
     * the game to load the set and holds it until texture_set_release;
     * *out_loaded is 1 once its pictures can be drawn, 0 while loading. A set
     * the game has loaded already is reported loaded and not held (release
     * then answers NOT_FOUND). At most 32 holds; VISE gives every hold back
     * when it unloads. NOT_FOUND: no set by that key; INVALID_ARG: a zero
     * key, or one of VISE's own pictures. */
    vise_status_t (VISE_CALL* texture_set_request)(void* ctx, uint64_t set_key, int32_t* out_loaded);
    vise_status_t (VISE_CALL* texture_set_release)(void* ctx, uint64_t set_key);

    /* Appended phone state & screen-rect queries (safe from both script and
     * render/UI threads). Callers with older tables must check
     * size >= offsetof(field) + sizeof(field). */
    vise_status_t (VISE_CALL* phone_is_open)(void* ctx, int32_t* out_open);
    vise_status_t (VISE_CALL* phone_screen_rect)(
        void* ctx,
        float* out_x,
        float* out_y,
        float* out_w,
        float* out_h);
    vise_status_t (VISE_CALL* phone_set_screen_rect)(
        void* ctx,
        float x,
        float y,
        float w,
        float h);

    /* Contacts. Pass id = 0 to register, or an existing id to update.
     * subtitle may be NULL. The phone's main list renders the name and portrait.
     * A zero picture_key uses a stock portrait. Accepting a custom row queues
     * its callback directly. Poll consumes one event and writes id, or 0 when
     * there is no event. Changes are applied by the phone script. */
    vise_status_t (VISE_CALL* phone_contact_add)(
        void* ctx,
        uint32_t id,
        const char* name,
        const char* subtitle,
        uint64_t picture_key,
        uint32_t* out_id);
    vise_status_t (VISE_CALL* phone_contact_remove)(void* ctx, uint32_t id);
    vise_status_t (VISE_CALL* phone_contact_poll)(void* ctx, uint32_t id, uint32_t* out_called_id);

    // Consume one home-grid launch. Returns zero when no launch is pending.
    vise_status_t (VISE_CALL* phone_app_poll)(void* ctx, uint32_t id, uint32_t* out_opened_id);
    /* The flag SET_MISSION_FLAG sets (1.0.2.1 has no getter native): 1 while
     * a mission holds it. NOT_SUPPORTED when the setter's bytes differ. */
    vise_status_t (VISE_CALL* mission_flag_get)(void* ctx, int32_t* out_on);
    /* Like phone_app_add, but the tile carries the stock app `stock_id`'s id,
     * so the phone opens that app from it (one clone per stock app; 0 makes
     * an ordinary tile). While the clone has the focus the pill names it with
     * `label`; its launches open the stock app and are also reported to
     * phone_app_poll. A clone lands when the stock app is in the grid.
     * Changes take effect at the next landing. */
    vise_status_t (VISE_CALL* phone_app_add_clone)(
        void* ctx,
        const char* name,
        const char* label,
        uint64_t icon_key,
        uint32_t stock_id,
        uint32_t* out_id);
    /* Locked (nonzero): while the app has the focus the pill shows the game's
     * lock line ("not available"), as for a stock app the game locks. Taken
     * at the next focus. Launches are still reported; refusing them is the
     * caller's. */
    vise_status_t (VISE_CALL* phone_app_lock)(void* ctx, uint32_t id, int32_t locked);
    /* Script data in the title's story saves, one blob per name (1..64
     * printable ASCII characters, at most 16 names, 4096 bytes each).
     * save_data_get copies the name's current payload, and from then on the
     * name is read at every load. The generation starts at 0 and goes up each
     * time the title loads a story save, whose blobs then become the payloads
     * (present 0: the save had none of that name; -1: the name was not read
     * at this load, first asked for after it began or its read failed, so
     * the payload says nothing). save_data_set replaces the
     * name's payload for the next save, only while `generation` is current,
     * the name was read at its load or asked for before any, and no story
     * save is being read (else NOT_FOUND). INVALID_ARG: a bad name; OUT_OF_MEMORY: too many names, or
     * `capacity` too small; UNAVAILABLE when the game save API could not be
     * wrapped. */
    vise_status_t (VISE_CALL* save_data_get)(
        void* ctx,
        const char* name,
        uint64_t* out_generation,
        char* buffer,
        uint32_t capacity,
        uint32_t* out_size,
        int32_t* out_present);
    vise_status_t (VISE_CALL* save_data_set)(
        void* ctx,
        const char* name,
        uint64_t generation,
        const char* data,
        uint32_t size);
    /* Live words on an open stock screen: watch a label hash (found in the
     * field the script writes it to while the screen builds), then show
     * another label hash in that field; showing the watched hash restores it.
     * UNAVAILABLE while the field is not known or no longer holds ours, or off
     * the game's script thread. Each watch call counts as one holder; the
     * watch ends when every holder turned it off. Off always lets go of the
     * caller's hold; when the last one goes, UNAVAILABLE (off the script
     * thread) or INTERNAL only say that rows forced for the label
     * (phone_label_rows) were not put back: the script writes its own values
     * when it builds the screen again. */
    vise_status_t (VISE_CALL* phone_label_watch)(void* ctx, uint32_t hash, int32_t on);
    vise_status_t (VISE_CALL* phone_label_show)(void* ctx, uint32_t hash, uint32_t shown);
    /* Rows a stock screen shows only in some saves (the Settings screen's
     * plug-in section and first row): while on, the two bool fields 8 and 7
     * bytes before the watched label (phone_label_watch) read 1 and are
     * notified; off puts the script's values back. One label at a time: on
     * for another one puts the first one's back. Ending the watch puts them
     * back too. NOT_FOUND for a label not watched, NOT_SUPPORTED when the
     * bytes are no bools (a repeat request keeps the rows already forced),
     * INTERNAL when a write or notify failed, UNAVAILABLE off the game's
     * script thread. */
    vise_status_t (VISE_CALL* phone_label_rows)(void* ctx, uint32_t hash, int32_t on);
    /* Replace the buttons while retaining the caller's page handle. */
    vise_status_t (VISE_CALL* page_update_buttons)(
        void* ctx, uint64_t handle, const char* heading, const char* body,
        const char* const* buttons, uint32_t button_count);
} vise_gameui_api_v1;

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* VISE_GAME_UI_HPP */
