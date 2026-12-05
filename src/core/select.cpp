// The Premiere's selection (state 0xb): a carousel of four modes (EASY, HARD, DOUBLE or, with
// two players, BATTLE, and CRAZY), then a carousel of the chosen mode's songs. Phases as the
// binary numbers them: 0 load, 1 in, 2 modes, 3 out, 8 the list's loading, 9 a pause, 10 the
// songs, 11 the start. Phases 4 to 7 (four songs at random for BATTLE) are in the binary but
// nothing goes to them.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#include "core/machine.h"

namespace piu {
namespace {

constexpr int kStateSongLoad = 1;

constexpr int kSelectTrack = 2;  // The selection's music, AUDIO\002.AUD.

// Sound calls of the selection: effect, channel.
constexpr int kSoundConfirm = 4, kChannelConfirm = 3;
constexpr int kSoundStart = 3, kChannelStart = 2;
constexpr int kSoundMove = 0x10, kChannelMove = 4;
constexpr int kSoundCode = 2, kChannelCode = 1;

// Port: the loading of phase 8 is instant here, so the screen is held instead. At the first
// stage the original reads 099.DAT and the 34 textures of 90.DAT with the last picture of
// 097.dat on screen (estimated 2 s, as Perfect Collection's); from the 2nd stage on it shows
// LOAD%d while it loads: 4 s, the author's choice in The Collection.
constexpr int kHoldListLoad = 120;
constexpr int kHoldStagePicture = 240;

// The mode ids of the selection: 1 EASY, 2 HARD, 3 REMIX, 4 DOUBLE, 5 BATTLE,
// 6 CRAZY. Their bits in the engine's own (see kModeCrazy); the binary's are 0x10, 0x20,
// 0x100, 0x80, 0x40 and 0x400.
constexpr std::uint32_t kModeBits[7] = {0, 0x110, 0x210, 0x410, 0x20, 0x40, kModeCrazy | 0x10};
// 099.dat: the layer behind the mode carousel, by mode id.
constexpr int kModeLayer[7] = {6, 6, 5, 3, 4, 2, 1};
// 097.dat: the first frame of each mode's picture when it is chosen.
constexpr int kModeOutFrame[7] = {0, 0, 120, 360, 240, 480, 600};
// 99.dat's cards of the carousel, by place (with two players, place 2 takes BATTLE's).
// Pieces of arrow541.sp2.
constexpr int kPieceMirror = 0x18, kPieceRandom = 0x1e;

constexpr const char* kModeCards[5] = {"mm_ez", "mm_hd", "mm_db", "mm_cz", "mm_btl"};

// The game's table of jackets: 37 entries of a texture of 90.dat and four songs. The PREX's
// puts Space Fantasy (517) in CD26 and the songs taken from EXTRA (901 to 922; 923 and 924
// are not on the disc) in CD30 to CD35; CD10 and CD17 are not in 90.dat.
constexpr const char* kJacketNames[kJacketEntries] = {"cd01", "cd02", "cd03", "cd03", "cd04", "cd05", "cd06", "cd07", "cd08", "cd09", "cd10", "cd11", "cd12", "cd13", "cd14", "cd15", "cd16", "cd17", "cd18", "cd19", "cd20", "cd21", "cd22", "cd23", "cd24", "cd25", "cd26", "cd06", "cd11", "cd26", "cd27", "cd30", "cd31", "cd32", "cd33", "cd34", "cd35"};
constexpr int kJacketSongs[kJacketEntries][4] = {
    {101, 102, 103, 104},
    {105, 106, 107, 108},
    {109, 110, 111, 226},
    {0, 0, 0, 112},
    {113, 114, 115, 116},
    {117, 118, 119, 201},
    {202, 203, 204, 205},
    {206, 207, 208, 210},
    {211, 212, 213, 214},
    {215, 216, 217, 218},
    {219, 220, 221, 223},
    {224, 225, 301, 302},
    {303, 304, 305, 306},
    {307, 308, 309, 310},
    {311, 312, 313, 314},
    {315, 316, 317, 318},
    {319, 320, 321, 322},
    {323, 324, 325, 326},
    {327, 401, 402, 403},
    {404, 405, 406, 407},
    {408, 409, 410, 411},
    {412, 413, 414, 415},
    {501, 502, 503, 504},
    {505, 506, 507, 508},
    {509, 510, 511, 512},
    {513, 514, 515, 516},
    {517, 0, 0, 0},
    {0, 0, 0, 329},
    {0, 330, 0, 0},
    {0, 0, 601, 602},
    {603, 604, 605, 606},
    {901, 902, 903, 904},
    {905, 906, 907, 908},
    {909, 910, 911, 912},
    {913, 914, 915, 916},
    {917, 918, 919, 920},
    {921, 922, 923, 924},
};

std::string three_digits(int n) {
  char text[16];
  std::snprintf(text, sizeof text, "%03d", n);
  return text;
}

}  // namespace

StageCfg parse_stage_cfg(const std::string& text) {
  // strtok on " \n\r\t" for the first word of each line; a T line goes on with ":\n\r",
  // an S line with " \n\r\t". MODE keeps where each list starts (up to nine) and END closes them.
  StageCfg cfg;
  int modes = 0;
  int first[9] = {};
  std::size_t at = 0;
  const auto token = [](const std::string& line, std::size_t& i, const char* separators) {
    while (i < line.size() && std::strchr(separators, line[i]) != nullptr) ++i;
    std::size_t j = i;
    while (j < line.size() && std::strchr(separators, line[j]) == nullptr) ++j;
    std::string word = line.substr(i, j - i);
    i = j < line.size() ? j + 1 : j;
    return word;
  };
  while (at < text.size()) {
    std::size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    const std::string line = text.substr(at, end - at);
    at = end + 1;
    std::size_t i = 0;
    const std::string head = token(line, i, " \n\r\t");
    if (head == "S") {
      StageSong song;
      song.level = std::atoi(token(line, i, " \n\r\t").c_str()) & 0xff;
      if (song.level != 0) {
        if (song.level > 11) {
          song.flag = 1;
          song.level -= 10;
        }
        song.id = std::atoi(token(line, i, " \n\r\t").c_str()) & 0xffff;
      }
      cfg.songs.push_back(song);
    } else if (head == "T") {
      StageTitle title;
      title.id = std::atoi(token(line, i, ":\n\r").c_str());
      title.bpm = static_cast<float>(std::atof(token(line, i, ":\n\r").c_str()));
      title.name = token(line, i, ":\n\r");
      cfg.titles.push_back(title);
    } else if (head == "MODE") {
      if (modes <= 8) first[modes++] = static_cast<int>(cfg.songs.size());
    }
  }
  for (int k = 0; k < kLists; ++k) {
    if (k + 1 < modes) {
      cfg.first[k] = first[k];
      cfg.count[k] = first[k + 1] - first[k];
    }
  }
  return cfg;
}

int Machine::countdown() const { return 0x1e - static_cast<int>(since_reset_ / 0xf0); }

void Machine::select_play(Gl2D& gl) {
  // TEST goes to the service menu; else the phase, then (when the frame began on the modes
  // or the songs, so also on the frame that chooses) the joining and the codes.
  if ((pressed_ & input::kTest) != 0) {
    state_ = 0x1c;
    return;
  }
  const int phase = select_phase_;
  switch (select_phase_) {
    case 0: select_load(); break;
    case 1: select_mode_in(gl); break;
    case 2: select_mode(gl); break;
    case 3: select_mode_out(gl); break;
    case 7:
    case 11: select_list_start(); break;
    case 8: select_list_load(gl); break;
    case 9: select_list_wait(); break;
    case 10: select_list(gl); break;
    default: break;
  }
  if (phase == 2 || phase == 6 || phase == 10) {
    select_join();
    select_codes();
  }
  // The list's loading and the start leave the frame count as they set it; the background's
  // count moves only on the modes' screens and the songs'.
  if (phase != 8 && phase != 7 && phase != 11) ++select_frame_;
  if (phase == 1 || phase == 2 || phase == 10) select_background_ += 2;
}

void Machine::select_load() {
  // 099.dat and its 02.tga (the countdown), the five cards of 99.dat (its BGA is
  // loaded too and never drawn), 097.dat; the music.
  host_.stop_track();
  load_bga(screen_, "099");
  digits_ = host_.texture("png/099/02");
  for (int k = 0; k < 5; ++k) modes_[k] = host_.texture(std::string("png/99/") + kModeCards[k]);
  load_bga(menu_, "097");
  bga_color(1, 1);
  select_frame_ = 0;
  select_mode_ = 0;
  select_last_ = -1;
  select_choice_ = -1;
  select_car_ = 0;
  select_phase_ = 1;
  host_.play_track(kSelectTrack);
}

void Machine::select_input() {
  // Each player in: center marks (0), down-left (2) and down-right (3) move; a press
  // restarts the frame count. A held down arrow moves again once the count passes 12.
  const std::uint32_t m = select_bits();
  for (int p = 0; p < 2; ++p) {
    if ((m & (1u << p)) == 0) continue;
    const std::uint32_t pressed = pressed_ >> (p * input::kPlayer2Shift);
    const std::uint32_t held = held_ >> (p * input::kPlayer2Shift);
    constexpr std::uint32_t kPanels[3] = {input::kCenter, input::kDownLeft, input::kDownRight};
    constexpr int kChoices[3] = {0, 2, 3};
    for (int i = 0; i < 3; ++i) {
      if ((pressed & kPanels[i]) == 0) continue;
      select_last_ = select_choice_;
      select_choice_ = kChoices[i];
      select_frame_ = 0;
    }
    if (select_frame_ <= 0xc) continue;
    if ((select_choice_ == 2 && (held & input::kDownLeft) != 0) || (select_choice_ == 3 && (held & input::kDownRight) != 0)) {
      select_frame_ = 0;
      host_.play_sound(kSoundMove, kChannelMove, false);
    }
  }
}

void Machine::select_mode_in(Gl2D& gl) {
  // 099.dat's layer 6 at t % 30 + 630, 099.dat at min(c / 2, 30) + 120, the carousel
  // still, the players; 48 frames.
  const int k = select_frame_ / 2;
  draw_layer(gl, screen_, 6, select_background_ % 0x1e + 0x276);
  draw_bga(gl, screen_, std::min(k, 0x1e) + 0x78);
  draw_carousel(gl, false, 0, select_frame_);
  draw_players(gl, false);
  if (k < 0x18) return;
  select_frame_ = 0;
  since_reset_ = 0;
  select_phase_ = 2;
}

void Machine::select_mode(Gl2D& gl) {
  // The marked mode's layer of 099.dat, 099.dat at 60, the countdown in yellow, the
  // players, the carousel (sliding for 20 frames after a move), the modifiers and the HUD,
  // and the marked card's echo. Center twice chooses; so does the end of the 30 seconds
  // (EASY if nothing was stepped).
  const int seconds = countdown();
  // The layer of the card in the middle as it stands (BATTLE's as soon as P2 joins).
  draw_layer(gl, screen_, kModeLayer[car_mode()], select_background_ % 0x1e + 0x276);
  draw_bga(gl, screen_, 0x3c);
  gl.color(1, 1, 0, 1);
  draw_countdown(gl, seconds);
  draw_players(gl, false);
  int dir = 0;
  if (select_choice_ == 2 && select_frame_ < 0x14) dir = select_frame_;
  if (select_choice_ == 3 && select_frame_ < 0x14) dir = -select_frame_;
  draw_carousel(gl, false, dir, select_frame_);
  draw_modifiers(gl);
  draw_hud(gl);
  if (select_choice_ == 0 || select_choice_ == 1) {
    gl.push();
    gl.scale(1.1f, 1.1f);
    draw_card_echo(gl, false, select_frame_);
    gl.pop();
  }
  if (select_frame_ > 3) select_input();
  if (select_choice_ != -1) select_mode_ = car_mode();
  if (select_frame_ == 0) {
    if (select_choice_ == 2) {
      if (--select_car_ < 0) select_car_ = 3;
    } else if (select_choice_ == 3) {
      if (++select_car_ >= 4) select_car_ = select_frame_;
    }
  }
  const bool again = select_last_ == select_choice_ && select_last_ != -1 && select_choice_ < 2;
  if (!again && seconds >= 1) return;
  // The card in the middle (EASY if nothing was stepped); the music stops at once.
  if (select_choice_ == -1) select_choice_ = 0;
  select_mode_ = car_mode();
  players_ |= kModeBits[select_mode_ >= 0 && select_mode_ < 7 ? select_mode_ : 0];
  select_frame_ = 0;
  select_phase_ = 3;
  host_.stop_track();
  host_.play_sound(kSoundConfirm, kChannelConfirm, false);
}

int Machine::car_mode() const {
  // The place in the middle: EASY, HARD, DOUBLE (BATTLE with two players), CRAZY.
  switch (((select_car_ % 4) + 4) % 4) {
    case 0: return 1;
    case 1: return 2;
    case 2: return (select_bits() & 3) == 3 ? 5 : 4;
    default: return 6;
  }
}

void Machine::select_mode_out(Gl2D& gl) {
  // 097.dat alone, from the chosen mode's first frame, for 30 frames; then the
  // list's loading (phase 8). BATTLE first marks 0x1000 (P2 plays P1's steps).
  last_menu_frame_ = select_frame_ + kModeOutFrame[select_mode_ >= 0 && select_mode_ < 7 ? select_mode_ : 0];
  draw_bga(gl, menu_, last_menu_frame_);
  if (select_frame_ < 0x1e) return;
  host_.stop_track();
  if ((players_ & 0x40) != 0) players_ = (players_ & ~0x3000u) | 0x1000u;
  select_phase_ = 8;
}

void Machine::select_list_load(Gl2D& gl) {
  // The first stage makes every song playable again (the game never takes a played song
  // out); the later ones show LOAD4 at the 2nd stage and LOAD%d after. Then 099.dat again
  // with 02.tga and 07.tga (the levels), the 37 textures of 90.dat (the jackets), and the
  // list of the mode: EASY, HARD, DOUBLE, REMIX,
  // REMIXDB, REMIXCZ, CRAZY, in this order of the bits; BATTLE's goes by the stage.
  if (load_hold_ < 0) {
    host_.stop_track();
    if (stage_ == 0) {
      load_hold_ = kHoldListLoad;
      title_ready_ = false;
    } else {
      load_hold_ = kHoldStagePicture;
      // The PREX shows LOAD4 at the 2nd stage and LOAD<stage> after (the Premiere: LOAD4 only
      // after 27 December 2000, the Family Festival).
      show_picture(stage_ == 1 ? std::string("load4") : "load" + std::to_string(stage_));
    }
  }
  if (load_hold_ > 0) {
    --load_hold_;
    if (title_ready_) {
      const Color keep = gl.color();
      gl.color(1, 1, 1, 1);
      gl.quad(title_texture_.id, {0, 480, 0, 0}, {640, 480, 1, 0}, {640, 0, 1, 1}, {0, 0, 0, 1});
      gl.color(keep);
    } else if (stage_ == 0) {
      draw_bga(gl, menu_, last_menu_frame_);
    }
    return;
  }
  load_hold_ = -1;
  if (stage_ == 0) available_.assign(stage_cfg_.songs.size(), 1);
  load_bga(screen_, "099");
  digits_ = host_.texture("png/099/02");
  levels_ = host_.texture("png/099/07");
  for (int e = 0; e < kJacketEntries; ++e) jackets_[e] = host_.texture(std::string("png/90/") + kJacketNames[e]);
  bga_color(1, 1);
  since_reset_ = 0;
  select_frame_ = 0;
  select_last_ = -1;
  select_choice_ = -1;
  select_car_ = 0;
  select_phase_ = 9;
  const std::uint32_t m = select_bits();
  if ((m & 0x10) != 0) {
    list_ = kListEasy;
  } else if ((m & 0x20) != 0) {
    list_ = kListHard;
  } else if ((m & 0x80) != 0) {
    list_ = kListDouble;
  } else if ((m & 0x100) != 0) {
    list_ = kListRemix;
  } else if ((m & 0x200) != 0) {
    list_ = kListRemixDb;
  } else if ((m & 0x800) != 0) {
    list_ = kListRemixCz;
  } else if ((m & 0x400) != 0) {
    list_ = kListCrazy;
  } else if ((m & 0x40) != 0) {
    // The PREX's BATTLE takes the list of the chart it plays at each stage: EASY's at the 1st
    // (E1), HARD's at the 2nd (H1) and CRAZY's from the 3rd on (H3); past a 4th, EASY's.
    list_ = stage_ == 1 ? kListHard : (stage_ == 2 || stage_ == 3) ? kListCrazy : kListEasy;
  } else {
    list_ = kListEasy;
  }
  build_list();
}

void Machine::select_list_wait() {
  // 30 frames with nothing drawn, then the list with its 60 seconds.
  if (select_frame_ < 0x1e) return;
  select_phase_ = 10;
  since_reset_ = 0;
  select_frame_ = 0;
  bga_color(1, 1);
}

void Machine::select_list(Gl2D& gl) {
  // The mode's layer of 099.dat, 099.dat at 0, the arrows (layers 27/28 and 30/31 at
  // 90, playing for 90 frames after their move), the carousel of jackets, the marked
  // jacket's echo, the level of the jacket in the middle, the countdown of 60 seconds, the
  // players, the modifiers and the HUD. After 30 frames on a marked song, its preview.
  const int seconds = 0x3c - static_cast<int>(since_reset_ / 0xf0);
  const std::uint32_t m = select_bits();
  gl.push();
  int layer = -1;
  if ((m & 0x10) != 0) {
    layer = 6;
  } else if ((m & 0x20) != 0) {
    layer = 5;
  } else if ((m & 0x80) != 0) {
    layer = 4;
  } else if ((m & 0xb00) != 0) {
    layer = 3;
  } else if ((m & 0x400) != 0) {
    layer = 1;
  } else if ((m & 0x40) != 0) {
    layer = 2;
  }
  if (layer >= 0) draw_layer(gl, screen_, layer, select_background_ % 0x1e + 0x276);
  gl.pop();
  draw_bga(gl, screen_, 0);
  for (int i = 2; i < 4; ++i) {
    const int t = (i == select_choice_ && select_frame_ < 0x5a ? select_frame_ : 0) + 0x5a;
    draw_layer(gl, screen_, i == 2 ? 0x1b : 0x1e, t);
    draw_layer(gl, screen_, i == 2 ? 0x1c : 0x1f, t);
  }
  int dir = 0;
  if (select_choice_ == 2 && select_frame_ < 0x14) dir = select_frame_;
  if (select_choice_ == 3 && select_frame_ < 0x14) dir = -select_frame_;
  gl.push();
  draw_carousel(gl, true, dir, select_frame_);
  gl.pop();
  if (select_choice_ == 0 || select_choice_ == 1) {
    gl.push();
    gl.scale(1.1f, 1.1f);
    draw_card_echo(gl, true, select_frame_);
    gl.pop();
  }
  if (dir == 0) {
    gl.color(1, 1, 1, 1);
    draw_level(gl);
  }
  gl.color(1, 1, 0, 1);
  draw_countdown(gl, seconds);
  draw_players(gl, true);
  draw_modifiers(gl);
  draw_hud(gl);
  if (select_frame_ > 3) select_input();
  if (select_frame_ == 0) {
    host_.stop_track();
    if (select_choice_ == 2) {
      if (--select_car_ < 0) select_car_ = list_count_ - 1;
    } else if (select_choice_ == 3) {
      if (++select_car_ >= list_count_) select_car_ = 0;
    }
  } else if (select_last_ != select_choice_ && select_frame_ == 0x1e) {
    // The preview: AUDIO\\D<song>.AUD.
    host_.stop_track();
    if (select_choice_ == 0 || select_choice_ == 1) host_.play_preview(list_index(select_choice_ + select_car_));
  }
  const bool again = select_last_ == select_choice_ && select_last_ != -1 && select_choice_ < 2;
  if (!again && seconds >= 1) return;
  if (select_choice_ == -1 || select_choice_ >= 2) select_choice_ = 0;
  song_choice_ = select_choice_;
  since_reset_ = 0;
  select_frame_ = 0;
  select_phase_ = 11;
  host_.play_sound(kSoundConfirm, kChannelConfirm, false);
}

void Machine::select_list_start() {
  // The chart of the song in the middle (+ the choice, always 0 here): BATTLE E1, H1 and H3
  // at its 1st, 2nd and 3rd stage (the Premiere: H1 at every one); DOUBLE and REMIXDB "_DB"
  // (P2's modifiers go to P1 when P2 is in); the rest chart 1 alone (or with a code of P2's
  // steps) and 2 for two players: E for EASY, H for HARD and REMIX; CRAZY and REMIXCZ H3
  // alone and H4 for two players (the Premiere: H3 for both). The song stays in the list.
  // Then T<song>.PNZ and "run <chart> -S|-D <song>".
  host_.stop_track();
  const int song = list_index(select_car_ + song_choice_);
  const std::uint32_t m = select_bits();
  std::string chart;
  if ((m & 0x40) != 0) {
    chart = stage_ == 1 ? "_h1" : stage_ == 2 ? "_h3" : "_e1";
    chart_flag_ = "-S";
  } else if ((m & 0x280) != 0) {
    if ((m & 2) != 0) mods_[0] = mods_[1];
    chart = "_db";
    chart_flag_ = "-D";
  } else {
    const std::uint32_t kind = m & 0xff0;
    const bool two = (m & 3) == 3 && (m & 0x3000) == 0;
    if (kind == 0x400 || kind == 0x800) {
      chart = two ? "_h4" : "_h3";
    } else if (kind == 0x20 || kind == 0x100) {
      chart = two ? "_h2" : "_h1";
    } else {
      chart = two ? "_e2" : "_e1";
    }
    chart_flag_ = "-S";
  }
  chart_ = three_digits(song) + chart;
  song_id_ = song;
  show_picture("t" + three_digits(song));
  since_reset_ = 0;
  state_ = kStateSongLoad;
}

void Machine::select_join() {
  // Center of a player who has not joined, while there are credits, the carousel's 4th place
  // is not in the middle and the mode is not DOUBLE or REMIXDB (the credits are looked at
  // once for both). The PREX moved CRAZY to the 4th card of the modes, so nobody joins while
  // it is in the middle; on the songs, nobody joins on the list's 4th song.
  if (credits() == 0 || select_car_ == 3 || (select_bits() & 0x280) != 0) return;
  for (int k = 0; k < 2; ++k) {
    if ((players_ & (1u << k)) == 0 && (pressed_ & input::kCenter << (k * input::kPlayer2Shift)) != 0) {
      host_.play_sound(kSoundStart, kChannelStart, false);
      spend_credit();
      players_ |= 1u << k;
      if (config_.game_mode == 1) players_ |= 0x1000;
    }
  }
}

void Machine::select_codes() {
  // Each player in keeps his last five panels and his last three (1 DL, 2 DR, 4 C,
  // 8 UL, 0x10 UR), not in BATTLE. Any panel of a pad then looks for its codes and plays
  // effect 3, joined or not.
  constexpr std::uint8_t kPanels[5] = {1, 2, 4, 8, 0x10};
  const bool battle = (players_ & 0x40) != 0;
  for (int k = 0; k < 2; ++k) {
    if ((players_ & (1u << k)) == 0) continue;
    for (int i = 0; i < 5; ++i) {
      if ((pressed_ & static_cast<std::uint32_t>(kPanels[i]) << (k * input::kPlayer2Shift)) == 0) continue;
      if (battle) continue;
      std::memmove(code5_[k], code5_[k] + 1, 4);
      code5_[k][4] = kPanels[i];
      std::memmove(code3_[k], code3_[k] + 1, 2);
      code3_[k][2] = kPanels[i];
    }
  }
  for (int k = 0; k < 2; ++k) {
    if (((pressed_ >> (k * input::kPlayer2Shift)) & 0x1f) != 0) {
      check_codes(k);
      host_.play_sound(kSoundStart, kChannelStart, false);
    }
  }
}

void Machine::check_codes(int player) {
  // For both players, not in BATTLE. Nine codes of five panels and a tenth, 0 0 0 UL UL,
  // that only clears them (the table runs into the codes of three, so UL UL just after a
  // clearing is lost); then two of three
  // for the speed: UL UL UL goes 1, 2, 4, 8, at random, 1; UR UR UR goes 8, 4, 2, 1, at
  // random, and from random to 4 (the binary sets 8 and reads it back as the speed before).
  // A code found clears its panels. Effect 2 when the modes or the modifiers changed.
  static constexpr std::uint8_t kCodes5[10][5] = {{1, 2, 1, 2, 1},  {8, 8, 16, 16, 4}, {8, 1, 16, 2, 4},
                                                  {8, 1, 2, 16, 4}, {8, 16, 4, 8, 16}, {8, 16, 8, 16, 4},
                                                  {16, 8, 16, 8, 4}, {1, 8, 16, 2, 4}, {1, 4, 2, 4, 1},
                                                  {0, 0, 0, 8, 8}};
  static constexpr std::uint8_t kCodes3[2][3] = {{8, 8, 8}, {16, 16, 16}};
  if ((players_ & 0x40) != 0) return;
  const std::uint32_t before_players = players_;
  std::uint32_t& mods = mods_[player];
  const std::uint32_t before_mods = mods;
  for (int code = 0; code < 10; ++code) {
    if (std::memcmp(code5_[player], kCodes5[code], 5) != 0) continue;
    switch (code) {
      case 0: players_ &= 0xfff, mods = 0; break;                   // all off
      case 1: mods = (mods & ~0x100u) ^ 0x10; break;                // vanish
      case 2: mods ^= 0x20; break;                                  // mirror
      case 3: mods = (mods & ~0x100u) ^ 0x40; break;                // random
      case 4: mods ^= 0x80; break;                                  // no arrows
      case 5: players_ = (players_ & ~0x2000u) ^ 0x1000; break;     // P2 the same steps
      case 6: players_ = (players_ & ~0x1000u) ^ 0x2000; break;     // P2 the mirrored steps
      case 7: players_ ^= 0x4000; break;                            // DOUBLE: both halves
      case 8: mods = (mods & ~0x50u) ^ 0x100; break;                // appear
      default: break;
    }
    std::memset(code5_[player], 0, 5);
    break;
  }
  for (int code = 0; code < 2; ++code) {
    if (std::memcmp(code3_[player], kCodes3[code], 3) != 0) continue;
    const std::uint32_t cleared = mods & ~0x20eu;
    if (code == 0) {
      if ((mods & 0x200) != 0) {
        mods = cleared;
      } else if ((mods & 8) != 0) {
        mods = cleared ^ 0x200;
      } else if ((mods & 4) != 0) {
        mods = cleared ^ 8;
      } else if ((mods & 2) != 0) {
        mods = cleared ^ 4;
      } else {
        mods = cleared ^ 2;
      }
    } else {
      if ((mods & 0x200) != 0) mods = cleared ^ 8;
      const std::uint32_t speed = mods;
      const std::uint32_t base = mods & ~0x20eu;
      if ((speed & 8) != 0) {
        mods = base ^ 4;
      } else if ((speed & 4) != 0) {
        mods = base ^ 2;
      } else if ((speed & 2) != 0) {
        mods = base;
      } else {
        mods = base ^ 0x200;
      }
    }
    std::memset(code3_[player], 0, 3);
  }
  if (before_players != players_ || before_mods != mods) host_.play_sound(kSoundCode, kChannelCode, false);
}

std::uint32_t Machine::select_bits() const {
  // players_ in the game's own bits: 0x10 EASY, 0x20 HARD, 0x40 BATTLE, 0x80 DOUBLE,
  // 0x100 REMIX, 0x200 REMIXDB, 0x400 CRAZY, 0x800 REMIXCZ; the rest as they are.
  const std::uint32_t p = players_;
  std::uint32_t m = p & ~0xff0u;
  if ((p & 0x40) != 0) m |= 0x40;
  if ((p & 0x800) != 0) {
    m |= 0x200;
  } else if ((p & 0x20) != 0) {
    m |= 0x80;
  }
  if ((p & 0x400) != 0) {
    m |= (p & kModeCrazy) != 0 ? 0x800 : 0x100;
  } else if ((p & kModeCrazy) != 0) {
    m |= 0x400;
  }
  if ((p & 0x100) != 0) m |= 0x10;
  if ((p & 0x200) != 0) m |= 0x20;
  return m;
}

void Machine::draw_mode_card(Gl2D& gl, int place) {
  // The place wraps into 0 to 3 (EZ, HD, DB, CZ; with two players the third is
  // BATTLE's), a 230x176 quad of MM_xx.TGA.
  int k = place;
  if (k < 0) k += 4;
  if (k >= 4) k -= 4;
  if ((select_bits() & 3) == 3 && k == 2) k = 4;
  // The left-most card of a move to the right (place -5) reads the word before the table,
  // never written: texture 0, so no picture (its alpha is below zero anyway).
  const Texture& t = k == -1 ? white_ : modes_[k];
  const Texture& card = t.valid() ? t : white_;
  gl.tile(card.id, card.width, card.height, {-115, -88, 0.0390625f, 0.69140625f}, {115, -88, 0.9375f, 0.69140625f}, {115, 88, 0.9375f, 0},
          {-115, 88, 0.0390625f, 0});
}

void Machine::draw_jacket_card(Gl2D& gl, int place) {
  // The place wraps once into the list; the first entry of the jackets'
  // table that holds the song gives its texture and its quarter (two by two, 0.5 x 0.375),
  // 220x162. (Ids 1 and 2, none in stage.cfg's lists, would look for a whole texture from the
  // 22nd entry on and find none.)
  int k = place;
  if (k < 0) k += list_count_;
  if (k >= list_count_) k -= list_count_;
  const int song = k >= 0 && k < static_cast<int>(sizeof(list_songs_) / sizeof(list_songs_[0])) ? list_songs_[k].id : 0;
  for (int e = 0; e < kJacketEntries; ++e) {
    for (int j = 0; j < 4; ++j) {
      if (kJacketSongs[e][j] != song) continue;
      const Texture& jacket = jackets_[e].valid() ? jackets_[e] : white_;
      const float u0 = static_cast<float>(j % 2) * 0.5f, u1 = static_cast<float>(j % 2 + 1) * 0.5f;
      const float v0 = static_cast<float>(j / 2) * 0.375f, v1 = static_cast<float>(j / 2 + 1) * 0.375f;
      gl.tile(jacket.id, jacket.width, jacket.height, {-110, -81, u0, v1}, {110, -81, u1, v1}, {110, 81, u1, v0},
              {-110, 81, u0, v0});
      return;
    }
  }
}

void Machine::draw_card(Gl2D& gl, bool list, int place) {
  if (list) {
    draw_jacket_card(gl, place);
  } else {
    draw_mode_card(gl, place);
  }
}

void Machine::draw_carousel(Gl2D& gl, bool list, int dir, int c) {
  // Modes at y 333 and songs at y 325, the same code. Nine cards from the
  // marked one (select_car_): four to the right, four to the left, then the marked one in
  // the middle. dir is the frame of a move (+ to the left, - to the right) for 20 frames,
  // else 0; c the frame count. Alphas below 0 and above 1 are left as they are.
  const float y = list ? 325.0f : 333.0f;
  const int s = dir > 0 ? 1 : dir < 0 ? -1 : 0;
  const auto d = static_cast<double>(dir);
  gl.color(1, 1, 1, 1);
  // The frame (layer 47 at 120): under the cards when nothing is marked; over them, besides
  // its own animation, when a card is marked and still.
  if (select_choice_ != 0) draw_layer(gl, screen_, 0x2f, 0x78);
  gl.push();
  for (int k = 4; k > 0; --k) {
    gl.color(1, 1, 1, static_cast<float>(1.0 - (d / 20.0 + k) * 0.25));
    gl.push();
    int x = 0;
    switch (k) {
      case 4: x = 580; break;
      case 3: x = s == -1 ? 2 * dir + 560 : dir + 560; break;
      case 2: x = s == 1 ? 2 * dir + 520 : s == -1 ? 3 * dir + 520 : 520; break;
      default: x = s == 1 ? 3 * dir + 460 : s == -1 ? 6 * (dir - 3) + 460 : 460; break;
    }
    gl.translate(static_cast<float>(x), y);
    const auto sc = static_cast<float>(1.0 - (k + d / 20.0) / 10.0);
    gl.scale(sc, sc);
    draw_card(gl, list, k + select_car_ + s);
    gl.pop();
  }
  gl.pop();
  gl.push();
  for (int k = -4; k < 1; ++k) {
    const int ak = std::abs(k);
    gl.color(1, 1, 1, static_cast<float>(1.0 - (ak - d / 20.0) * 0.25));
    gl.push();
    int x = 0;
    switch (k) {
      case -4: x = 80; break;
      case -3: x = s != 0 ? 2 * dir + 100 : 100; break;
      case -2: x = s == 1 ? 3 * dir + 140 : s == -1 ? 2 * dir + 140 : 140; break;
      case -1: x = s == 1 ? 6 * dir + 200 : s == -1 ? 3 * dir + 200 : 200; break;
      default: x = s == 1 ? 6 * (dir + 3) + 320 : s == -1 ? 6 * (dir - 1) + 320 : 320; break;
    }
    gl.translate(static_cast<float>(x), y);
    float sc = static_cast<float>(1.0 - (ak - d / 20.0) / 10.0);
    if (k == 0) {
      if (s == 1) {
        sc = static_cast<float>(1.0 - (k + d / 20.0) / 10.0);
      } else if (s == 0 && select_choice_ == 0) {
        sc = 1.1f;
      }
    }
    gl.scale(sc, sc);
    draw_card(gl, list, k + select_car_ + s);
    gl.pop();
  }
  gl.pop();
  if (select_choice_ == 0) {
    draw_layer(gl, screen_, 0x2f, c >= 0x16 ? 0xe8 : c + 0xd2);
    draw_layer(gl, screen_, 0x17, c % 0x78 + 0x96);
    draw_layer(gl, screen_, 0x1b, c % 0x1e + 0x96);
  } else {
    draw_layer(gl, screen_, 0x1b, 0x2d);
  }
  if (select_choice_ == 0 && s == 0) draw_layer(gl, screen_, 0x2f, 0x78);
  if (s == 0) {
    gl.push();
    gl.color(1, 1, 1, 1);
    gl.translate(320, y);
    if (select_choice_ == 0) gl.scale(1.1f, 1.1f);
    draw_card(gl, list, select_car_);
    gl.pop();
    draw_layer(gl, screen_, 0x1d, 0x2d);
    draw_layer(gl, screen_, 0x1c, 0x2d);
  } else if (s == -1) {
    draw_layer(gl, screen_, 0x16, c % 0x78 + 0x96);
    draw_layer(gl, screen_, 0x1c, c % 0x1e + 0x96);
    draw_layer(gl, screen_, 0x1d, 0x2d);
  } else {
    draw_layer(gl, screen_, 0x15, c % 0x78 + 0x96);
    draw_layer(gl, screen_, 0x1d, c % 0x1e + 0x96);
    draw_layer(gl, screen_, 0x1c, 0x2d);
  }
  // Up-left or up-right held on either pad (the speed codes).
  const std::uint32_t held = held_ | held_ >> input::kPlayer2Shift;
  if ((held & input::kUpLeft) != 0) draw_layer(gl, screen_, 0x13, c % 0x78 + 0x96);
  if ((held & input::kUpRight) != 0) draw_layer(gl, screen_, 0x14, c % 0x78 + 0x96);
  gl.color(1, 1, 1, 1);
}

void Machine::draw_card_echo(Gl2D& gl, bool list, int c) {
  // Modes at (291, 303) and songs at (291, 295), inside a scale of 1.1: the
  // marked card three times growing and fading, f = c % 50: scale 1 + f/150 with alpha
  // 1 - f/30; while f < 40, 1 + f/100 and 1 - f/20; while f < 20, 1 + f/50 and 1 - f/10.
  const int f = c % 0x32;
  const auto ff = static_cast<double>(f);
  gl.push();
  gl.translate(291, list ? 295.0f : 303.0f);
  struct Echo {
    int below;
    double grow, fade;
  };
  constexpr Echo kEchoes[3] = {{0x3c, 150.0, 30.0}, {0x28, 100.0, 20.0}, {0x14, 50.0, 10.0}};
  for (const Echo& e : kEchoes) {
    if (f >= e.below) continue;
    gl.push();
    const auto sc = static_cast<float>(ff / e.grow + 1.0);
    gl.scale(sc, sc);
    gl.color(1, 1, 1, static_cast<float>(1.0 - ff / e.fade));
    draw_card(gl, list, select_car_ + select_choice_);
    gl.pop();
  }
  gl.pop();
}

void Machine::draw_players(Gl2D& gl, bool list) {
  // Modes and songs: one layer of 099.dat per player at its frame + c % 90:
  // in (42/36 at 390), in with a card marked (40/34 at 570), the other side of DOUBLE (39/33 at 660), with credits (43/37 at 300),
  // without (44/38 at 210).
  const std::uint32_t m = select_bits();
  const int k = select_frame_ % 0x5a;
  for (int p = 0; p < 2; ++p) {
    int layer = 0, t = 0;
    if ((m & (1u << p)) != 0) {
      // The PREX draws both screens' players with one function: in (42/36 at 390), in
      // with a card marked (40/34 at 570).
      if (select_choice_ != 0) {
        layer = p == 0 ? 0x2a : 0x24;
        t = 0x186;
      } else {
        layer = p == 0 ? 0x28 : 0x22;
        t = 0x23a;
      }
    } else if ((m & 0x280) != 0) {
      layer = p == 0 ? 0x27 : 0x21;
      t = 0x294;
    } else if (credits() != 0) {
      layer = p == 0 ? 0x2b : 0x25;
      t = 0x12c;
    } else {
      layer = p == 0 ? 0x2c : 0x26;
      t = 0xd2;
    }
    draw_layer(gl, screen_, layer, t + k);
  }
}

void Machine::draw_countdown(Gl2D& gl, int seconds) {
  // Two cells of 48x40 of 099.dat's 02.tga (five a row from v = 0.6328), the units
  // at (584, 437) and the tens 40 px to their left, in the color of the moment.
  if (!digits_.valid()) return;
  int value = seconds;
  int x = 0x248;
  for (int i = 0; i < 2; ++i) {
    const int d = value % 10;
    const float u0 = static_cast<float>(d % 5) * 0.1875f;
    const float v0 = static_cast<float>(d / 5) * 0.15625f + 0.6328125f;
    const float u1 = u0 + 0.1875f, v1 = v0 + 0.15625f;
    const auto fx = static_cast<float>(x);
    gl.tile(digits_.id, digits_.width, digits_.height, {fx, 0x1b5 + 40, u0, v0}, {fx, 0x1b5, u0, v1}, {fx + 48, 0x1b5, u1, v1},
            {fx + 48, 0x1b5 + 40, u1, v0});
    value /= 10;
    x -= 0x28;
  }
}

void Machine::draw_level(Gl2D& gl) {
  // The marked song's level, a 24x24 cell of 099.dat's 07.tga at (320, 179).
  static constexpr int kCells[11][2] = {{450, 115}, {186, 0},  {208, 0},  {232, 0},  {162, 24}, {186, 24},
                                        {208, 24},  {232, 24}, {162, 48}, {186, 48}, {208, 48}};
  int k = select_car_;
  if (k < 0) k += list_count_;
  if (k >= list_count_) k -= list_count_;
  const int level = k >= 0 && k < list_count_ ? list_songs_[k].level : 0;
  if (level < 0 || level > 10) return;
  const float u0 = static_cast<float>(kCells[level][0]) * 0.00390625f;
  const float v0 = static_cast<float>(kCells[level][1]) * 0.00390625f;
  const float u1 = u0 + 0.09375f, v1 = v0 + 0.09375f;
  const Texture& cells = levels_.valid() ? levels_ : white_;
  gl.tile(cells.id, cells.width, cells.height, {0x140, 0xcb, u0, v0}, {0x140, 0xb3, u0, v1}, {0x158, 0xb3, u1, v1}, {0x158, 0xcb, u1, v0});
}

void Machine::draw_modifiers(Gl2D& gl) {
  // The icons of the codes, the stage and the DEMO mark.
  gl.color(1, 1, 1, 1);
  if ((players_ & 0x40) == 0) {
    if ((players_ & 0x1000) != 0) ui_.piece(gl, 4, 0x118, kPieceMirror);
    if ((players_ & 0x2000) != 0) ui_.piece(gl, 4, 0x118, kPieceRandom);
  }
  // Each player's modifiers down his side (P1 x 4, P2 x 600); DOUBLE shows them once.
  for (int k = 0; k < 2; ++k) {
    if ((select_bits() & 0x280) != 0 && (players_ & (k == 0 ? 2u : 1u)) != 0) continue;
    const std::uint32_t m = mods_[k];
    const int x = k == 0 ? 4 : 600;
    if ((m & 0x0e) != 0) ui_.piece(gl, x, 0xf0, 0x1b);   // speed
    if ((m & 0x200) != 0) ui_.piece(gl, x, 0xf0, 0x32);  // random speed
    if ((m & 0x10) != 0) ui_.piece(gl, x, 200, 0x1a);    // VANISH
    if ((m & 0x100) != 0) ui_.piece(gl, x, 200, 0x23);   // APPEAR
    if ((m & 0x20) != 0) ui_.piece(gl, x, 0xa0, 0x19);   // MIRROR
    if ((m & 0x40) != 0) ui_.piece(gl, x, 0x78, 0x20);   // RANDOM
    if ((m & 0x80) != 0) ui_.piece(gl, x, 0x50, 0x1f);   // no arrows
  }
  if (state_ != 2 || game_phase_ != 0) return;
  // The stage, at (279, 440): 0x2c 1st, 0x2d 2nd, 0x2e the last (always in EVENT, and the
  // 2nd of REMIX), 0x2f the 4th.
  int piece = -1;
  switch (stage_) {
    case 0: piece = config_.game_mode == 1 ? 0x2e : 0x2c; break;
    case 1: piece = (players_ & 0xc00) != 0 ? 0x2e : 0x2d; break;
    case 2: piece = 0x2e; break;
    case 3: piece = 0x2f; break;
    default: break;
  }
  if (piece >= 0) ui_.piece(gl, 0x117, 0x1b8, piece);
  if ((players_ & 0x100000) != 0) {
    // DEMO, blinking, at (120, 20) and (520, 20): piece 38 of arrow542.
    if (steady_hud_) {
      // Anti screen burn: blends like the two frames together (0.5 * yellow + 0.5 * half black).
      gl.color(0.6667f, 0.6667f, 0.1333f, 0.75f);
    } else if (game_frame_ % 2 != 0) {
      gl.color(1, 1, 0.2f, 1);
    } else {
      gl.color(0, 0, 0, 0.5f);
    }
    gl.push();
    gl.translate(120, 20);
    if (38 < static_cast<int>(ui_.arrow542.pieces.size())) draw_piece(gl, ui_.arrow542.pieces[38]);
    gl.translate(400, 0);
    if (38 < static_cast<int>(ui_.arrow542.pieces.size())) draw_piece(gl, ui_.arrow542.pieces[38]);
    gl.pop();
  }
}

void Machine::draw_layer(Gl2D& gl, const LoadedBga& bga, int layer, int t) {
  if (!bga.player) return;
  bga.player->draw_layer(gl.list(), layer, static_cast<float>(t < 0 ? 0 : t), bga_brightness_, 0.0f, 0.0f, bga_alpha_,
                         list_matrix(gl));
}

int Machine::list_wrap(int i) const {
  // Brought into the list however far it is (the offset may come from a longer list).
  const int n = list_count_;
  if (n <= 0) return 0;
  while (i >= n) i -= n;
  while (i < 0) i += n;
  return i % n;
}

int Machine::list_index(int i) const { return list_song(i).id; }

const StageSong& Machine::list_song(int i) const {
  static const StageSong kNone{};
  const int k = list_wrap(i);
  return k >= 0 && k < static_cast<int>(sizeof(list_songs_) / sizeof(list_songs_[0])) ? list_songs_[k] : kNone;
}


void Machine::build_list() {
  // The entries of the list still playable this credit, in stage.cfg's order.
  const int first = stage_cfg_.first[list_ % kLists], count = stage_cfg_.count[list_ % kLists];
  int n = 0;
  for (int i = 0; i < count; ++i) {
    const auto k = static_cast<std::size_t>(first + i);
    if (k >= stage_cfg_.songs.size() || available_[k] == 0) continue;
    if (n < static_cast<int>(sizeof(list_songs_) / sizeof(list_songs_[0]))) list_songs_[n] = stage_cfg_.songs[k];
    ++n;
  }
  list_count_ = n;
}

void Machine::show_picture(const std::string& name) {
  // SE: TITLE\<name>.PNZ, a 640x480 PNG, written straight to the Voodoo's frame buffer
  // in RGB565, so the low bits of each color are lost.
  title_ready_ = false;
  const std::optional<Pixels> image = host_.pixels("png/title/" + name);
  if (!image || image->channels < 3 || image->width < 640 || image->height < 480) return;
  Pixels screen{640, 480, 3, std::vector<std::uint8_t>(640 * 480 * 3, 0)};
  for (int y = 0; y < 480; ++y) {
    for (int x = 0; x < 640; ++x) {
      const std::uint8_t* in = &image->data[(static_cast<std::size_t>(y) * static_cast<std::size_t>(image->width) + static_cast<std::size_t>(x)) *
                                            static_cast<std::size_t>(image->channels)];
      std::uint8_t* out = &screen.data[(static_cast<std::size_t>(y) * 640 + static_cast<std::size_t>(x)) * 3];
      out[0] = static_cast<std::uint8_t>(in[0] & 0xf8);
      out[1] = static_cast<std::uint8_t>(in[1] & 0xfc);
      out[2] = static_cast<std::uint8_t>(in[2] & 0xf8);
    }
  }
  title_texture_ = host_.upload(title_texture_.id, screen);
  title_ready_ = true;
}

void Machine::song_load_play(Gl2D& gl) {
  // Loads the chart and the BGA, then waits for 1,200 ticks since the
  // choice (5 s); the screen keeps the title.
  if (title_ready_) {
    const Color keep = gl.color();
    gl.color(1, 1, 1, 1);
    gl.quad(title_texture_.id, {0, 480, 0, 0}, {640, 480, 1, 0}, {640, 0, 1, 1}, {0, 0, 0, 1});
    gl.color(keep);
  }
  if (since_reset_ < 0x4b0) return;
  if (!game_start()) {
    // "%-12s - file not found": state 0, the players and the stage left as they are.
    state_ = 0;
  }
}

void Machine::demo_start(int turn) {
  // The PREX turns its demo through kinds, each after the one before: EASY's chart, HARD's,
  // DOUBLE's ("-demo2") and then CRAZY's for good. The song is entry turn % N of stage.cfg
  // from its first song (EXTRA's), N being another MODE's count than the kind's own: HARD's
  // for the first, DOUBLE's for the second, CRAZY's for the other two. A song without that
  // chart fails to load, and the machine goes back to the attract loop.
  int list = kListEasy;
  const char* suffix = "_e2";
  bool doubles = false;
  switch (demo_kind_) {
    case 0: demo_kind_ = 1; list = kListHard; break;
    case 1: demo_kind_ = 2; list = kListDouble; suffix = "_h2"; break;
    case 2: demo_kind_ = 5; list = kListCrazy; suffix = "_db"; doubles = true; break;
    case 5: demo_kind_ = 5; list = kListCrazy; suffix = "_h4"; break;
    default: demo_kind_ = 0; list = kListEasy; break;
  }
  const int count = stage_cfg_.count[list];
  const int index = count > 0 ? turn % count : -1;
  const int song = index >= 0 && index < static_cast<int>(stage_cfg_.songs.size()) ? stage_cfg_.songs[static_cast<std::size_t>(index)].id : 0;
  chart_ = three_digits(song) + suffix;
  chart_flag_ = doubles ? "-demo2" : "-demo";
  song_id_ = song;
  // "-demo": both players' halves; "-demo2": DOUBLE on P1's side.
  players_ = doubles ? 0x100021u : 0x100013u;
  title_ready_ = false;
  stage_ = 0;
  if (!game_start()) {
    players_ = 0;
    state_ = 0;
  }
}

}  // namespace piu
