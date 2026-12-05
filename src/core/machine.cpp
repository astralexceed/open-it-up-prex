// The machine: power on, the main loop, coins and credits, the attract screens and the HUD.

#include "core/machine.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "core/gl2d.h"

namespace piu {
namespace {

constexpr int kStateChoice = 0;
constexpr int kStateSongLoad = 1;
constexpr int kStateSelectEnter = 10;
constexpr int kStateSelect = 0xb;
constexpr int kStateLogoLoad = 0xd;
constexpr int kStateLogo = 0xe;
constexpr int kStateIntroStart = 0x10;
constexpr int kStateIntro = 0x11;
constexpr int kStateTitleLoad = 0x13;
constexpr int kStateTitle = 0x14;
constexpr int kStateHelpLoad = 0x16;
constexpr int kStateHelp = 0x17;
constexpr int kStateServiceEnter = 0x1c;
constexpr int kStateService = 0x1d;

constexpr int kIntroTrack = 1;
constexpr int kHelpTrack = 3;

// Sound calls: effect and channel.
constexpr int kSoundStart = 3, kChannelStart = 2;
constexpr int kSoundCredit = 0x15, kChannelCoin = 0;
constexpr int kSoundCoin = 0;

// arrow541.sp2 pieces used by the HUD and the title.
constexpr int kPieceInsert = 0x24;
constexpr int kPiecePress = 0x25;
constexpr int kPieceWait = 0x26;
constexpr int kPieceCredit = 0x27;
constexpr int kPieceLeft = 0x29;
constexpr int kPieceRight = 0x2a;
constexpr int kPieceSlash = 0x2b;
constexpr int kPieceLight = 0x30;
// arrow542.sp2 pieces drawn at a translation.
constexpr int kPieceEvent = 39;
constexpr int kPieceFreePlay = 40;

}  // namespace

Machine::Machine(Host& host) : host_(host) {}

bool Machine::power_on() {
  eeprom_load();
  return start();
}

bool Machine::power_on(const MachineConfig& config) {
  config_ = config;
  return start();
}

bool Machine::start() {
  white_ = host_.upload(0, Pixels{1, 1, 4, {255, 255, 255, 255}});
  if (!ui_.load(host_)) {
    error_ = "missing-ui";
    return false;
  }
  if (!load_bga(bga83_, "83")) {
    error_ = "missing-83";
    return false;
  }
  load_bga(bga00_, "00");
  // srand(time(0)), then stage.cfg is read.
  random_.seed(static_cast<std::uint32_t>(std::time(nullptr)));
  if (const std::optional<std::string> cfg = host_.read_text("stage.cfg")) stage_cfg_ = parse_stage_cfg(*cfg);
  available_.assign(stage_cfg_.songs.size(), 1);
  state_ = kStateChoice;
  return true;
}

Matrix list_matrix(const Gl2D& gl) {
  // The BGAs are drawn with the screen's own glTranslatef and glRotatef.
  const std::array<float, 6> m = gl.list_matrix();
  return {m[0], m[1], m[2], m[3], m[4], m[5]};
}

bool Machine::load_bga(LoadedBga& into, const std::string& res) {
  into = LoadedBga{};
  // The screen's BGA: the 3D scene of the one before is freed first. BGA\NNN.DAT is a 3D
  // scene when it is one of F2's containers (holding main.vsl), else a 2D BGA.
  if (&into == &screen_) {
    std::vector<TextureId> ids = scene_.release_textures();
    scene_ = F2Scene{};
    scene_.reuse_textures(std::move(ids));
  }
  const std::optional<std::string> json = host_.read_text("bga/" + res);
  if (!json) {
    if (&into != &screen_) return false;
    return scene_.load(
        res, [this](const std::string& path) { return host_.read_text(path); },
        [this](const std::string& path) { return host_.pixels(path); },
        [this](TextureId id, const Pixels& image) { return host_.upload(id, image); });
  }
  std::optional<Bga> bga = parse_bga(*json);
  if (!bga) return false;
  // Its sprites and pictures are in its own DAT, extracted under the DAT's name.
  bga->container = asset_key(res);
  into.bga = std::make_unique<Bga>(std::move(*bga));
  request_bga_assets(*into.bga, into.assets);
  // The platform answers at once; a sprite may ask for more textures.
  while (const std::optional<std::string> request = into.assets.next_request()) {
    const std::string key = request->substr(4);
    if (request->compare(0, 4, "tex:") == 0) {
      const Texture texture = host_.texture("png/" + key);
      if (texture.valid()) {
        into.assets.set_texture(key, texture);
      } else {
        into.assets.mark_texture_missing(key);
      }
    } else if (const std::optional<std::string> text = host_.read_text("spr/" + key)) {
      into.assets.set_sprite(key, *text);
    } else {
      into.assets.mark_sprite_missing(key);
    }
  }
  std::vector<std::string> missing;
  into.player = std::make_unique<BgaPlayer>(*into.bga, into.assets, missing);
  return true;
}

void Machine::draw_bga(Gl2D& gl, const LoadedBga& bga, int t) {
  // The song's 3D scene: its frame is the time / 4 (60 a second).
  if (&bga == &screen_ && scene_.loaded()) {
    scene_.draw(gl.list(), t < 0 ? 0 : t);
    return;
  }
  if (!bga.player) return;
  // t below zero counts as zero.
  if (const std::optional<Color> last =
          bga.player->draw(gl.list(), static_cast<float>(t < 0 ? 0 : t), bga_brightness_, bga_alpha_, list_matrix(gl))) {
    gl.color(*last);
  }
}

int Machine::coins_or_free() const {
  if (config_.coins_per_credit == 0 || config_.game_mode == 1) return 99;
  return coins_;
}

int Machine::credits() const {
  if (config_.coins_per_credit == 0 || config_.game_mode == 1) return 99;
  return coins_ / config_.coins_per_credit;
}

void Machine::spend_credit() {
  if (credits() == 0 || config_.game_mode == 1) return;
  coins_ -= config_.coins_per_credit;
}

void Machine::coin() {
  // The coin slots are read only with a price (COIN1 SETTING not FREE PLAY).
  if (config_.coins_per_credit == 0) return;
  coin_slot(1);
}

void Machine::coin_slot(int slot) {
  // The PREX's coins. Nothing in EVENT; in FREE PLAY only the credit sound. COIN1 and
  // SERVICE add a coin, COIN2 a COIN2 SETTING's worth of credits; each is counted for the
  // bookkeeping. At most 9 credits. A coin that completes a credit sounds 0x15, any other 0,
  // both on channel 0.
  if (config_.game_mode == 1) return;
  const int price = config_.coins_per_credit;
  if (price == 0) {
    host_.play_sound(kSoundCredit, kChannelCoin, false);
    return;
  }
  if (slot == 1) {
    ++coin1_count_;
    ++coins_;
  } else if (slot == 2) {
    ++coin2_count_;
    coins_ += price * config_.coin2;
  } else if (slot == 3) {
    ++service_count_;
    ++coins_;
  }
  if (coins_ / price >= 9) coins_ = price * 9;
  host_.play_sound(coins_ % price == 0 ? kSoundCredit : kSoundCoin, kChannelCoin, false);
}

void Machine::frame(DrawList& out) {
  out.clear();
  ticks_ += 4;
  since_reset_ += 4;
  // The second retrace of an intro frame belongs to the same pass of the main loop: no
  // new reading of the inputs.
  if (state_ == kStateIntro && intro_second_vsync_) {
    Gl2D gl(out);
    gl.color(gl_color_);
    intro_play(gl);
    gl_color_ = gl.color();
    return;
  }
  // What was pressed since the last pass.
  pressed_ = held_ & ~previous_;
  previous_ = held_;

  // The SERVICE button outside the service menu is a coin of its own, counted apart.
  if (state_ != kStateService && (pressed_ & input::kService) != 0) coin_slot(3);
  // CLEAR empties the coins anywhere. In the service menu it also turns on or off the
  // counter of frames per second, which is not reproduced.
  if ((pressed_ & input::kClear) != 0) coins_ = 0;

  Gl2D gl(out);
  gl.color(gl_color_);
  switch (state_) {
    case kStateLogoLoad: logo_load(); break;
    case kStateLogo: logo_play(gl); break;
    case kStateIntroStart: intro_start(); break;
    case kStateIntro: intro_play(gl); break;
    case kStateTitleLoad: title_load(); break;
    case kStateTitle: title_play(gl); break;
    case kStateHelpLoad: help_load(); break;
    case kStateHelp: help_play(gl); break;
    case kStateSelectEnter: select_enter(); break;
    case kStateServiceEnter: service_enter(); break;
    case kStateService: service_play(gl); break;
    case kStateSelect: select_play(gl); break;
    case kStateSongLoad: song_load_play(gl); break;
    case 2: game_play(gl); break;
    case 4:
    case 5: results_play(gl); break;
    default: attract_choice(); break;
  }
  gl_color_ = gl.color();
}

void Machine::attract_choice() {
  // The main loop's default case, during a game.
  if (coins_or_free() != 0) {
    state_ = kStateTitleLoad;
    return;
  }
  // The PREX's loop has six turns: the logo, the title, the help, the logo, the title and
  // the demo. The intro (01.dat) is still in the program, but nothing goes to it.
  const int turn = attract_turn_ % 6;
  ++attract_turn_;
  if (turn == 0 || turn == 3) {
    state_ = kStateLogoLoad;
  } else if (turn == 1 || turn == 4) {
    state_ = kStateTitleLoad;
  } else if (turn == 2) {
    state_ = kStateHelpLoad;
  } else {
    // The demo, with the turn before it grows.
    demo_start(demo_turn_++);
  }
}

void Machine::logo_load() {
  host_.stop_track();
  frame_count_ = 0;
  load_bga(screen_, "81");
  state_ = kStateLogo;
}

void Machine::logo_play(Gl2D& gl) {
  if ((pressed_ & input::kTest) != 0) {
    state_ = kStateServiceEnter;
    return;
  }
  if (frame_count_ < 500 && coins_or_free() == 0) {
    const int t = frame_count_++;
    draw_bga(gl, screen_, t);
    return;
  }
  state_ = kStateChoice;
}

void Machine::intro_start() {
  // The intro is a BGA, 01.dat, with AUDIO\001.AUD only with DEMO SOUND (as the SE).
  host_.stop_track();
  // With credits, straight to the title.
  if (coins_or_free() != 0) {
    state_ = kStateTitleLoad;
    return;
  }
  load_bga(screen_, "01");
  if (config_.demo_sound != 0) host_.play_track(kIntroTrack);
  step_ = 0;
  state_ = kStateIntro;
}

void Machine::intro_play(Gl2D& gl) {
  // 945 frames of 01.dat (t = frame, as The Collection; the SE: 900), until a credit; then
  // the title.
  if ((pressed_ & input::kTest) != 0) {
    state_ = kStateServiceEnter;
    host_.stop_track();
    return;
  }
  if (coins_or_free() == 0 && step_ < 0x3b1) {
    draw_bga(gl, screen_, step_);
    ++step_;
    return;
  }
  host_.stop_track();
  title_load();
}

void Machine::title_load() {
  host_.stop_track();
  step_ = 0;
  frame_count_ = 0;
  players_ = 0;
  stage_ = 0;
  mods_[0] = mods_[1] = 0;
  load_bga(screen_, "82");
  state_ = kStateTitle;
}

void Machine::title_play(Gl2D& gl) {
  if ((pressed_ & input::kTest) != 0) {
    // The cabinet's lamps are turned off first.
    state_ = kStateServiceEnter;
    return;
  }
  if ((players_ & 3) != 0) ++step_;
  if (step_ > 0x3c || (players_ & 3) == 3) {
    if (config_.show_help == 0 || config_.game_mode != 0) {
      select_enter();
    } else {
      help_load();
    }
  }
  // Drives the cabinet's lamps every 20 frames; there are none here.
  // Only 82.dat, at t = frame % 240 (Perfect Collection: 180); no wave and no second layer.
  const int t = frame_count_ % 0xf0;
  ++frame_count_;
  draw_bga(gl, screen_, t);
  draw_hud(gl);
  gl.color(0, 0, 0, 1);
  // "%d" with the program's number, 101.
  ui_.text(gl, 0x259, 0x1ca, "101");
  gl.color(1, 1, 1, 1);
  ui_.text(gl, 0x258, 0x1cb, "101");

  if (frame_count_ > 0x707 && coins_or_free() == 0 && (players_ & 3) == 0) {
    state_ = kStateChoice;
  }
  if (credits() != 0) {
    // A player who joins restarts the attract loop's turns.
    if ((players_ & 1) == 0 && (pressed_ & input::kCenter) != 0) {
      attract_turn_ = 0;
      spend_credit();
      players_ |= 1;
    } else {
      if ((players_ & 2) != 0) return;
      if ((pressed_ & (input::kCenter << input::kPlayer2Shift)) == 0) return;
      attract_turn_ = 0;
      spend_credit();
      players_ |= 2;
    }
    host_.play_sound(kSoundStart, kChannelStart, false);
  }
}

void Machine::help_load() {
  // From the title, or on its own in the attract loop: the music only with a player in or
  // with DEMO SOUND.
  host_.stop_track();
  load_bga(screen_, "03");
  if ((players_ & 3) != 0 || config_.demo_sound != 0) host_.play_track(kHelpTrack);
  state_ = kStateHelp;
  frame_count_ = 0;
}

void Machine::help_exit() {
  // With a player in, or with DEMO SOUND (original bug: then the attract loop's help goes
  // on to the selection with nobody in), the selection; else state 0.
  host_.stop_track();
  if ((players_ & 3) != 0 || config_.demo_sound != 0) {
    select_enter();
  } else {
    state_ = kStateChoice;
  }
}

void Machine::help_play(Gl2D& gl) {
  if ((pressed_ & input::kTest) != 0) {
    // The help's textures are freed (the selection may be entered on the way).
    help_exit();
    state_ = kStateServiceEnter;
    return;
  }
  if (frame_count_ < 0x780) {
    const int t = frame_count_++;
    draw_bga(gl, screen_, t);
  } else {
    help_exit();
  }
  // With a player in, center ends it; with nobody (the attract loop), a credit.
  if ((players_ & 3) != 0) {
    if ((pressed_ & (input::kCenter | input::kCenter << input::kPlayer2Shift)) != 0) {
      host_.play_sound(kSoundStart, kChannelStart, false);
      help_exit();
    }
  } else if (coins_or_free() != 0) {
    help_exit();
  }
}

void Machine::select_enter() {
  // The lamps are left out. Both pads' codes of five panels are cleared (not those of
  // three). The first stage (EVENT too, one song a credit) keeps just the two players'
  // bits, clears the modifiers and the speeds and starts at the mode screen; every later
  // stage goes back to the list's loading (phase 8), BATTLE too.
  select_frame_ = 0;
  state_ = kStateSelect;
  if (stage_ == 0) {
    std::memset(code5_, 0, sizeof code5_);
    // The PREX writes its EEPROM here: the bookkeeping's counters are kept at
    // every new game. It loads the mode screen on this same frame; the background's
    // count goes on from the last game (nothing resets it).
    eeprom_save();
    players_ &= 3;
    mods_[0] = mods_[1] = 0;
    speed_now_[0] = speed_now_[1] = speed_goal_[0] = speed_goal_[1] = 1000;
    select_load();
  } else {
    select_phase_ = 8;
  }
}

void Machine::draw_wave(Gl2D& gl, bool advance) {
  // SE: 180 points, built once: x = 800 i / 128, y = sin(i) * 220 - 80.
  if (!wave_ready_) {
    for (int i = 0; i < kWavePoints; ++i) {
      wave_x_[i] = static_cast<float>((i * 800) / 128);
      wave_y_[i] = static_cast<float>(std::sin(static_cast<double>(i)) * 220.0 + -80.0);
    }
    wave_ready_ = true;
  }
  // Twice as fast while the selection is in its phase 6 (only phase 1 draws it).
  if (advance) wave_shift_ += select_phase_ == 6 ? 2 : 1;
  for (int i = 0; i < kWavePoints; ++i) {
    const int d = (static_cast<int>(wave_x_[i]) + wave_shift_) % 800 - 0x50;
    const auto x = static_cast<float>(d);
    const float dx = x + -320.0f;
    const int k = std::abs(static_cast<int>(dx));
    const auto kk = static_cast<float>(k);
    const float lift = (kk * kk + 76800.0f) * wave_y_[i] * 0.003125f;
    const float y = lift * 0.0041666669f + 320.0f;
    const float size = (kk + 320.0f) * 0.0015625f + -0.1f;
    const float far = (y + -500.0f) * (y + -500.0f) + dx * dx;
    // SE: the points within 30 px of (320, 500) are hidden, on every screen.
    if (far < 900.0f) continue;
    gl.push();
    gl.translate(x, y);
    // SE: the BGA's color of the moment, alpha (size - 0.2).
    gl.color(bga_brightness_, bga_brightness_, bga_brightness_, (size + -0.2f) * bga_alpha_);
    gl.scale(size, size);
    ui_.piece(gl, 0, 0, kPieceLight);
    gl.pop();
  }
}

void Machine::draw_number(Gl2D& gl, int value, int x0, int x1) {
  // Digits of font.tga from the right, 16x16 at u = digit/16, v = 0.375,
  // 12 pixels apart, at least one digit.
  if (!ui_.font.valid()) return;
  do {
    const int digit = value % 10;
    const float u = static_cast<float>(digit % 10) * 0.0625f;
    const float v = static_cast<float>(digit / 10) * 0.0625f + 0.375f;
    const auto fx0 = static_cast<float>(x0), fx1 = static_cast<float>(x1);
    gl.tile(ui_.font.id, ui_.font.width, ui_.font.height, {fx0, 0x29, u, v}, {fx0, 0x19, u, v + 0.0625f}, {fx1, 0x19, u + 0.0625f, v + 0.0625f},
            {fx1, 0x29, u + 0.0625f, v});
    value /= 10;
    x0 -= 0xc;
    x1 -= 0xc;
  } while (value != 0);
}

void Machine::draw_hud(Gl2D& gl) {
  const int price = config_.coins_per_credit;
  if (price == 0) {
    gl.push();
    gl.translate(320, 13);
    if (kPieceFreePlay < static_cast<int>(ui_.arrow542.pieces.size())) {
      draw_piece(gl, ui_.arrow542.pieces[kPieceFreePlay]);
    }
    gl.pop();
  } else {
    gl.color(1, 1, 1, 1);
    if (config_.game_mode == 1) {
      gl.push();
      gl.translate(320, 21);
      if (kPieceEvent < static_cast<int>(ui_.arrow542.pieces.size())) {
        draw_piece(gl, ui_.arrow542.pieces[kPieceEvent]);
      }
      gl.pop();
    } else if (coins_ % price == 0) {
      ui_.piece(gl, 0x107, 0x16, kPieceCredit);
      draw_number(gl, coins_ / price, 0x168, 0x178);
    } else {
      ui_.piece(gl, 0xef, 0x16, kPieceCredit);
      draw_number(gl, coins_ / price, 0x152, 0x162);
      ui_.piece(gl, 0x162, 0x15, kPieceLeft);
      draw_number(gl, coins_ % price, 0x166, 0x176);
      ui_.piece(gl, 0x174, 0x15, kPieceSlash);
      if (price < 10) {
        draw_number(gl, price, 0x17a, 0x18a);
        ui_.piece(gl, 0x186, 0x15, kPieceRight);
      } else {
        draw_number(gl, price, 0x184, 0x194);
        ui_.piece(gl, 400, 0x15, kPieceRight);
      }
    }
  }
  // The texts below blink with the 240 Hz clock: alpha = |(t % 200 - 100) / 100| + 0.2.
  const auto blink = static_cast<float>(std::fabs(static_cast<float>(static_cast<int>(ticks_ % 200) - 100) * 0.01f) + 0.2);
  // The song list (state 0xb) shows none of them, and its frames do not count.
  if (state_ == kStateSelect) return;
  gl.color(1, 1, 1, blink);
  draw_join_texts(gl);
  // Every other state counts the frames of the title's texts, 0 to 60.
  if (++hud_frame_ > 0x3c) hud_frame_ = 0;
}

void Machine::draw_join_texts(Gl2D& gl) {
  if (state_ == 2) {
    // The game, but not the demo.
    if ((players_ & 0x100000) != 0) return;
    if ((players_ & 1) == 0) ui_.piece(gl, 0x30, 0x16, kPieceWait);
    if ((players_ & 2) == 0) ui_.piece(gl, 0x1a8, 0x16, kPieceWait);
    return;
  }
  if (state_ != kStateTitle) return;
  if ((players_ & 0x20) != 0) {
    if ((players_ & 1) == 0) ui_.piece(gl, 0x30, 0x16, kPieceWait);
    if ((players_ & 2) == 0) ui_.piece(gl, 0x1a8, 0x16, kPieceWait);
    return;
  }
  // The Premiere plays them from the BGA of 00.dat, frame hud_frame % 30 of each block of
  // 30: PRESS START for P1 and P2, then INSERT COIN for P1 and P2.
  const int frame = hud_frame_ % 0x1e;
  const int block = credits() != 0 ? 0 : 0x3c;
  if ((players_ & 1) == 0) draw_bga(gl, bga00_, frame + block);
  if ((players_ & 2) == 0) draw_bga(gl, bga00_, frame + block + 0x1e);
}

Pixels intro_screen(const Pixels& sheet, int index) {
  constexpr int kW = 160, kH = 120, kColumns = 16;
  Pixels out;
  out.width = 640;
  out.height = 480;
  out.channels = 3;
  out.data.assign(static_cast<std::size_t>(640 * 480 * 3), 0);
  if (sheet.channels < 3 || sheet.width < kW * kColumns) return out;
  const int cx = (index % kColumns) * kW;
  const int cy = (index / kColumns) * kH;
  if (cy + kH > sheet.height) return out;
  for (int y = 0; y < kH; ++y) {
    const std::uint8_t* in = &sheet.data[(static_cast<std::size_t>(cy + y) * static_cast<std::size_t>(sheet.width) + static_cast<std::size_t>(cx)) * static_cast<std::size_t>(sheet.channels)];
    for (int x = 0; x < kW; ++x, in += sheet.channels) {
      for (int row : {0, 2}) {
        std::uint8_t* o = &out.data[(static_cast<std::size_t>(y * 4 + row) * 640 + static_cast<std::size_t>(x * 4)) * 3];
        for (int k = 0; k < 3; ++k) {
          o[k * 3 + 0] = in[0];
          o[k * 3 + 1] = in[1];
          o[k * 3 + 2] = in[2];
        }
      }
    }
  }
  return out;
}

}  // namespace piu
