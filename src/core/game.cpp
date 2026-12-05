// The SE's game (state 2), its judgment and the results (states 4 and 5): one or two
// players, DOUBLE, the mode 0x40, the modifiers and the demo. The lamps are left out.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <type_traits>

#include "core/json.h"
#include "core/machine.h"

namespace piu {
namespace {

constexpr int kStateChoice = 0;
constexpr int kStateSelectEnter = 10;
constexpr int kRows = 2048;

// Columns of a pad in the cells: 0 down-left, 1 up-left, 2 center, 3 up-right, 4 down-right;
// the game's bits for them.
constexpr std::uint32_t kColumnBits[5] = {input::kDownLeft, input::kUpLeft, input::kCenter, input::kUpRight,
                                          input::kDownRight};
// The x of each column and the .SP2 that draws it (0 arrow541 ... 4 arrow545).
constexpr int kColumnX[5] = {0, 48, 96, 144, 192};
constexpr int kColumnSprite[5] = {1, 0, 4, 2, 3};  // arrow542, 541, 545, 543, 544
// Receptors drawn in the order down-left, center, down-right, up-right, up-left.
constexpr int kReceptorOrder[5] = {0, 2, 4, 3, 1};
// arrow0.sp2: the first of each column's three held-note pieces (DL and DR 3, UL and UR 0, C 6).
constexpr int kHoldStrip[5] = {3, 0, 6, 0, 3};
constexpr float kReceptorScale[8] = {1.0f, 0.97f, 0.94f, 0.91f, 0.88f, 0.85f, 0.72f, 0.69f};
constexpr float kJudgeScale[15] = {1.52f, 1.43f, 1.35f, 1.28f, 1.21f, 1.15f, 1.1f, 1.06f,
                                   1.03f, 1.01f, 0.99f, 0.98f, 0.97f, 0.98f, 0.99f};
constexpr int kJudgeX[3] = {160, 480, 320};
// arrow542.sp2 pieces.
constexpr int kPieceJudge[5] = {24, 25, 26, 27, 28};  // '5' to '9'
constexpr int kPieceLifeFrame = 36, kPieceLifeWarning = 41, kPieceLifeBar = 37;
constexpr int kPieceGrade[6] = {30, 31, 32, 33, 34, 35};

const Sp2& column_sprite(const Ui& ui, int column) {
  switch (kColumnSprite[column % 5]) {
    case 0: return ui.arrow541;
    case 1: return ui.arrow542;
    case 2: return ui.arrow543;
    case 3: return ui.arrow544;
    default: return ui.arrow545;
  }
}

void draw_sp2(Gl2D& gl, const Sp2& sp2, int index) {
  if (index >= 0 && index < static_cast<int>(sp2.pieces.size())) draw_piece(gl, sp2.pieces[static_cast<std::size_t>(index)]);
}

// A digit of 8 or 10 cells a row in a texture, bottom left at (x, y).
void draw_digit(Gl2D& gl, const Texture& texture, float x, float y, int digit, int per_row, float cell_u, float cell_v,
                float v_base, float w, float h) {
  const float u0 = static_cast<float>(digit % per_row) * cell_u;
  const float v0 = static_cast<float>(digit / per_row) * cell_v + v_base;
  const float u1 = u0 + cell_u, v1 = v0 + cell_v;
  gl.tile(texture.id, texture.width, texture.height, {x, y + h, u0, v0}, {x, y, u0, v1}, {x + w, y, u1, v1},
          {x + w, y + h, u1, v0});
}

}  // namespace

std::optional<Chart3> parse_chart3(const std::string& json) {
  const std::optional<Json> root = Json::parse(json);
  if (!root) return std::nullopt;
  Chart3 c;
  const auto list = [&](const char* key, auto* out, int n) {
    if (const Json* a = root->find(key)) {
      for (int i = 0; i < n && i < static_cast<int>(a->items().size()); ++i) {
        out[i] = static_cast<std::remove_reference_t<decltype(out[0])>>(a->items()[static_cast<std::size_t>(i)].number());
      }
    }
  };
  // "pump 5.0" fills the 10 sections; an older chart its first four (the rest stay 0).
  list("bpm", c.bpm, 10);
  list("start", c.start, 10);
  list("change", c.change, 10);
  if (const Json* v = root->find("rows_per_beat")) c.rows_per_beat = static_cast<int>(v->number(2));
  if (const Json* v = root->find("cd_track")) c.cd_track = static_cast<int>(v->number());
  if (c.rows_per_beat <= 0) return std::nullopt;
  c.cells.assign(kRows, std::string(14, '0'));
  c.holds.assign(kRows, std::array<std::uint8_t, 10>{});
  const Json* format = root->find("format");
  if (format != nullptr && static_cast<int>(format->number()) == 5) {
    // "pump 5.0": per row a bit per column (0x200 column 0 ... 1 column 9) for taps (a),
    // starts of held notes (b) and their ends (c). The game's loader, column by column: a tap
    // is '9'; while a held note runs the row is its body (3) and the cell '0'; a start is 1
    // and '0'; an end is 2 (its cell stays as the body left it). The end of the chart is its
    // number of rows.
    const Json* rows = root->find("rows");
    c.end_row = rows != nullptr ? static_cast<int>(rows->number()) : 0;
    std::array<bool, 10> running{};
    std::vector<std::array<unsigned, 3>> bits(static_cast<std::size_t>(std::max(c.end_row, 0)));
    if (const Json* steps = root->find("steps")) {
      for (const Json& step : steps->items()) {
        const Json* row = step.find("row");
        if (row == nullptr) continue;
        const int r = static_cast<int>(row->number());
        if (r < 0 || r >= static_cast<int>(bits.size())) continue;
        const auto field = [&](const char* key) {
          const Json* v = step.find(key);
          return v != nullptr ? static_cast<unsigned>(v->number()) : 0u;
        };
        bits[static_cast<std::size_t>(r)] = {field("a"), field("b"), field("c")};
      }
    }
    for (int r = 0; r < static_cast<int>(bits.size()) && r < kRows; ++r) {
      std::string& line = c.cells[static_cast<std::size_t>(r)];
      auto& hold = c.holds[static_cast<std::size_t>(r)];
      const auto& b = bits[static_cast<std::size_t>(r)];
      for (int col = 0; col < 10; ++col) {
        const unsigned bit = 1u << (9 - col);
        const auto k = static_cast<std::size_t>(col);
        if ((b[0] & bit) != 0) line[k] = '9';
        if (running[k]) {
          hold[k] = 3;
          line[k] = '0';
        } else {
          hold[k] = 0;
        }
        if ((b[1] & bit) != 0) {
          hold[k] = 1;
          running[k] = true;
          line[k] = '0';
        }
        if ((b[2] & bit) != 0) {
          hold[k] = 2;
          running[k] = false;
        }
      }
    }
  } else if (const Json* steps = root->find("steps")) {
    for (const Json& step : steps->items()) {
      const Json* row = step.find("row");
      const Json* cells = step.find("cells");
      if (row == nullptr || cells == nullptr) continue;
      const int r = static_cast<int>(row->number());
      if (r < 0 || r >= kRows) continue;
      const std::string& line = cells->string();
      for (std::size_t k = 0; k < line.size() && k < 13; ++k) {
        if (line[k] == '1') {
          // The arrows (0 to 9) wait as '9'; the lamps stay '1'.
          c.cells[static_cast<std::size_t>(r)][k] = k < 10 ? '9' : '1';
          c.end_row = r + 4;
        }
      }
    }
  }
  // Both formats: a change that does not come after the one before is never reached.
  for (int i = 1; i < 10; ++i) {
    if (c.change[i] <= c.change[i - 1]) c.change[i] = 9999999;
  }
  return c;
}

bool Machine::game_start() {
  // The song start, after the "run" arguments.
  const std::optional<std::string> json = host_.read_text("charts/" + chart_);
  std::optional<Chart3> chart = json ? parse_chart3(*json) : std::nullopt;
  if (!chart) return false;
  chart3_ = std::move(*chart);
  // The song's BGA, BGA\<song>.DAT: F2's 3D scene for the songs taken from EXTRA, a 2D BGA
  // for the rest. Nothing is drawn when it is missing (the Premiere borrowed 116's).
  char bga[16];
  std::snprintf(bga, sizeof bga, "%03d", song_id_);
  load_bga(screen_, bga);
  bga_color(1, 1);
  game_phase_ = 0;
  game_frame_ = 0;
  game_begun_ = false;
  song_time_ = song_time_max_ = 0;
  segment_ = 0;
  row_ = last_row_ = 0;
  scored_ = 0;
  last_scored_[0] = last_scored_[1] = 0;
  // The song start sets both counters to 0: every receptor and flash plays once as the
  // song starts.
  for (int& c : press_count_) c = 0;
  for (int& c : hit_count_) c = 0;
  item_[0] = item_[1] = 0;
  item_shown_[0] = item_shown_[1] = true;
  auto_held_ = 0;
  // The Premiere's gradual speed is not set back here: only at power on, at the end of the
  // game and at the first stage's selection. A song after one with
  // the speed at random starts from where that one left it.
  apply_modifiers();
  // Both players cleared (in the mode 0x40, only at its first stage); 500 of
  // life to each one.
  if ((players_ & 0x40) == 0 || stage_ == 0) p_[0] = p_[1] = Player3{};
  if ((players_ & 0x820) == 0) {
    if ((players_ & 1) != 0) p_[0].life = 500;
    if ((players_ & 2) != 0) p_[1].life = 500;
  } else {
    p_[0].life = 500;
  }
  // LEVEL: the gain of life, its bounds and the loss of a MISS.
  if (config_.level == 0) {
    gain_max_ = 1000, gain_min_ = 200, p_[0].gain = p_[1].gain = 500;
  } else if (config_.level == 2) {
    gain_max_ = 800, gain_min_ = 0, p_[0].gain = p_[1].gain = 100;
  } else {
    gain_max_ = 900, gain_min_ = 100, p_[0].gain = p_[1].gain = 300;
  }
  gain_loss_ = -700;
  // The windows, in 1/60 of a beat, from the first bpm (truncated). The Premiere, as Perfect
  // Collection:
  // b/30 + 2, b/15 + 2.5 and b/10 + 3 (The Collection and the SE: b/30, b/15 + 2 and
  // b/10 + 3). It also works out (32 b / 120 + 7) / 2, which nothing reads. Divided by 120
  // on the FPU, as the binary does.
  const double b = chart3_.bpm[0];
  window_perfect_ = static_cast<int>((b * 8.0 / 120.0 + 4.0) * 0.5);
  window_great_ = static_cast<int>((b * 16.0 / 120.0 + 5.0) * 0.5);
  window_good_ = static_cast<int>((b * 24.0 / 120.0 + 6.0) * 0.5);
  // SE: the rows with arrows ('9') of P1 (0-4), P2 (5-9) and all ten, after the
  // modifiers: EVENT's ratio counts on them.
  arrow_rows_[0] = arrow_rows_[1] = arrow_rows_[2] = 0;
  for (const std::string& line : chart3_.cells) {
    const auto any = [&](std::size_t from, std::size_t count) { return line.find('9', from) < from + count && line.size() >= from + count; };
    if (any(0, 5)) ++arrow_rows_[0];
    if (any(5, 5)) ++arrow_rows_[1];
    if (any(0, 10)) ++arrow_rows_[2];
  }
  clock_ = 0;
  state_ = 2;
  return true;
}

char Machine::row_state(int row, int first, int count) const {
  char worst = '0';
  if (row < 0 || row >= kRows) return worst;
  const std::string& line = chart3_.cells[static_cast<std::size_t>(row)];
  for (int k = first; k < first + count; ++k) {
    if (line[static_cast<std::size_t>(k)] > worst) worst = line[static_cast<std::size_t>(k)];
  }
  return worst;
}

void Machine::judge(std::uint32_t pressed) {
  const Chart3& c = chart3_;
  const bool demo = (players_ & 0x100000) != 0;
  const bool both_halves = (players_ & 0x20) != 0;  // DOUBLE: P1 scores all ten columns.
  // The bpm section: the first whose change has not come yet, else the 10th. Nothing
  // changes while change[0] is 0.
  if (c.change[0] != 0) {
    const auto t100 = static_cast<int>(static_cast<unsigned>(clock_ * 100) / 240u);
    segment_ = 9;
    for (int k = 0; k < 9; ++k) {
      if (t100 < c.change[k]) {
        segment_ = k;
        break;
      }
    }
  }
  // SE: the position comes from the song's time as the last frame set it, the same for
  // both ticks of a frame; only the bpm segment follows the clock.
  // In the x87's extended precision (double here): time x bpm / 240 (The
  // Collection multiplies by 1/240).
  int p = static_cast<int>(static_cast<double>(song_time_ - c.start[segment_] * 240 / 100) * c.bpm[segment_] / 240.0);
  if (!demo) p -= 13;
  int row = p * c.rows_per_beat / 60 + 1;
  if (row < 0 || row > 0x7ff) row = 0;
  if (row < last_row_) row = last_row_;
  row_ = row;
  int target[2] = {row, row};
  if (c.rows_per_beat > 2) {
    if (!both_halves) {
      if (row_state(row, 0, 5) < '9') target[0] = row + 1;
      if (row_state(row, 5, 5) < '9') target[1] = row + 1;
      for (int k = 0; k < 2; ++k) {
        if (target[k] < last_scored_[k]) target[k] = last_scored_[k];
      }
    } else if (row_state(row, 0, 10) < '9') {
      target[0] = row + 1;
    }
  }
  char verdict[2];
  for (int k = 0; k < 2; ++k) {
    p_[k].target = target[k];
    const int d = std::abs(target[k] * 60 / c.rows_per_beat - beat60_);
    verdict[k] = d <= window_perfect_ ? '5' : d <= window_great_ ? '6' : d <= window_good_ ? '7' : '8';
  }
  // AUTO PLAY (port): the arrows and the starts of held notes of each joined pad, once the
  // song reaches their row; a held note is held from its start until the drawing sees its end
  // reach the receptors (draw_player).
  std::uint32_t lit = pressed;
  if (auto_play_ && !demo) {
    pressed = 0;
    for (int pad = 0; pad < 2; ++pad) {
      const int k = both_halves ? 0 : pad;
      const bool plays = both_halves ? (players_ & 3) != 0 : (players_ & (1u << pad)) != 0;
      const int row_of = target[k];
      if (!plays || row_of >= kRows || last_scored_[k] >= row_of) continue;
      if (beat60_ < row_of * 60 / c.rows_per_beat) continue;
      const std::string& line = chart3_.cells[static_cast<std::size_t>(row_of)];
      const auto& hold = chart3_.holds[static_cast<std::size_t>(row_of)];
      for (int col = 0; col < 5; ++col) {
        const auto cc = static_cast<std::size_t>(pad * 5 + col);
        const std::uint32_t bit = kColumnBits[col] << (pad * input::kPlayer2Shift);
        if (line[cc] == '9' || hold[cc] == 1) pressed |= bit;
        if (hold[cc] == 1) auto_held_ |= bit;
      }
    }
    // A held note's body or end on the target row is held, even when the end of the one
    // before in the same column has just let go of the panel.
    for (int pad = 0; pad < 2; ++pad) {
      const int k = both_halves ? 0 : pad;
      const bool plays = both_halves ? (players_ & 3) != 0 : (players_ & (1u << pad)) != 0;
      const int row_of = target[k];
      if (!plays || row_of >= kRows) continue;
      const auto& hold = chart3_.holds[static_cast<std::size_t>(row_of)];
      for (int col = 0; col < 5; ++col) {
        if (hold[static_cast<std::size_t>(pad * 5 + col)] > 1) auto_held_ |= kColumnBits[col] << (pad * input::kPlayer2Shift);
      }
    }
    lit |= pressed;
  }
  const std::uint32_t held = held_ | (auto_play_ && !demo ? auto_held_ : 0u);
  // The steps of a pad on a row (P1's on columns 0-4; P2's on 5-9, judged with P1's row and
  // verdict in DOUBLE): a pressed tap still '9' takes the verdict; a pressed start of a held
  // note takes it too, whatever its cell; then the body and the end of a held note are '5'
  // while their panel is held and '9' when not, every pass while the row is the target.
  const auto step = [&](int pad, int row_of, char v) {
    if (row_of >= kRows) return;
    std::string& line = chart3_.cells[static_cast<std::size_t>(row_of)];
    const auto& hold = chart3_.holds[static_cast<std::size_t>(row_of)];
    const int shift = pad * input::kPlayer2Shift;
    for (int col = 0; col < 5; ++col) {
      const auto cc = static_cast<std::size_t>(pad * 5 + col);
      if ((pressed & kColumnBits[col] << shift) != 0 && line[cc] == '9') line[cc] = v;
    }
    for (int col = 0; col < 5; ++col) {
      const auto cc = static_cast<std::size_t>(pad * 5 + col);
      if ((pressed & kColumnBits[col] << shift) != 0 && hold[cc] == 1) line[cc] = v;
    }
    for (int col = 0; col < 5; ++col) {
      const auto cc = static_cast<std::size_t>(pad * 5 + col);
      if (hold[cc] > 1) line[cc] = (held & kColumnBits[col] << shift) != 0 ? '5' : '9';
    }
  };
  const auto random_verdict = [&]() {
    const int r = random_.next() % 10;
    return r < 7 ? '5' : r < 9 ? '6' : '7';
  };
  if (!demo) {
    for (int k = 0; k < 2; ++k) {
      for (int col = 0; col < 5; ++col) {
        if ((lit & kColumnBits[col] << (k * input::kPlayer2Shift)) != 0) press_count_[k * 5 + col] = 0;
      }
    }
    // P1's pad steps in DOUBLE or when P1 plays.
    if (last_scored_[0] < target[0] && (both_halves || (players_ & 1) != 0)) step(0, target[0], verdict[0]);
  }
  if (both_halves) {
    if (!demo && last_scored_[0] < target[0]) step(1, target[0], verdict[0]);
    if (last_scored_[0] < target[0]) {
      const char s = row_state(target[0], 0, 10);
      if (s > '4' && s < '9') {
        score(0, s);
        scored_ |= 1;
        last_scored_[0] = target[0];
      }
    }
    if (row != last_row_ && row >= 1) {
      if ((scored_ & 1) == 0) {
        const char s = row_state(row - 1, 0, 10);
        if (!demo && s != '0') score(0, '9');
        if (demo && s == '9') score(0, random_verdict());
      }
      if (last_scored_[0] < row) scored_ &= ~1;
      last_row_ = row;
      if (p_[0].effect_timer > 0) --p_[0].effect_timer;
      if (p_[1].effect_timer > 0) --p_[1].effect_timer;
    }
  } else {
    // P2's pad steps only when P2 plays.
    if (!demo && last_scored_[1] < target[1] && (players_ & 2) != 0) step(1, target[1], verdict[1]);
    for (int k = 0; k < 2; ++k) {
      if (last_scored_[k] >= target[k]) continue;
      const char s = row_state(target[k], k * 5, 5);
      if (s > '4' && s < '9') {
        score(k, s);
        scored_ |= 1 << k;
        last_scored_[k] = target[k];
      }
    }
    if (row != last_row_ && row >= 1) {
      for (int k = 0; k < 2; ++k) {
        if ((scored_ & (1 << k)) != 0) continue;
        const char s = row_state(row - 1, k * 5, 5);
        if (!demo && s != '0') score(k, '9');
        if (demo && s == '9') score(k, random_verdict());
      }
      for (int k = 0; k < 2; ++k) {
        if (last_scored_[k] < row) scored_ &= ~(1 << k);
      }
      last_row_ = row;
      if (p_[0].effect_timer > 0) --p_[0].effect_timer;
      if (p_[1].effect_timer > 0) --p_[1].effect_timer;
    }
  }
  // The items end with their rows, in the mode 0x40 only: RANDOM speed is never
  // cleared, it keeps its last speed until it draws a new one.
  if ((players_ & 0x40) != 0) {
    if (p_[0].effect_timer == 0) item_[0] = 0;
    if (p_[1].effect_timer == 0) item_[1] = 0;
  }
}

void Machine::score(int player, char judgment) {
  Player3& p = p_[player];
  const bool couple = (players_ & 0x40) != 0;
  const int fpb = chart3_.rows_per_beat;
  if ((mods_[player] & 0x200) != 0 && p.effect_timer == 0) {
    // RANDOM speed: 2 or 4 (or the same) for 4 to 7 beats... times 4 rows a beat.
    // A third draw (r % 3 == 2) keeps the speed it had. In DOUBLE P1's draw is both
    // halves'.
    const bool both = player == 0 && (players_ & 0x20) != 0;
    const int r = random_.next();
    if (r % 3 == 0) {
      item_[player] = 2;
      if (both) item_[1] = 2;
    } else if (r % 3 == 1) {
      item_[player] = 4;
      if (both) item_[1] = 4;
    }
    p.effect_timer = fpb * 4 * (random_.next() % 4 + 4);
    if (both) p_[1].effect_timer = p.effect_timer;
  }
  if (couple && judgment > '6') {
    // The items of the mode 0x40, by the combo the GOOD, BAD or MISS breaks; they act on
    // the other player (its arrows read the other's speed).
    const int combo = p.combo;
    bool item = true;
    if (combo >= 0x3c) {
      p.effect_timer = fpb << 5, item_[player] |= 0x102, item_shown_[player] = false;
    } else if (combo >= 0x2d) {
      p.effect_timer = fpb << 5, item_[player] |= 0x100, item_shown_[player] = false;
    } else if (combo >= 0x23) {
      shuffle_rows(player == 0 ? 5 : 0, row_ + fpb * 10, fpb * 48);
      item_shown_[player] = false;
    } else if (combo >= 0x19) {
      p.effect_timer = fpb << 5, item_[player] |= 0x10, item_shown_[player] = false;
    } else if (combo >= 0xf) {
      p.effect_timer = fpb << 5, item_[player] |= 2, item_shown_[player] = false;
    } else {
      item = false;
    }
    if (item) host_.play_sound(9, 2, false);
  }
  switch (judgment) {
    case '5':
      ++p.combo, ++p.counts[0], p.miss_combo = 0, p.score += 1000;
      p.life += p.gain * 12 / 1000;
      p.gain += 20;
      if (p.combo > 3) p.score += 1000;
      break;
    case '6':
      ++p.counts[1], ++p.combo, p.score += 500, p.miss_combo = 0;
      p.life += p.gain * 10 / 1000;
      p.gain += 16;
      if (p.combo > 3) p.score += 1000;
      break;
    case '7': p.combo = 0, p.miss_combo = 0, ++p.counts[2], ++flawed_; break;
    case '8':
      p.combo = 0, p.miss_combo = 0, ++p.counts[3], ++flawed_;
      p.life -= 50;
      p.gain += gain_loss_ / 2;
      break;
    case '9':
      ++p.counts[4], p.combo = 0, ++p.miss_combo, ++flawed_;
      p.life += p.life * -500 / 2000 - 20;
      p.gain += gain_loss_;
      break;
    default: break;
  }
  if (judgment > '4' && judgment < ':') {
    if (couple && !item_shown_[player]) {
      item_shown_[player] = true;
      p.judge = 'A';
    } else {
      p.judge = judgment;
    }
    p.judge_timer = 0x19;
  }
  if (judgment == '5' || judgment == '6') {
    // The row's arrows are gone; their columns flash. The demo
    // clears the row just passed.
    const bool demo = (players_ & 0x100000) != 0;
    const bool both_halves = (players_ & 0x20) != 0;
    const int row = demo ? last_row_ : (both_halves ? p_[0].target : p.target);
    if (row >= 0 && row < kRows) {
      std::string& line = chart3_.cells[static_cast<std::size_t>(row)];
      const int first = both_halves ? 0 : player * 5;
      for (int col = first; col < first + (both_halves ? 10 : 5); ++col) {
        if (line[static_cast<std::size_t>(col)] != '0') {
          line[static_cast<std::size_t>(col)] = '1';
          hit_count_[col] = 0;
        }
      }
    }
  }
  if (p.gain < gain_min_) {
    p.gain = gain_min_;
  } else if (p.gain > gain_max_) {
    p.gain = gain_max_;
  }
  if (p.life > 1000) {
    p.life = 1000;
  } else if (config_.stage_break == 0 || stage_ < config_.stage_break - 1) {
    // STAGE BREAK: before its stage the life stops at 190.
    if (p.life < 0xbe) p.life = 0xbe;
  } else if (p.life < 0) {
    p.life = 0;
  }
  if (p.max_combo < p.combo) p.max_combo = p.combo;
  const int total = p.counts[0] + p.counts[1] + p.counts[2] + p.counts[3] + p.counts[4];
  if (total == 0) {
    p.ratio = 0;
  } else if (config_.game_mode == 1) {
    // SE EVENT: over the rows with arrows of the whole chart, without the
    // combo; the score becomes trunc(ratio x 500).
    const int rows = (players_ & 0x20) != 0 ? arrow_rows_[2] : arrow_rows_[player & 1];
    if (rows > 0) {
      p.ratio = (static_cast<float>(p.counts[1]) * 0.9f + static_cast<float>(p.counts[0]) + static_cast<float>(p.counts[2]) * 0.6f +
                 static_cast<float>(p.counts[3]) * -0.5f + static_cast<float>(p.counts[4]) * -1.0f) /
                static_cast<float>(rows);
    }
    if (p.ratio < 0) p.ratio = 0;
    p.score = static_cast<int>(p.ratio * 500.0f);
  } else {
    float sum, miss;
    if (!couple) {
      sum = static_cast<float>(p.counts[3]) * -0.5f + static_cast<float>(p.counts[2]) * 0.6f +
            static_cast<float>(p.counts[0]) + static_cast<float>(p.counts[1]) * 0.9f;
      miss = static_cast<float>(p.counts[4]) * -1.0f;
    } else {
      sum = static_cast<float>(p.counts[2]) * 0.6f + static_cast<float>(p.counts[0]) + static_cast<float>(p.counts[1]) * 0.9f;
      miss = static_cast<float>(p.counts[3]) * 0.1f;
    }
    p.ratio = (static_cast<float>(p.max_combo) * 0.03f + miss + sum) / static_cast<float>(total);
    if (p.ratio < 0) p.ratio = 0;
  }
}

void Machine::game_play(Gl2D& gl) {
  // The PREX's song, its endings and the game over read neither TEST nor CLEAR (CLEAR
  // only empties the coins, as everywhere).
  const int t = game_frame_;
  bga_color(1, 1);
  switch (game_phase_) {
    case 0: game_step(gl); return;
    case 1:
      ++game_frame_;
      draw_bga(gl, bga83_, t);
      if (game_frame_ > 0xb4) game_phase_ = 3, game_frame_ = 0;
      return;
    case 2:
      ++game_frame_;
      draw_bga(gl, bga83_, t + 0x168);
      if (game_frame_ > 0xf0) state_ = 4, game_frame_ = 0;
      return;
    case 3:
      // The game is over. In NORMAL with no GOOD, BAD or MISS since the last game over
      // (the demo counts too), the SE showed its ending: The Collection and Perfect
      // Collection keep the test but only skip the GAME OVER screen, straight back to the attract loop. Original bug,
      // kept on purpose: the pad of a player who did not join misses all its arrows, so
      // only two players can pass the test.
      if (flawed_ == 0 && config_.game_mode == 0) {
        game_frame_ = 0;
        mods_[0] = mods_[1] = 0;
        speed_now_[0] = speed_now_[1] = speed_goal_[0] = speed_goal_[1] = 1000;
        players_ = 0;
        stage_ = 0;
        game_quit();
        return;
      }
      ++game_frame_;
      draw_bga(gl, bga83_, t + 0x8e8);
      if (game_frame_ > 0x78 || config_.game_mode != 0) {
        flawed_ = 0;
        game_frame_ = 0;
        mods_[0] = mods_[1] = 0;
        speed_now_[0] = speed_now_[1] = speed_goal_[0] = speed_goal_[1] = 1000;
        players_ = 0;
        stage_ = 0;
        game_quit();
      }
      return;
    case 4:
      ++game_frame_;
      draw_bga(gl, bga83_, t + 0x708);
      if (game_frame_ > 0xf0) game_phase_ = 3, game_frame_ = 0;
      return;
    case 5:
      game_quit();
      state_ = 0x1c;
      return;
    default: return;
  }
}

void Machine::game_step(Gl2D& gl) {
  // The first frame starts the chart's track and the clock.
  const bool demo = (players_ & 0x100000) != 0;
  const bool couple = (players_ & 0x40) != 0;
  if (!game_begun_) {
    host_.stop_track();
    // The demo is silent without DEMO SOUND.
    // The music is AUDIO\<song>.AUD, the number of "run" (the charts' own track numbers
    // are left from the earlier games).
    if (!demo || config_.demo_sound != 0) host_.play_track(song_id_);
    game_begun_ = true;
    clock_ = 0;
    song_clock_running_ = false;
    pending_pressed_ = 0;
  }
  // SE: the music is an MP3 fed to the sound board; the game's clock is the count of
  // MP3 frames (x 6.2688 ticks, every 256 frames). No CD, so no per-track offset.
  if (timed_) {
    // Port: the clock follows the music (has_music) or the wall clock, in 240 Hz steps; the
    // pads are judged on every second step (120 Hz) and this frame's steps on the
    // one where they happened.
    const double offset_ms = 0.0;
    if (!song_clock_running_) {
      song_clock_.start(now_ms_, (has_music_ ? song_ms_ : 0.0) + offset_ms);
      song_clock_running_ = true;
      clock_ = static_cast<int>(song_clock_.ticks());
    } else if (has_music_) {
      song_clock_.resync(now_ms_, song_ms_ + offset_ms);
    }
    const int due = song_clock_.advance(now_ms_, has_music_ ? FixedClock::kNoCatchUpLimit : FixedClock::kMaxCatchUp);
    // A press waits for the first reading of the pads (an even tick) at or after it.
    if (pressed_ != 0) {
      if (pending_pressed_ == 0) pending_tick_ = song_clock_.tick_at(input_ms_);
      pending_pressed_ |= pressed_;
    }
    const std::int64_t first = song_clock_.ticks() - due + 1;
    for (std::int64_t tick = first; tick <= song_clock_.ticks(); ++tick) {
      clock_ = static_cast<int>(tick);
      if (tick % 2 != 0) continue;
      const bool give = pending_pressed_ != 0 && tick >= pending_tick_;
      judge(give ? pending_pressed_ : 0);
      if (give) pending_pressed_ = 0;
    }
    song_time_ = clock_;
  } else {
    // The pads are read at 120 Hz: two steps of the judgment per frame.
    for (int half = 0; half < 2; ++half) {
      clock_ += 2;
      judge(half == 0 ? pressed_ : 0);
    }
    song_time_ = clock_;
  }
  if (song_time_max_ <= song_time_) song_time_max_ = song_time_;
  song_time_ = song_time_max_ < 0 ? 0 : song_time_max_;

  // The demo ends with a coin or after 0x20cf ticks (35 s).
  if (demo && (coins_or_free() != 0 || clock_ > 0x20cf)) {
    game_quit();
    return;
  }
  if ((players_ & 0x20) != 0) {
    // DOUBLE: P2's record is P1's, for the checks that look at both.
    p_[1].miss_combo = p_[0].miss_combo;
    p_[1].score = p_[0].score;
    p_[1].life = p_[0].life;
  }
  const bool both_dead = p_[0].life < 1 && p_[1].life < 1;
  // More than 50 misses in a row for both ends the game only in NORMAL.
  const bool too_many_misses = p_[0].miss_combo > 0x32 && p_[1].miss_combo > 0x32 && config_.game_mode == 0;
  if ((both_dead || too_many_misses) && !couple) {
    host_.stop_track();
    host_.play_sound(7, 7, false);
    game_phase_ = 4;
    game_frame_ = 0;
    clock_ = 0;
    return;
  }
  // The song ends once the last row passed is beyond the chart's end (or with the
  // developers' F12, not in the port).
  if (last_row_ > chart3_.end_row) {
    game_frame_ = 0;
    if (couple) {
      // Three songs in a row, the results after the last.
      if (stage_ < 2) {
        ++stage_;
        state_ = kStateSelectEnter;
      } else {
        state_ = 4;
      }
    } else if (demo) {
      game_quit();
    } else if (config_.game_mode == 1) {
      // SE: EVENT goes straight to the results, with no failing and no clear.
      state_ = 4;
      game_frame_ = 0;
    } else {
      game_phase_ = p_[0].ratio < 0.6f && p_[1].ratio < 0.6f ? 1 : 2;
    }
    return;
  }
  const Chart3& c = chart3_;
  // The x87 keeps the product in extended precision before truncating: double, not float.
  position_ = static_cast<int>(static_cast<double>(song_time_ - c.start[segment_] * 240 / 100) * c.bpm[segment_]);
  beat60_ = position_ / 0xf0;
  flash_ = ((beat60_ + 6000) % 0x3c) / 0x2d;
  if (flash_ < 0) flash_ = 0;
  ++game_frame_;
  const bool flash = couple && ((p_[0].judge == 'A' && p_[0].judge_timer > 10) || (p_[1].judge == 'A' && p_[1].judge_timer > 10));
  if (!flash) {
    draw_bga(gl, screen_, song_time_ / 4);
  } else {
    // An item given: the screen flashes instead of the BGA, without texture: red on the odd
    // thirds of the frame count, yellow on the even ones.
    if ((game_frame_ / 3) % 2 != 0) {
      gl.color(1, 0, 0, 1);
    } else {
      gl.color(1, 1, 0, 1);
    }
    gl.fill(white_.id, 0, 0, 640, 480);
  }
  if ((players_ & 0x20) == 0) {
    for (int k = 0; k < 2; ++k) {
      if ((players_ & (1u << k)) == 0) continue;
      gl.push();
      gl.translate(k == 0 ? 28.0f : 348.0f, 378);
      draw_player(gl, k);
      gl.pop();
    }
    for (int k = 0; k < 2; ++k) {
      if ((players_ & (1u << k)) != 0) draw_judgment(gl, k);
    }
  } else {
    // Both halves of DOUBLE, at 66 and 311; one judgment at 320.
    for (int k = 0; k < 2; ++k) {
      gl.push();
      gl.translate(k == 0 ? 66.0f : 311.0f, 378);
      draw_player(gl, k);
      gl.pop();
    }
    draw_judgment(gl, 2);
  }
  gl.color(1, 1, 1, 1);
  for (int k = 0; k < 2; ++k) {
    if ((players_ & (1u << k)) == 0 || couple || demo) continue;
    gl.push();
    gl.translate(k == 0 ? 176.0f : 573.0f, 16);
    draw_score(gl, p_[k].score);
    gl.pop();
    // Piece 0x28 of arrow541 at (14, 52) / (560, 52).
    ui_.piece(gl, k == 0 ? 0xe : 0x230, 0x34, 0x28);
  }
  for (int k = 0; k < 2; ++k) {
    if ((players_ & (1u << k)) != 0) draw_life(gl, k);
  }
  draw_modifiers(gl);
  draw_hud(gl);
  gl.color(1, 1, 1, 1);
}

void Machine::draw_player(Gl2D& gl, int player) {
  const int base = player * 5;
  // The receptors.
  gl.color(1, 1, 1, 0.95f);
  for (const int col : kReceptorOrder) {
    gl.push();
    gl.translate(static_cast<float>(35 + kColumnX[col]), 35);
    const int n = press_count_[base + col];
    if (n < 8) gl.scale(kReceptorScale[n], kReceptorScale[n]);
    draw_sp2(gl, column_sprite(ui_, col), flash_);
    gl.pop();
  }
  gl.color(1, 1, 1, 1);
  // The flash of a step and of a hit.
  for (const int col : kReceptorOrder) {
    gl.push();
    gl.translate(static_cast<float>(kColumnX[col]), 0);
    int& pressed = press_count_[base + col];
    if (pressed < 0x10) draw_sp2(gl, column_sprite(ui_, col), pressed++ / 2 + 0x10);
    gl.pop();
  }
  for (const int col : kReceptorOrder) {
    gl.push();
    gl.translate(static_cast<float>(kColumnX[col]), 0);
    int& hit = hit_count_[base + col];
    if (hit < 0x18) draw_sp2(gl, column_sprite(ui_, col), hit++ / 3 + 8);
    gl.pop();
  }
  // The arrows. Not drawn with the code 0x80.
  if ((mods_[player] & 0x80) != 0 && (players_ & 0x20) == 0) return;
  if ((players_ & 0x20) != 0 && (mods_[0] & 0x80) != 0) return;
  std::uint32_t bits = mods_[player];
  if ((bits & 0x200) != 0) bits |= item_[player];
  if ((players_ & 0x40) != 0) bits |= item_[player ^ 1];
  gl.color(1, 1, 1, 1);
  float speed = (bits & 8) != 0 ? 8.0f : (bits & 4) != 0 ? 4.0f : (bits & 2) != 0 ? 2.0f : 1.0f;
  // The speed eases: with 0x200 (random speed) it heads for the drawn one 100 thousandths a
  // frame; without a speed code it heads back to the last goal. The speed codes (2, 4, 8)
  // set it at once. (The Premiere also had a 0x400 that only grew it; the PREX has not.)
  std::uint32_t& now = speed_now_[player];
  std::uint32_t& goal = speed_goal_[player];
  const auto ease = [&] {
    const std::uint32_t was = now;
    if (was > goal) now = was - 100;
    else if (was < goal) now = was + 100;
  };
  if ((bits & 0x200) != 0) {
    goal = static_cast<std::uint32_t>(static_cast<std::int64_t>(static_cast<double>(speed) * 1000.0));
    ease();
    speed = static_cast<float>(static_cast<double>(now) / 1000.0);
  } else if ((bits & 0xe) == 0) {
    ease();
    speed = static_cast<float>(static_cast<double>(now) / 1000.0);
  }
  const int fpb = chart3_.rows_per_beat;
  const int frame = ((beat60_ + 24000) % 0x3c) / 10 + 2;
  int first = beat60_ * fpb / 0x3c - fpb * 2;
  if (first < 0) first = 0;
  const int last = first + fpb * 10;
  // In floating point, truncated: position x speed / 240 - (row x 60 / rows per beat) x speed.
  const auto row_y = [&](int row) {
    return static_cast<int>(static_cast<double>(position_) * speed / 240.0 - static_cast<double>(row * 0x3c / fpb) * speed);
  };
  const auto hold_at = [&](int row, int cc) -> std::uint8_t {
    return row >= 0 && row < kRows ? chart3_.holds[static_cast<std::size_t>(row)][static_cast<std::size_t>(cc)] : 0;
  };
  // One row's height in pixels below y = 30, as the held notes' strips work it out.
  const int strip_bottom = static_cast<int>(30.0 - static_cast<double>(0x3c / fpb) * speed);
  const std::uint32_t held = (held_ | (auto_play_ ? auto_held_ : 0u)) >> (player * input::kPlayer2Shift);
  for (const int col : {0, 2, 4, 1, 3}) {
    const int cc = base + col;
    const Sp2& sheet = column_sprite(ui_, col);
    // arrow0.sp2: the start, the last stretch and the body of a held note in this column.
    const auto strip_piece = [&](int k) -> const Sp2Piece* {
      const auto i = static_cast<std::size_t>(kHoldStrip[col] + k);
      return i < ui_.arrow0.pieces.size() ? &ui_.arrow0.pieces[i] : nullptr;
    };
    const bool holding = (held & kColumnBits[col]) != 0;
    gl.push();
    gl.translate(static_cast<float>(kColumnX[col]), 0);
    // Held notes, added (SRC_ALPHA, ONE): a strip from each start and body row down to the
    // next row. While the panel is held, the rows that reached the receptors (y > -7) are
    // left out and the last of them is kept.
    gl.set_additive(true);
    int kept_y = 0, kept_row = -1;
    for (int row = first; row < last && row < kRows; ++row) {
      const int y = row_y(row);
      if (holding && y > -7) {
        kept_y = y;
        kept_row = row;
        continue;
      }
      gl.translate(11, static_cast<float>(y));
      const std::uint8_t h = hold_at(row, cc);
      if (h == 3) {
        if (const Sp2Piece* p = strip_piece(hold_at(row + 1, cc) == 2 ? 1 : 2)) draw_strip(gl, *p, strip_bottom, 30);
      }
      if (h == 1) {
        if (const Sp2Piece* p = strip_piece(0)) draw_strip(gl, *p, strip_bottom, 30);
      }
      gl.translate(-11, static_cast<float>(-y));
    }
    if (holding && kept_row >= 0) {
      const std::uint8_t h = hold_at(kept_row, cc);
      if (h == 3 || h == 1) {
        // Held inside the receptors: the body from them (35) down past that row, the hit
        // flash started again after 30 frames, and the arrow turning fast at the receptors.
        gl.translate(11, 0);
        if (const Sp2Piece* p = strip_piece(2)) {
          draw_strip(gl, *p, 35, static_cast<int>(static_cast<double>(kept_y) - static_cast<double>(0x3c / fpb) * speed + 30.0));
        }
        gl.translate(-11, 0);
        if (hit_count_[cc] > 0x1e) hit_count_[cc] = 0;
        draw_sp2(gl, sheet, beat60_ % 6 + 2);
      }
      if (hold_at(kept_row, cc) == 2) {
        // Its end reached the receptors held: that row and the two before it are cleared,
        // marks and cells (to 0, below '0').
        for (int r = kept_row - 2; r <= kept_row; ++r) {
          if (r < 0 || r >= kRows) continue;
          chart3_.holds[static_cast<std::size_t>(r)][static_cast<std::size_t>(cc)] = 0;
          chart3_.cells[static_cast<std::size_t>(r)][static_cast<std::size_t>(cc)] = '\0';
        }
        if (hit_count_[cc] > 0x1e) hit_count_[cc] = 0;
        // AUTO PLAY (port): lets go of the panel.
        auto_held_ &= ~(kColumnBits[col] << (player * input::kPlayer2Shift));
      }
    }
    gl.set_additive(false);
    // The arrows: a held note's end; its start until it is held at the receptors; the taps
    // still to judge (cells above '2') on rows with no held note. The color VANISH and
    // APPEAR set stays for what follows, as in the original.
    for (int row = first; row < last && row < kRows; ++row) {
      const int y = row_y(row);
      gl.translate(0, static_cast<float>(y));
      const std::uint8_t h = hold_at(row, cc);
      if (h == 2) draw_sp2(gl, sheet, frame);
      if (h == 1 && (y < -7 || !holding)) draw_sp2(gl, sheet, frame);
      if (static_cast<unsigned char>(chart3_.cells[static_cast<std::size_t>(row)][static_cast<std::size_t>(cc)]) > '2') {
        if ((bits & 0x10) != 0) {
          // VANISH: gone within 90 pixels of the receptors, fading in from 330.
          float a = 1.0f;
          if (y > -0x5a) a = 0.0f;
          else if (y > -0x14a) a = (static_cast<float>(y) + 90.0f) / -240.0f;
          gl.color(1, 1, 1, a);
        } else if ((bits & 0x100) != 0) {
          // APPEAR: seen far below, fading out by 330, hidden (and shuffled every pass)
          // until 120, back by 30.
          float a = 1.0f;
          if (y > -0x1e) {
            a = 1.0f;
          } else if (y > -0x78) {
            a = (static_cast<float>(y) + 120.0f) / 90.0f;
          } else if (y > -0x14a) {
            a = 0.0f;
            shuffle_rows(base, row, 1);
          } else if (y > -0x1a4) {
            a = (static_cast<float>(y) + 330.0f) / -90.0f;
          }
          gl.color(1, 1, 1, a);
        }
        if (h == 0) draw_sp2(gl, sheet, frame);
      }
      gl.translate(0, static_cast<float>(-y));
    }
    gl.pop();
  }
}

void Machine::draw_judgment(Gl2D& gl, int slot) {
  // Slot 2 is DOUBLE's, with P1's record.
  Player3& p = p_[slot == 2 ? 0 : slot];
  const int player = slot;
  if (p.judge_timer < 1) return;
  --p.judge_timer;
  gl.push();
  gl.translate(static_cast<float>(kJudgeX[player]), 240);
  if (p.judge_timer > 10) {
    const float s = kJudgeScale[0x19 - p.judge_timer];
    gl.scale(s, s);
  }
  gl.color(1, 1, 1, 1);
  if (p.judge >= '5' && p.judge <= '9') draw_sp2(gl, ui_.arrow542, kPieceJudge[p.judge - '5']);
  if (p.judge == 'A') draw_sp2(gl, ui_.arrow542, 44);
  gl.translate(0, -70);
  const auto number = [&](int value) {
    // Three digits of event.tga.
    gl.translate(10, 0);
    for (int i = 0; i < 3; ++i) {
      draw_digit(gl, ui_.event, 0, 0, value % 10, 8, 0.125f, 0.1875f, 0.375f, 32, 48);
      value /= 10;
      gl.translate(-26, 0);
    }
  };
  // No push: after the combo, the misses (if both) are 68 to the left.
  if (p.combo >= 4) number(p.combo);
  if (p.miss_combo >= 4) {
    gl.color(1, 0.2f, 0.2f, 1);
    number(p.miss_combo);
  }
  gl.pop();
}

void Machine::draw_score(Gl2D& gl, int value) {
  // Seven digits of font.tga.
  for (int i = 0; i < 7; ++i) {
    draw_digit(gl, ui_.font, 0, 0, value % 10, 8, 0.125f, 0.15234375f, 0.53125f, 32, 39);
    value /= 10;
    gl.translate(-24, 0);
  }
}

void Machine::draw_life(Gl2D& gl, int player) {
  const Player3& p = p_[player];
  gl.color(1, 1, 1, 1);
  gl.push();
  // The Premiere's bar beats with the song: twice per beat its fill shrinks by up to 0.15,
  // w = (|((beat + 6000) % 30) / 30 - 0.5| - 0.2) / 2, never below 0. Each step is kept as
  // a float, as the original stores it.
  float wave = static_cast<float>(std::fabs(static_cast<double>((beat60_ + 6000) % 30) / 30.0 - 0.5) - 0.2);
  if (0.0f > wave) wave = 0.0f;
  wave = static_cast<float>(static_cast<double>(wave) * 0.5);
  float part = static_cast<float>(static_cast<double>((players_ & 0x20) != 0 ? p_[0].life : p.life) / 1000.0 - wave);
  if ((players_ & 0x40) != 0) {
    // The mode 0x40 shows who leads: (own ratio - other's + 0.25 - wave) * 2.
    part = static_cast<float>(static_cast<double>(p.ratio) - p_[player ^ 1].ratio + 0.25 - wave);
    part = static_cast<float>(static_cast<double>(part) * 2.0);
  }
  // From 0 to 1 in every mode (Perfect Collection did it in 0x40 only).
  if (0.0f > part) part = 0.0f;
  else if (part > 1.0f) part = 1.0f;
  const float fill = part * 256.0f;
  const int n = static_cast<int>(fill) / 6 * 6;
  const int k = 0xfd - n;
  const float u = static_cast<float>(k) * 0.00390625f;
  gl.translate(player == 0 ? 32.0f : 352.0f, 445);
  draw_sp2(gl, ui_.arrow542, kPieceLifeFrame);
  const bool warning = config_.stage_break != 0 && config_.stage_break - 1 <= stage_ && (players_ & 0x40) == 0 &&
                       p_[0].life < 0xb4 && p_[1].life < 0xb4 && (steady_hud_ || game_frame_ % 2 == 0);
  // Anti screen burn: on every frame at half strength, what the eye sees of the flicker.
  const float lit = steady_hud_ ? 0.5f : 1.0f;
  if (warning) {
    gl.color(1, 1, 0, lit);
    if (player == 1) gl.translate(42, 0);
    draw_sp2(gl, ui_.arrow542, kPieceLifeWarning);
    if (player == 1) gl.translate(-42, 0);
  }
  gl.color(1, 1, 1, lit);
  // The bar is drawn on odd frames only, from the texture of piece 37.
  if ((steady_hud_ || game_frame_ % 2 != 0) && kPieceLifeBar < static_cast<int>(ui_.arrow542.pieces.size())) {
    const Texture& texture = ui_.arrow542.pieces[kPieceLifeBar].texture;
    const TextureId bar = texture.id;
    if (player == 0) {
      const auto x = static_cast<float>(k);
      gl.tile(bar, texture.width, texture.height, {x, 32, u, 0.125f}, {x, 0, u, 0.25f}, {256, 0, 1, 0.25f}, {256, 32, 1, 0.125f});
    } else {
      // P2 grows the other way, from x = n + 2 to -1 (its texture coordinates are still
      // to be read; these mirror P1's).
      const auto x = static_cast<float>(n + 2);
      gl.tile(bar, texture.width, texture.height, {x, 32, u, 0.125f}, {x, 0, u, 0.25f}, {-1, 0, 1, 0.25f}, {-1, 32, 1, 0.125f});
    }
  }
  gl.color(1, 1, 1, 1);
  gl.pop();
}

void Machine::results_play(Gl2D& gl) {
  if (state_ == 4) {
    // In DOUBLE P2's record is P1's.
    if ((players_ & 0x20) != 0) p_[1] = p_[0];
    game_frame_ = 0;
    state_ = 5;
  }
  // The PREX's results read no TEST.
  // The last 20 frames before 400 fade out: a = (400 - frame) * 0.05.
  // Perfect Collection divides by 20; The Collection multiplies by 0.05.
  const float fade = game_frame_ > 0x17c ? static_cast<float>(0x190 - game_frame_) / 20.0f : 1.0f;
  bga_color(1, fade);
  const int t = game_frame_ % 0x1e0;
  ++game_frame_;
  draw_bga(gl, bga83_, t + 600);
  const int f = game_frame_;
  for (int k = 0; k < 2; ++k) {
    if ((players_ & (1u << k)) == 0) continue;
    const Player3& p = p_[k];
    gl.color(1, 1, 1, fade);
    const auto number = [&](int value, int x, int y, int digits) {
      // event.tga, 10 cells a row, 24x40, every -22.
      for (int i = 0; i < digits; ++i) {
        draw_digit(gl, ui_.event, static_cast<float>(x), static_cast<float>(y), value % 10, 10, 0.09375f, 0.15625f,
                   0.75f, 24, 40);
        value /= 10;
        x -= 0x16;
      }
    };
    // P1's score at x 160 and its counts at 176; P2's at 588 and 488.
    const int score_x = k == 0 ? 0xa0 : 0x24c;
    const int count_x = k == 0 ? 0xb0 : 0x1e8;
    // Since The Collection: in BATTLE the seven digits are the rating x 100000 (truncated), not
    // the score.
    const int shown = (players_ & 0x40) != 0 ? static_cast<int>(static_cast<double>(p.ratio) * 100000.0) : p.score;
    if (f > 10) number(shown, score_x, 0x10, 7);
    constexpr int kRowY[6] = {0x157, 0x125, 0xf3, 0xc1, 0x8f, 0x4e};
    const int values[6] = {p.counts[0], p.counts[1], p.counts[2], p.counts[3], p.counts[4], p.max_combo};
    for (int i = 0; i < 6; ++i) {
      if (f > 0x1e + 5 * i) number(values[i], count_x, kRowY[i], 3);
    }
    if (f > 0x46) {
      // DANCE GRADE.
      int piece;
      if ((players_ & 0x40) != 0) {
        // The mode 0x40: 43 to the one not ahead, 42 to the other.
        piece = p.ratio <= p_[k ^ 1].ratio ? 43 : 42;
      } else {
        int grade = 5;
        if (p.ratio >= 1.0f && p.counts[4] == 0) grade = 0;
        else if (p.ratio >= 0.9f) grade = 1;
        else if (p.ratio >= 0.8f) grade = 2;
        else if (p.ratio >= 0.7f) grade = 3;
        else if (p.ratio >= 0.6f) grade = 4;
        piece = kPieceGrade[grade];
      }
      // The grade at half the alpha, over the numbers.
      gl.color(1, 1, 1, fade * 0.5f);
      gl.push();
      gl.translate(k == 0 ? 118.0f : 522.0f, 228);
      draw_sp2(gl, ui_.arrow542, piece);
      gl.pop();
    }
  }
  // The count, effect 8 on channel 1.
  if (f >= 0x1e && f <= 0x37 && f % 5 == 0) host_.play_sound(8, 1, false);
  // The DANCE GRADE hits, effect 9 on channel 2 (the lamps on the way are left out).
  if (f == 0x46) host_.play_sound(9, 2, false);
  if (f == 0x50 && (players_ & 0x40) == 0) {
    const float best = p_[0].ratio > p_[1].ratio ? p_[0].ratio : p_[1].ratio;
    const int voice = best >= 0.9f ? 0x17 : best >= 0.8f ? 0x18 : best >= 0.7f ? 0x19 : best >= 0.6f ? 0x1a : 0x1b;
    host_.play_sound(voice, 6, false);
  }
  if (f > 400 || (f > 0xfa && (pressed_ & (input::kCenter | input::kCenter << input::kPlayer2Shift)) != 0)) next_stage();
}

void Machine::game_quit() {
  // State 0, the CD stopped, the times cleared.
  state_ = kStateChoice;
  host_.stop_track();
  song_time_ = song_time_max_ = 0;
  game_begun_ = false;
  if ((players_ & 0x100000) != 0) players_ = 0;
}

void Machine::shuffle_rows(int base, int first, int count) {
  // In each row, the arrows still to step move to columns drawn at random.
  for (int row = first; row < first + count && row < kRows; ++row) {
    if (row < 0) continue;
    std::string& line = chart3_.cells[static_cast<std::size_t>(row)];
    int n = 0;
    for (int col = base; col < base + 5; ++col) {
      if (line[static_cast<std::size_t>(col)] == '9') {
        ++n;
        line[static_cast<std::size_t>(col)] = '0';
      }
    }
    for (int placed = 0; placed < n;) {
      const int col = random_.next() / 3 % 5 + base;
      if (line[static_cast<std::size_t>(col)] == '0') {
        line[static_cast<std::size_t>(col)] = '9';
        ++placed;
      }
    }
  }
}

void Machine::apply_modifiers() {
  // The song start, on the chart just loaded.
  auto& cells = chart3_.cells;
  const auto copy_p1 = [&]() {  // P2's columns are P1's.
    for (std::string& line : cells) {
      for (int c = 0; c < 5; ++c) line[static_cast<std::size_t>(c + 5)] = line[static_cast<std::size_t>(c)];
    }
  };
  const auto mirror_p1 = [&]() {  // P2's columns are P1's backwards.
    for (std::string& line : cells) {
      for (int c = 0; c < 5; ++c) line[static_cast<std::size_t>(9 - c)] = line[static_cast<std::size_t>(c)];
    }
  };
  const auto mirror = [&](int base) {  // 0 <-> 3, 1 <-> 4.
    for (std::string& line : cells) {
      const std::string old = line.substr(static_cast<std::size_t>(base), 5);
      line[static_cast<std::size_t>(base + 0)] = old[3];
      line[static_cast<std::size_t>(base + 1)] = old[4];
      line[static_cast<std::size_t>(base + 3)] = old[0];
      line[static_cast<std::size_t>(base + 4)] = old[1];
    }
  };
  if ((players_ & 0x20) == 0) {
    if ((players_ & 3) != 3) copy_p1();
    if ((players_ & 0x1000) != 0) copy_p1();
    if ((players_ & 0x2000) != 0) mirror_p1();
    if ((mods_[0] & 0x40) != 0) shuffle_rows(0, 0, kRows);
    if ((mods_[1] & 0x40) != 0) shuffle_rows(5, 0, kRows);
    if ((mods_[0] & 0x20) != 0) mirror(0);
    if ((mods_[1] & 0x20) != 0) mirror(5);
  } else {
    // DOUBLE: one set of modifiers, the one of the player who joined.
    if ((players_ & 1) != 0) mods_[1] = mods_[0];
    mods_[0] = mods_[1];
    if ((mods_[0] & 0x40) != 0) {
      shuffle_rows(0, 0, kRows);
      shuffle_rows(5, 0, kRows);
    }
    if ((mods_[0] & 0x20) != 0) {
      // The ten columns turned around.
      constexpr int kFrom[10] = {8, 9, 7, 5, 6, 3, 4, 2, 0, 1};
      for (std::string& line : cells) {
        const std::string old = line.substr(0, 10);
        for (int c = 0; c < 10; ++c) line[static_cast<std::size_t>(c)] = old[static_cast<std::size_t>(kFrom[c])];
      }
    }
    if ((players_ & 0x4000) != 0) {
      // Every arrow also on its mirror column.
      constexpr int kPair[10] = {8, 9, 7, 5, 6, 3, 4, 2, 0, 1};
      for (std::string& line : cells) {
        for (int c = 0; c < 10; ++c) {
          if (line[static_cast<std::size_t>(c)] == '9') line[static_cast<std::size_t>(kPair[c])] = '9';
        }
      }
    }
  }
}

void Machine::next_stage() {
  game_frame_ = 0;
  if (stage_ >= 0 && stage_ < 4) stage_ratio_[stage_] = p_[0].ratio < p_[1].ratio ? p_[1].ratio : p_[0].ratio;
  ++stage_;
  if (config_.game_mode == 0) {
    // SE, by mode: REMIX and REMIXDB two stages; DOUBLE three and a 4th with
    // ratios >= 1.0, 0.9, 0.9; BATTLE three; EASY, HARD and CRAZY three and a 4th with all
    // three >= 0.9 (the floats are compared as integers against 0x3f666665).
    bool more = false;
    const float* r = stage_ratio_;
    if ((players_ & 0xc00) != 0) {
      more = stage_ < 2;
    } else if ((players_ & 0x20) != 0) {
      more = stage_ < 3 || (stage_ == 3 && r[0] >= 1.0f && r[1] >= 0.9f && r[2] >= 0.9f);
    } else if ((players_ & 0x40) != 0) {
      more = stage_ < 3;
    } else if ((players_ & kModeCrazy) != 0 || (players_ & 0x300) != 0) {
      more = stage_ < 3 || (stage_ == 3 && r[0] >= 0.9f && r[1] >= 0.9f && r[2] >= 0.9f);
    }
    if (more) {
      state_ = kStateSelectEnter;
      return;
    }
  }
  game_phase_ = 3;
  state_ = 2;
}

}  // namespace piu
