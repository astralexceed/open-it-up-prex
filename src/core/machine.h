// The Premiere's machine (Perfect Collection's engine), one pass of its main loop per frame: attract, selection, game, results, service.

#pragma once

#include <cstddef>
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/assets.h"
#include "core/bga_player.h"
#include "core/clock.h"
#include "core/f2_scene.h"
#include "core/draw_list.h"
#include "core/gl2d.h"
#include "core/host.h"
#include "core/song_data.h"
#include "core/ui3.h"

namespace piu {

// The machine's settings, as the EEPROM keeps them. Defaults of DEFAULT
// SETTING.
// The GAME OPTION and COIN OPTION pages show and change them.
struct MachineConfig {
  int game_mode = 0;         // 0 NORMAL, 1 EVENT.
  int level = 1;             // 0 1.EASY, 1 2.NORMAL, 2 3.HARD.
  int stage_break = 2;       // STAGE BREAK: 0 OFF, 1 to 4 "%d STAGE".
  int language = 0;          // LANGUAGE: 0 ENGLISH, 1 ITALIAN, 2 FRENCH (only the menu reads it).
  int demo_sound = 0;        // DEMO SOUND: 0 OFF, 1 ON.
  int show_help = 0;         // SHOW HELP: 0 OFF, 1 ON.
  int coins_per_credit = 5;  // COIN1 SETTING: coins a credit, 0 FREE PLAY, 1 to 10.
  int coin2 = 1;             // COIN2 SETTING: credits a COIN2 coin, 1 to 9.
};

// CRAZY, mode 6 (the game's bit 0x400), in the engine's own bits (free in the 3rd's).
// REMIXCZ, the game's 0x800, is REMIX (0x410) with this bit.
inline constexpr std::uint32_t kModeCrazy = 0x80;

// The EEPROM holds 0x80 bytes, kept in memory. The PREX's settings sit at 0x64: the
// signature "P5R2", the Adler-32 of the eight setting bytes and the bytes; then the
// bookkeeping's three counters (0x74).
inline constexpr std::size_t kEepromSize = 0x80;
inline constexpr std::size_t kEepromSettings = 0x64;
std::uint32_t settings_checksum(const std::uint8_t* bytes, std::size_t size);

// Inputs in the game's own bits: the five panels of each player, then the
// cabinet's buttons.
namespace input {
inline constexpr std::uint32_t kDownLeft = 0x01;
inline constexpr std::uint32_t kDownRight = 0x02;
inline constexpr std::uint32_t kCenter = 0x04;
inline constexpr std::uint32_t kUpLeft = 0x08;
inline constexpr std::uint32_t kUpRight = 0x10;
inline constexpr int kPlayer2Shift = 8;
inline constexpr std::uint32_t kTest = 0x10000;     // bit 0x200 of the inputs.
inline constexpr std::uint32_t kService = 0x20000;  // bit 0x4000.
inline constexpr std::uint32_t kClear = 0x40000;    // bit 0x8000.
inline constexpr std::uint32_t kCoin = 0x100000;    // bit 0x400, held while a coin passes.
}  // namespace input

// The Premiere's stage.cfg (as Perfect Collection's), a text file: "T id:bpm:title" lines, then "MODE <name>"
// sections of "S level song" lines, up to "MODE END". Tokens are split by " \n\r\t"
// (and ":\n\r" inside a T line); any other line is skipped.
struct StageSong {     // 4 bytes each.
  int flag = 0;        // 1 when the level is 12 or more (10 is taken off); none in this disc.
  int level = 0;       // 1 to 10.
  int id = 0;          // The song: 103 to 708 (MENU: 2 to 6, unused by the Premiere). Its BGA, music, title and charts.
};
struct StageTitle {    // 40 bytes each: the list prints the bpm of the marked song ("%5.1f").
  int id = 0;
  float bpm = 0;
  std::string name;
};
// The eight lists, in the file's order: EASY, HARD, DOUBLE, REMIX, REMIXDB, CRAZY, REMIXCZ
// and MENU (Perfect Collection's mode bars; the Premiere reads it and never shows it). The
// Premiere's REMIX lists are empty.
inline constexpr int kListEasy = 0, kListHard = 1, kListDouble = 2, kListRemix = 3, kListRemixDb = 4,
                     kListCrazy = 5, kListRemixCz = 6, kListMenu = 7, kLists = 8;
// The PREX's table of jackets: 37 entries, each a texture of 90.dat with four songs.
inline constexpr int kJacketEntries = 37;
struct StageCfg {
  std::vector<StageTitle> titles;
  std::vector<StageSong> songs;
  int first[kLists] = {};  // Each MODE's first entry and count.
  int count[kLists] = {};
};
StageCfg parse_stage_cfg(const std::string& text);

// A .NOT chart as the 3rd keeps it: 2048 rows of 14 cells. Columns 0 to 4
// are P1's (down-left, up-left, center, up-right, down-right), 5 to 9 P2's, 10 to 12 the
// lamps. '0' empty, '9' an arrow still to step, '5' to '8' its judgment, '1' gone.
// The PREX's chart header has 10 bpm sections (EXTRA's "pump 5.0" layout); the older charts
// fill the first four. Each row has 14 cells ('0' empty, '9' an arrow waiting, '1' a lamp,
// '5' to '8' judged) and 10 held-note marks: 0 none, 1 start, 3 body, 2 end.
struct Chart3 {
  float bpm[10] = {};
  int start[10] = {};          // 1/100 s
  int change[10] = {};         // 1/100 s; one not after the one before never comes
  int rows_per_beat = 2;
  int cd_track = 0;
  int end_row = 0;             // Old charts: the last marked row + 4. "pump 5.0": its rows.
  std::vector<std::string> cells;
  std::vector<std::array<std::uint8_t, 10>> holds;
};
std::optional<Chart3> parse_chart3(const std::string& json);

// A player's record (41 bytes in the game).
struct Player3 {
  int score = 0;
  float ratio = 0;
  int life = 0;
  int gain = 0;
  int combo = 0;
  int max_combo = 0;
  int miss_combo = 0;
  int counts[5] = {0, 0, 0, 0, 0};  // PERFECT, GREAT, GOOD, BAD, MISS
  int effect_timer = 0;        // Rows left of an item or of RANDOM speed.
  int target = 0;
  int judge_timer = 0;
  char judge = 0;
};

// The C library's rand, seeded at power on with the time.
class WatcomRandom {
 public:
  void seed(std::uint32_t value) { seed_ = value; }
  int next() {
    seed_ = seed_ * 0x41c64e6du + 0x3039u;
    return static_cast<int>(seed_ >> 16 & 0x7fff);
  }

 private:
  std::uint32_t seed_ = 1;
};

// The 3rd: one pass of the main loop per call, at 60 Hz.
class Machine {
 public:
  explicit Machine(Host& host);

  // Power on: the interface of 00.dat and the BGA of 83.dat. False, with
  // error() set, when the library lacks them.
  // Reads the settings from the EEPROM through the host.
  bool power_on();
  // The same with the given settings and no EEPROM.
  bool power_on(const MachineConfig& config);
  const std::string& error() const { return error_; }

  // Port: the platform's clocks for the next frame, in ms. now_ms is the wall clock;
  // song_ms the music's position less the player's audio offset (when has_music); input_ms
  // when this frame's inputs happened, on the wall clock. Without it the game counts 4
  // ticks a frame.
  void set_time(double now_ms, bool has_music, double song_ms, double input_ms) {
    timed_ = true;
    now_ms_ = now_ms;
    has_music_ = has_music;
    song_ms_ = song_ms;
    input_ms_ = input_ms;
  }

  // A coin seen by the slot.
  // A coin in COIN1 (the platform's coin key).
  void coin();
  // What is held right now, in input:: bits.
  void set_held(std::uint32_t bits) { held_ = bits; }
  // Port option, not part of the original game: every arrow is stepped by the machine on
  // its exact time and judged PERFECT. The player's own steps still light the pads.
  void set_auto_play(bool on) { auto_play_ = on; }
  // Port option, not part of the original game (anti screen burn): the life bar, its warning
  // and DEMO, drawn by the original on every other frame, stay on screen with the average of
  // the two frames instead of flickering at 30 Hz, which can mark some screens.
  void set_steady_hud(bool on) { steady_hud_ = on; }
  // Port option: the machine's date is 27 December 2000, so LOAD1 (not LOAD4) comes before
  // stage 2.
  // Kept for the platforms' settings; the PREX does not read the machine's date.
  void set_festival_date(bool on) { festival_date_ = on; }

  void frame(DrawList& out);

  int state() const { return state_; }
  const MachineConfig& config() const { return config_; }
  const Player3& player(int k) const { return p_[k & 1]; }
  int stage() const { return stage_; }
  int select_phase() const { return select_phase_; }
  int coins() const { return coins_; }
  // The players and mode flags: bit 0 player 1 joined, bit 1 player 2.
  std::uint32_t players() const { return players_; }
  // The modifiers of the codes of a player (0x10 VANISH ... 0x200 speed at random).
  std::uint32_t modifiers(int player) const { return mods_[player & 1]; }

 private:
  struct LoadedBga {
    std::unique_ptr<Bga> bga;
    Assets assets;
    std::unique_ptr<BgaPlayer> player;
  };
  bool start();
  bool load_bga(LoadedBga& into, const std::string& res);
  void draw_bga(Gl2D& gl, const LoadedBga& bga, int t);
  // What the BGA multiplies red, green, blue and alpha by.
  void bga_color(float brightness, float alpha) {
    bga_brightness_ = brightness;
    bga_alpha_ = alpha;
  }

  // Coins, or 99 in FREE PLAY or EVENT.
  int coins_or_free() const;
  // Credits, or 99 in FREE PLAY or EVENT.
  int credits() const;
  // Takes a credit.
  void spend_credit();
  void coin_slot(int slot);  // 1 COIN1, 2 COIN2, 3 SERVICE.

  void attract_choice();         // State 0.
  void logo_load();              // 0xd.
  void logo_play(Gl2D& gl); // 0xe.
  void intro_start();            // 0x10.
  void intro_play(Gl2D& gl);// 0x11.
  void title_load();             // 0x13.
  void title_play(Gl2D& gl);// 0x14.
  void help_load();              // 0x16.
  void help_exit();
  void help_play(Gl2D& gl); // 0x17.
  void select_enter();

  // The selection (state 0xb) by the binary's phases.
  void select_play(Gl2D& gl);
  void select_load();                 // 0.
  void select_mode_in(Gl2D& gl);      // 1.
  void select_mode(Gl2D& gl);         // 2.
  void select_mode_out(Gl2D& gl);     // 3.
  void select_list_load(Gl2D& gl);    // 8.
  void select_list_wait();            // 9.
  void select_list(Gl2D& gl);         // 10.
  void select_list_start();           // 11 (and 7).
  void select_join();
  void select_codes();
  void check_codes(int player);
  void show_picture(const std::string& name);  // TITLE\\<name>.PNZ, full screen.
  void draw_layer(Gl2D& gl, const LoadedBga& bga, int layer, int t);
  void build_list();                  // The list's songs (all of them, in the Premiere).
  int list_wrap(int i) const;         // A place of the list, wrapped into it.
  int list_index(int i) const;        // The song at a place of the list.
  const StageSong& list_song(int i) const;
  void select_input();                // Both pads: the choice, held arrows repeat.
  void demo_start(int turn);
  std::uint32_t select_bits() const;  // players_ in the binary's bits.
  int car_mode() const;               // The mode of the card in the middle (1 EASY ... 6 CRAZY).
  void draw_mode_card(Gl2D& gl, int place);
  void draw_jacket_card(Gl2D& gl, int place);
  void draw_card(Gl2D& gl, bool list, int place);
  void draw_carousel(Gl2D& gl, bool list, int dir, int c);
  void draw_card_echo(Gl2D& gl, bool list, int c);
  void draw_players(Gl2D& gl, bool list);
  void draw_modifiers(Gl2D& gl);
  void draw_countdown(Gl2D& gl, int seconds);
  void draw_level(Gl2D& gl);
  int countdown() const;              // 30 - ticks / 240.
  void song_load_play(Gl2D& gl);
  bool game_start();               // the rest of the song start.
  void game_play(Gl2D& gl);        // state 2.
  void game_step(Gl2D& gl);
  void judge(std::uint32_t pressed);  // At 120 Hz.
  void score(int player, char judgment);
  char row_state(int row, int first, int count) const;
  void draw_player(Gl2D& gl, int player);
  void draw_judgment(Gl2D& gl, int player);
  void draw_score(Gl2D& gl, int value);
  void draw_life(Gl2D& gl, int player);
  void results_play(Gl2D& gl);     // states 4 and 5.
  void next_stage();
  void apply_modifiers();
  void shuffle_rows(int base, int first, int count);
  void game_quit();
  // EEPROM and the factory values (of the game, of the coins).
  void eeprom_load();
  void eeprom_save();
  void factory_game();
  void factory_coin();

  // The service menu (state 0x1c, 0x1d).
  void service_enter();
  void service_play(Gl2D& gl);
  void service_main(Gl2D& gl);
  void service_io(Gl2D& gl);
  void service_eeprom(Gl2D& gl);
  void service_screen(Gl2D& gl);
  void service_game(Gl2D& gl);
  void service_coin(Gl2D& gl);
  void service_sound(Gl2D& gl);
  void service_bookkeeping(Gl2D& gl);  // BOOKKEEPING MENU (the PREX's, instead of DATE).
  void service_clear(Gl2D& gl);        // Its question before RESET.
  void service_footer(Gl2D& gl);
  void draw_pad(Gl2D& gl, int x, int y, std::uint32_t sensors);

  void draw_wave(Gl2D& gl, bool advance = true);
  void draw_hud(Gl2D& gl);
  void draw_join_texts(Gl2D& gl);
  void draw_number(Gl2D& gl, int value, int x0, int x1);

  Host& host_;
  MachineConfig config_;
  std::string error_;
  Ui ui_;
  LoadedBga bga83_;  // Loaded at power on with the interface.
  // The Premiere: the BGA of 00.dat, also loaded at power on, whose frames are the title's
  // PRESS START and INSERT COIN; hud_frame_ counts 0 to 60 for them.
  LoadedBga bga00_;
  int hud_frame_ = 0;
  LoadedBga screen_; // The BGA of the screen of the moment.
  LoadedBga menu_;   // The selection's second BGA: 097.dat (modes), then 091 to 096.dat (lists).
  Texture digits_;   // 02.tga of 099.dat: the countdown.
  Texture levels_;   // 07.tga of 099.dat: the levels of the list.
  Texture modes_[5]; // 99.dat's MM_EZ, MM_HD, MM_DB, MM_CZ and MM_BTL: the mode carousel.
  Texture jackets_[kJacketEntries];  // The entries of the jackets' table (90.dat's CDnn).
  float bga_brightness_ = 1.0f;
  float bga_alpha_ = 1.0f;
  StageCfg stage_cfg_;
  WatcomRandom random_;
  // A white texture of one pixel: what GL_TEXTURE_2D turned off draws.
  Texture white_;
  std::uint8_t eeprom_[kEepromSize]{};
  // OpenGL's current color stays from one drawing to the next, and from frame to frame:
  // a piece drawn without glColor takes the last one (in FREE PLAY, the last BGA layer's).
  Color gl_color_{1, 1, 1, 1};

  int state_ = 0;
  std::uint32_t held_ = 0;
  std::uint32_t auto_held_ = 0;
  // The song's BGA when it is one of F2's 3D scenes (the songs taken from EXTRA).
  F2Scene scene_;  // AUTO PLAY (port): the panels it holds for held notes.
  std::uint32_t previous_ = 0;
  std::uint32_t pressed_ = 0;
  int coins_ = 0;
  std::uint32_t players_ = 0;
  int stage_ = 0;
  int attract_turn_ = 0;
  int demo_turn_ = 0;
  int demo_kind_ = 0;  // The PREX's last demo kind (0 EASY ... 5 CRAZY), from power on.
  int frame_count_ = 0;
  int step_ = 0;
  unsigned ticks_ = 0;       // The 240 Hz clock, 4 per frame.
  unsigned since_reset_ = 0; // The same clock since its last reset.
  int select_phase_ = 0;
  int select_frame_ = 0;
  int select_mode_ = 0;      // The mode marked (then chosen): 1 EASY ... 6 CRAZY, 0 none.
  int select_choice_ = -1;   // The panel last stepped: 0 center, 2 down-left, 3 down-right.
  int select_last_ = -1;     // The one before it.
  int select_car_ = 0;       // The carousel's card in the middle (a mode 0 to 3, or a song).
  int song_choice_ = 0;
  int load_hold_ = -1;
  int last_menu_frame_ = 0;  // The last frame of 097.dat drawn (held while the list loads).
  int arrow_rows_[3] = {0, 0, 0};  // SE: rows with arrows (P1, P2, all ten).
  int lock_ok_ = 0, lock_err_ = 0;  // The service menu's lock checks.
  int flawed_ = 0;           // GOODs, BADs and MISSes since the last game over.
  int select_background_ = 0;  // +2 each pass of the selection.
  int list_ = 0;             // The list of stage.cfg (kListEasy ... kListMenu).
  StageSong list_songs_[256]; // The list shown.
  int list_count_ = 0;
  std::vector<std::uint8_t> available_;  // Per entry of stage.cfg: in the lists (always, in the Premiere).
  int song_id_ = 0;          // The song of "run": BGA and music.
  std::uint8_t code5_[2][5] = {};  // Each player's last five panels (the codes).
  std::uint8_t code3_[2][3] = {};  // And his last three (the speed codes).
  std::uint32_t mods_[2] = {0, 0};    // The modifiers of the codes.
  std::uint32_t item_[2] = {0, 0};    // Speed and items given in play.
  // The arrows' speed in thousandths when it changes little by little (the Premiere): the
  // speed now and the one it heads to, per player. Both 1000 at each song and at the
  // selection.
  std::uint32_t speed_now_[2] = {1000, 1000};
  std::uint32_t speed_goal_[2] = {1000, 1000};
  bool item_shown_[2] = {true, true}; // 'A' already shown.
  // The song about to start (the TRACK's BGA).
  std::string chart_;
  std::string chart_flag_;
  Texture title_texture_;
  bool title_ready_ = false;
  float stage_ratio_[4] = {0, 0, 0, 0};  // The best ratio of each stage.

  // The game (state 2).
  Chart3 chart3_;
  Player3 p_[2];
  int game_phase_ = 0;
  int game_frame_ = 0;
  bool game_begun_ = false;
  int clock_ = 0;            // Ticks since the song started.
  // Port: the song's 240 Hz clock follows the music, as the original followed the CD (the
  // 1st's and 2nd's FixedClock); the steps of this frame's inputs go to their own tick.
  bool timed_ = false;
  bool auto_play_ = false;
  bool steady_hud_ = false;
  bool festival_date_ = false;
  double now_ms_ = 0, song_ms_ = 0, input_ms_ = 0;
  bool has_music_ = false;
  FixedClock song_clock_;
  bool song_clock_running_ = false;
  std::uint32_t pending_pressed_ = 0;
  std::int64_t pending_tick_ = 0;
  int song_time_ = 0;
  int song_time_max_ = 0;
  int segment_ = 0;
  int position_ = 0;
  int beat60_ = 0;
  int flash_ = 0;
  int row_ = 0;
  int last_row_ = 0;
  int scored_ = 0;
  int last_scored_[2] = {0, 0};
  int press_count_[10] = {};
  int hit_count_[10] = {};
  int window_perfect_ = 0, window_great_ = 0, window_good_ = 0;
  int gain_max_ = 0, gain_min_ = 0, gain_loss_ = 0;

  // Service menu.
  int service_page_ = 0;     // 0 the list, 1 to 7 its pages, 8 EXIT, 9 BOOKKEEPING's RESET.
  int service_choice_ = 0;
  int service_item_ = 0;
  bool eeprom_tested_ = false;
  bool eeprom_ok_ = false;
  std::string eeprom_read_;
  unsigned lamp_count_ = 0;
  int sound_track_ = 0;
  int sound_effect_ = 0;
  int clear_item_ = 0;  // CLEAR BOOKKEEPING DATA ?: 0 YES, 1 NO.
  // The bookkeeping: coins of each slot and SERVICE credits, kept in the EEPROM.
  int coin1_count_ = 0, coin2_count_ = 0, service_count_ = 0;

  // Intro: frames of 160x120 in one sheet of 16 per row.
  Pixels intro_sheet_;
  int intro_frames_ = 0;
  Texture intro_texture_;
  bool intro_second_vsync_ = false;

  // Title wave: 128 points built once.
  bool wave_ready_ = false;
  int wave_shift_ = 0;
  static constexpr int kWavePoints = 180;  // SE; the 3rd had 128.
  float wave_x_[kWavePoints]{};
  float wave_y_[kWavePoints]{};
};

// The Gl2D's current matrix in the draw list's coordinates, for the BGAs.
Matrix list_matrix(const Gl2D& gl);

// Frame `index` of the intro as the screen shows it, 640x480 RGB. Each pixel of
// the 160x120 frame becomes a block of 4x4: rows 0 and 2 hold the pixel three times and
// black; rows 1 and 3 are black.
Pixels intro_screen(const Pixels& sheet, int index);

}  // namespace piu
