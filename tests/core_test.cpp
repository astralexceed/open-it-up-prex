// Tests of the SE's machine, screens and file formats. Needs no game data.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <map>
#include <string>
#include <vector>

#include "core/bga_player.h"
#include "core/gl2d.h"
#include "core/host.h"
#include "core/machine.h"
#include "core/png.h"
#include "core/ui3.h"

namespace {

int failures = 0;
void check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FALLA: %s\n", what);
    ++failures;
  }
}
bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

class FakeHost : public piu::Host {
 public:
  std::map<std::string, std::string> files;
  std::map<std::string, piu::Pixels> pictures;
  std::vector<int> tracks;  // -1 = stop.
  std::vector<int> sounds;  // sound | channel << 8.
  unsigned next_id = 1;

  std::optional<std::string> read_text(const std::string& path) override {
    const auto it = files.find(path);
    if (it == files.end()) return std::nullopt;
    return it->second;
  }
  piu::Texture texture(const std::string& path) override {
    const auto it = pictures.find(path);
    if (it == pictures.end()) return {};
    return piu::Texture{next_id++, it->second.width, it->second.height};
  }
  std::optional<piu::Pixels> pixels(const std::string& path) override {
    const auto it = pictures.find(path);
    if (it != pictures.end()) ++uploads, last_upload = path;
    if (it == pictures.end()) return std::nullopt;
    return it->second;
  }
  piu::Texture upload(piu::TextureId id, const piu::Pixels& image) override {
    return piu::Texture{id != 0 ? id : next_id++, image.width, image.height};
  }
  std::size_t uploads = 0;
  std::string last_upload;
  void play_track(int track) override { tracks.push_back(track); }
  void play_preview(int track) override { tracks.push_back(1000 + track); }
  void stop_track() override { tracks.push_back(-1); }
  void play_sound(int sound, int channel, bool) override { sounds.push_back(sound | channel << 8); }
  std::optional<std::vector<std::uint8_t>> eeprom;
  int eeprom_writes = 0;
  std::optional<std::vector<std::uint8_t>> read_eeprom() override { return eeprom; }
  void write_eeprom(const std::vector<std::uint8_t>& bytes) override {
    eeprom = bytes;
    ++eeprom_writes;
  }
};

piu::Pixels picture(int w, int h) {
  piu::Pixels p;
  p.width = w;
  p.height = h;
  p.channels = 3;
  p.data.assign(static_cast<std::size_t>(w * h * 3), 0);
  return p;
}

const char* kEmptyBga = "{\"source\":\"X.BGA\",\"strt\":0,\"layers\":[]}";

FakeHost make_host() {
  FakeHost host;
  host.pictures["png/00/font"] = picture(256, 256);
  host.pictures["png/00/event"] = picture(256, 256);
  host.pictures["png/00/arrow01"] = picture(256, 256);
  std::string sp2 = "TYPE TILE\nNUM 60\n";
  for (int i = 0; i < 60; ++i) sp2 += "T p" + std::to_string(i) + " arrow01.tga -8 -8 16 16 0 0 16 16\n";
  for (const char* name : {"arrow541", "arrow542", "arrow543", "arrow544", "arrow545", "arrow0"}) {
    host.files[std::string("spr/00/") + name] = sp2;
  }
  host.files["charts/101_e2"] =
      "{\"source\":\"101_E2.NOT\",\"bpm\":[120,120,120],\"start\":[0,0,0],\"change\":[0,0],"
      "\"rows_per_beat\":2,\"cd_track\":4,\"steps\":[{\"row\":8,\"cells\":\"1000010000000\"}]}";
  host.files["charts/101_e1"] = host.files["charts/101_e2"];
  host.files["charts/102_e1"] =
      "{\"source\":\"102_E1.NOT\",\"bpm\":[120,120,120],\"start\":[0,0,0],\"change\":[0,0],"
      "\"rows_per_beat\":2,\"unknown_34\":4,\"cd_track\":4,\"last_row\":[8,0],"
      "\"steps\":[{\"row\":8,\"cells\":\"1000000000000\"},{\"row\":10,\"cells\":\"0010000000000\"}]}";
  for (const char* res : {"01", "81", "82", "83", "84", "03", "90", "91", "091", "092", "093", "094", "095", "096", "097",
                          "098", "099", "101", "102", "103", "104", "116"}) {
    host.files[std::string("bga/") + res] = kEmptyBga;
  }
  host.files["charts/103_e1"] = host.files["charts/101_e2"];
  host.files["charts/101_h1"] = host.files["charts/101_e2"];
  host.files["charts/104_e1"] = host.files["charts/101_e2"];
  host.files["charts/116_h1"] = host.files["charts/101_e2"];
  host.files["charts/116_h3"] = host.files["charts/101_e2"];
  host.files["charts/205_h3"] = host.files["charts/101_e2"];
  host.files["charts/219_h1"] = host.files["charts/101_e2"];
  host.files["stage.cfg"] =
      "T 101:120.0:Song A\r\nT 102:090.5:Song B\r\n\r\nMODE\tEASY\t\t// comment\r\n\tS\t1\t101\r\n"
      "\tS\t16\t102\r\n\tS\t2\t103\r\n//\tS\t2\t104\r\n\tS\t2\t104\r\nMODE\tHARD\r\n\tS\t5\t101\r\n"
      "MODE\tDOUBLE\r\n\tS\t5\t101\r\nMODE\tREMIX\r\n\tS\t4\t116\r\n\tS\t4\t219\r\nMODE\tREMIXDB\r\n\tS\t4\t219\r\n"
      "MODE\tCRAZY\r\n\tS\t6\t205\r\nMODE\tREMIXCZ\r\n\tS\t6\t116\r\n\t\r\n"
      "MODE\tMENU\r\n\tS\t1\t2\r\n\tS\t1\t3\r\n\tS\t1\t4\r\n\tS\t1\t5\r\n\tS\t1\t6\r\nMODE\tEND\r\n";
  host.pictures["png/intro"] = picture(160 * 16, 120 * 23);
  return host;
}

void test_sheet_edges() {
  // HARD of arrow0.sp2: snow02.tga from (188, 87), 68x11, with the next tile right below.
  // Scaled up, the sampling stays inside the centers of its own texels.
  piu::DrawList list;
  piu::Gl2D gl(list);
  const float u0 = 188 / 256.0f, v0 = 87 / 256.0f, u1 = 256 / 256.0f, v1 = 98 / 256.0f;
  gl.tile(7, 256, 256, {0, 11, u0, v0}, {68, 11, u1, v0}, {68, 0, u1, v1}, {0, 0, u0, v1});
  const piu::Vertex& v = list.vertices()[0];
  check(near(v.u_min, 188.5f / 256) && near(v.u_max, 255.5f / 256), "a tile is sampled from its first to its last texel");
  check(near(v.v_min, 87.5f / 256) && near(v.v_max, 97.5f / 256), "the row below a tile does not blend into it");
  check(near(v.u, u0) && near(v.v, v0), "a tile keeps its texture coordinates");
  // A transparent texel takes the colour of its visible neighbours; the alpha stays.
  piu::Pixels p{3, 1, 4, {10, 20, 30, 255, 252, 252, 252, 0, 252, 252, 252, 0}};
  piu::bleed_transparent(p);
  check(p.data[4] == 10 && p.data[5] == 20 && p.data[6] == 30 && p.data[7] == 0, "a transparent texel takes its neighbour's colour");
  check(p.data[8] == 10 && p.data[11] == 0, "two texels deep");
}

void test_gl2d() {
  piu::DrawList list;
  piu::Gl2D gl(list);
  gl.translate(100, 50);
  gl.scale(2, 2);
  gl.quad(7, {0, 0, 0, 0}, {10, 0, 1, 0}, {10, 10, 1, 1}, {0, 10, 0, 1});
  const auto& v = list.vertices();
  check(v.size() == 6, "un quad son dos triangulos");
  check(near(v[0].x, 100) && near(v[0].y, 430), "y hacia arriba: (100, 50) es (100, 430) en pantalla");
  check(near(v[1].x, 120) && near(v[1].y, 430), "escala 2");
  check(near(v[2].x, 120) && near(v[2].y, 410), "esquina de arriba");
  gl.identity();
  gl.rotate(90);
  list.clear();
  gl.quad(7, {10, 0, 0, 0}, {10, 0, 0, 0}, {10, 0, 0, 0}, {10, 0, 0, 0});
  check(near(list.vertices()[0].x, 0) && near(list.vertices()[0].y, 470), "giro de 90 grados como glRotatef");
  // What the BGAs draw straight into the list follows the same matrix (y down there).
  gl.identity();
  gl.translate(320, 240);
  gl.rotate(30);
  gl.translate(-320, -240);
  list.clear();
  gl.quad(7, {100, 400, 0, 0}, {100, 400, 0, 0}, {100, 400, 0, 0}, {100, 400, 0, 0});
  const piu::Matrix m = piu::list_matrix(gl);
  const float lx = 100, ly = 480 - 400;
  check(near(m.a * lx + m.b * ly + m.c, list.vertices()[0].x) && near(m.d * lx + m.e * ly + m.f, list.vertices()[0].y),
        "la matriz de los BGA es la de Gl2D");
}

void test_intro_screen() {
  piu::Pixels sheet = picture(160 * 16, 120 * 2);
  // Frame 17 (column 1, row 1), its pixel (2, 3).
  const std::size_t at = ((120 + 3) * static_cast<std::size_t>(sheet.width) + 160 + 2) * 3;
  sheet.data[at] = 10;
  sheet.data[at + 1] = 20;
  sheet.data[at + 2] = 30;
  const piu::Pixels out = piu::intro_screen(sheet, 17);
  check(out.width == 640 && out.height == 480, "640x480");
  const auto px = [&](int x, int y) { return &out.data[(static_cast<std::size_t>(y) * 640 + static_cast<std::size_t>(x)) * 3]; };
  check(px(8, 12)[0] == 10 && px(9, 12)[1] == 20 && px(10, 12)[2] == 30, "fila 0: tres veces el pixel");
  check(px(11, 12)[0] == 0, "cuarta columna negra");
  check(px(8, 14)[0] == 10 && px(8, 13)[0] == 0 && px(8, 15)[0] == 0, "filas 1 y 3 negras, fila 2 con el pixel");
}

void test_ui_text_and_sp2() {
  FakeHost host = make_host();
  piu::Ui ui;
  check(ui.load(host), "carga la interfaz");
  check(ui.arrow541.pieces.size() == 60, "60 piezas");
  const piu::Sp2 sp2 = piu::load_sp2(host, "00", "T b1 arrow01.tga -35 -35 70 70 140 0 70 70\n");
  check(sp2.pieces.size() == 1 && sp2.pieces[0].x1 == 35 && near(sp2.pieces[0].u0, 140.0f / 256) &&
            near(sp2.pieces[0].u1, 210.0f / 256),
        "uv en pixeles por 1/256");
  piu::DrawList list;
  piu::Gl2D gl(list);
  ui.text(gl, 600, 459, "3 A");
  check(list.vertices().size() == 12, "el espacio no se dibuja");
  const auto& a = list.vertices()[6];
  check(near(a.x, 616) && near(a.u, (0x41 - 0x20) % 32 * 0.03125f) && near(a.v, 1 * 0.05859375f),
        "la A avanza 16 px y va en la fila 1 de la rejilla");
}

void test_bga_alpha_and_truncation() {
  FakeHost host;
  host.pictures["png/x/t"] = picture(256, 256);
  const char* json =
      "{\"source\":\"X.BGA\",\"strt\":0,\"layers\":[{\"index\":0,\"name\":\"a.spr\",\"keys\":["
      "{\"tick\":0,\"visible\":1,\"x\":0,\"y\":0,\"pivot_x\":0,\"pivot_y\":0,\"scale\":1,\"rotation\":0,\"red\":1,\"green\":1,\"blue\":1,\"alpha\":1},"
      "{\"tick\":100,\"visible\":1,\"x\":0,\"y\":0,\"pivot_x\":0,\"pivot_y\":0,\"scale\":1,\"rotation\":0,\"red\":1,\"green\":1,\"blue\":1,\"alpha\":1}]}]}";
  const std::optional<piu::Bga> bga = piu::parse_bga(json);
  check(bga.has_value(), "BGA valido");
  if (!bga) return;
  piu::Assets assets;
  piu::request_bga_assets(*bga, assets);
  while (const auto r = assets.next_request()) {
    if (r->compare(0, 4, "spr:") == 0) {
      assets.set_sprite(r->substr(4), "TYPE ANI\nNUM 3\nT t.tga 0 0 8 8 0 0 8 8\nT t.tga 0 0 8 8 8 0 16 8\nT t.tga 0 0 8 8 16 0 24 8\n");
    } else {
      assets.set_texture(r->substr(4), piu::Texture{5, 256, 256});
    }
  }
  std::vector<std::string> missing;
  const piu::BgaPlayer player(*bga, assets, missing);
  piu::DrawList list;
  const std::optional<piu::Color> last = player.draw(list, 50.0f, 0.5f, 0.25f);
  check(last && near(last->r, 0.5f) && near(last->a, 0.25f), "RGB por el brillo y alfa por su factor");
  check(!list.vertices().empty() && near(list.vertices()[0].u, 8.0f / 256.0f) &&
            near(list.vertices()[0].u_min, 8.5f / 256.0f) && near(list.vertices()[0].u_max, 15.5f / 256.0f),
        "ANI: cuadro trunc(3 x 0.5) = 1, muestreo dentro de sus texeles");
}

void run_frames(piu::Machine& m, piu::DrawList& list, int n) {
  for (int i = 0; i < n; ++i) m.frame(list);
}

void test_attract_loop() {
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  check(m.power_on(piu::MachineConfig{}), "enciende");
  m.frame(list);
  check(m.state() == 0xd, "estado 0 -> logo");
  m.frame(list);
  check(m.state() == 0xe, "logo cargado");
  run_frames(m, list, 500);
  check(m.state() == 0xe, "500 cuadros de logo");
  m.frame(list);
  check(m.state() == 0, "vuelve al estado 0");
  // The PREX's loop: logo, title, help, logo, title, demo (no intro).
  m.frame(list);
  check(m.state() == 0x13, "turno 1: el titulo");
  m.frame(list);
  check(m.state() == 0x14, "titulo corriendo");
  run_frames(m, list, 0x707);
  check(m.state() == 0x14, "titulo durante 0x707 cuadros");
  m.frame(list);
  check(m.state() == 0, "sin creditos vuelve al estado 0");
  m.frame(list);
  check(m.state() == 0x16, "turno 2: la ayuda");
  m.frame(list);
  check(m.state() == 0x17, "ayuda corriendo");
  check(host.tracks.empty() || host.tracks.back() != 3, "sin DEMO SOUND la ayuda no toca la pista 3");
  run_frames(m, list, 0x780);
  check(m.state() == 0x17, "0x780 cuadros de 03.dat");
  m.frame(list);
  check(m.state() == 0, "sin DEMO SOUND la ayuda vuelve al estado 0");
  m.frame(list);
  check(m.state() == 0xd, "turno 3: el logo");
  run_frames(m, list, 1 + 500 + 1);
  check(m.state() == 0, "logo otra vez");
  m.frame(list);
  check(m.state() == 0x13, "turno 4: el titulo");
  run_frames(m, list, 1 + 0x708);
  check(m.state() == 0, "titulo otra vez");
  m.frame(list);
  check(m.state() == 2 && (m.players() & 0x100000) != 0, "turno 5: la demo");
}

void test_help_demo_sound() {
  // Original bug: with DEMO SOUND, the attract loop's help goes on to the selection with
  // nobody in.
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  piu::MachineConfig config;
  config.demo_sound = 1;
  m.power_on(config);
  int guard = 0;
  while (m.state() != 0x17 && guard++ < 5000) m.frame(list);
  check(m.state() == 0x17 && !host.tracks.empty() && host.tracks.back() == 3, "con DEMO SOUND la ayuda toca la pista 3");
  run_frames(m, list, 0x781);
  check(m.state() == 0xb && m.select_phase() == 1 && (m.players() & 3) == 0, "y luego entra a la seleccion sin jugadores");
  // Nobody steps: EASY after 30 s, the list's middle song after 60 s, a song nobody plays,
  // and the game ends.
  std::string trail;
  int last = -1;
  guard = 0;
  while (guard++ < 30000) {
    m.frame(list);
    if (m.state() != last) {
      last = m.state();
      trail += std::to_string(last) + " ";
    }
    if (m.state() == 0xd || m.state() == 0x13) break;
  }
  std::printf("sin jugadores: %s\n", trail.c_str());
  check(m.state() == 0xd || m.state() == 0x13, "sin jugadores, el juego vuelve a la atraccion");
}

void test_coins_and_start() {
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on(piu::MachineConfig{});
  for (int i = 0; i < 4; ++i) m.coin();
  check(host.sounds.size() == 4 && host.sounds.back() == 0, "moneda suelta: efecto 0, canal 0");
  m.coin();
  check(host.sounds.back() == 0x15, "moneda que completa un credito: efecto 0x15");
  m.frame(list);
  check(m.state() == 0x13, "con monedas, al titulo");
  m.frame(list);
  check(m.state() == 0x14, "titulo cargado");
  m.set_held(piu::input::kCenter);
  m.frame(list);
  check(m.players() == 1 && m.coins() == 0, "Start de P1 gasta el credito");
  check(host.sounds.back() == (3 | 2 << 8), "efecto 3 en el canal 2");
  run_frames(m, list, 0x3c);
  check(m.state() == 0x14, "espera 60 cuadros");
  m.frame(list);
  check(m.state() == 0xb, "a la seleccion");
}

void test_free_play() {
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  piu::MachineConfig config;
  config.coins_per_credit = 0;
  m.power_on(config);
  m.coin();
  check(host.sounds.empty(), "FREE PLAY no cuenta monedas");
  m.frame(list);
  check(m.state() == 0x13, "FREE PLAY va directo al titulo");
  m.frame(list);
  run_frames(m, list, 0x800);
  check(m.state() == 0x14, "en FREE PLAY el titulo se queda");
}

void press(piu::Machine& m, piu::DrawList& list, std::uint32_t bits) {
  m.set_held(bits);
  m.frame(list);
  m.set_held(0);
  m.frame(list);
}

void test_bookkeeping() {
  // The PREX: a credit is 5 COIN1 coins, at most 9 credits; SERVICE is a coin of its own; the
  // counters are written with the EEPROM when a game starts.
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on(piu::MachineConfig{});
  for (int i = 0; i < 60; ++i) m.coin();
  check(m.coins() == 45, "tope de 9 creditos");
  press(m, list, piu::input::kService);
  check(m.coins() == 45, "SERVICE tambien topa");
  press(m, list, piu::input::kCenter);
  int guard = 0;
  while (!(m.state() == 0xb && m.select_phase() == 2) && guard++ < 2000) m.frame(list);
  const std::vector<std::uint8_t>& e = *host.eeprom;
  const auto u32 = [&](std::size_t at) { return e[at] | e[at + 1] << 8 | e[at + 2] << 16 | e[at + 3] << 24; };
  check(u32(0x74) == 60 && u32(0x78) == 0 && u32(0x7c) == 1, "contadores al empezar");
}

void test_eeprom() {
  check(piu::settings_checksum(reinterpret_cast<const std::uint8_t*>("Wikipedia"), 9) == 0x11e60398, "Adler-32");
  // A blank part: factory values, written back with the signature.
  FakeHost host = make_host();
  piu::Machine m(host);
  check(m.power_on(), "enciende con EEPROM");
  check(host.eeprom_writes == 1 && host.eeprom->size() == 0x80, "EEPROM en blanco: se escribe");
  const std::vector<std::uint8_t>& e = *host.eeprom;
  check(e[0x64] == 'P' && e[0x65] == '5' && e[0x66] == 'R' && e[0x67] == '2', "firma P5R2");
  // GAME MODE, LEVEL, STAGE BREAK, LANGUAGE, DEMO SOUND, SHOW HELP, COIN1 (5 coins a credit)
  // and COIN2 (1 credit a coin), then the bookkeeping's counters at 0.
  const std::uint8_t factory[8] = {0, 1, 2, 0, 0, 0, 5, 1};
  check(std::equal(factory, factory + 8, e.begin() + 0x6c), "valores de fabrica");
  check(std::all_of(e.begin() + 0x74, e.begin() + 0x80, [](std::uint8_t b) { return b == 0; }), "contadores en 0");
  // A damaged checksum: factory values, not written.
  FakeHost host2 = make_host();
  host2.eeprom = e;
  (*host2.eeprom)[0x7c] = 1;  // DEMO SOUND ON without a new checksum.
  piu::Machine m2(host2);
  m2.power_on();
  check(m2.config().demo_sound == 0 && host2.eeprom_writes == 0, "suma mala: fabrica sin escribir");
}

void test_service_menu() {
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on();
  run_frames(m, list, 2);  // to the logo
  m.set_held(piu::input::kTest);
  m.frame(list);
  check(m.state() == 0x1c, "TEST en el logo: al servicio");
  m.set_held(0);
  m.frame(list);
  check(m.state() == 0x1d, "menu de servicio");
  // GAME OPTION is the 4th item: three TEST, then SERVICE.
  for (int i = 0; i < 3; ++i) press(m, list, piu::input::kTest);
  press(m, list, piu::input::kService);
  // DEMO SOUND is item 4: four TEST, then SERVICE turns it on.
  for (int i = 0; i < 4; ++i) press(m, list, piu::input::kTest);
  press(m, list, piu::input::kService);
  check(m.config().demo_sound == 1, "DEMO SOUND ON");
  check(host.eeprom_writes == 1, "sin guardar todavia");
  // SAVE AND EXIT is item 7 (no CD CORRECT).
  for (int i = 0; i < 3; ++i) press(m, list, piu::input::kTest);
  press(m, list, piu::input::kService);
  check(host.eeprom_writes == 2 && (*host.eeprom)[0x70] == 1, "SAVE AND EXIT escribe la EEPROM");
  // EXIT of the list (item 8, after DATE): TEST four more times from GAME OPTION.
  for (int i = 0; i < 4; ++i) press(m, list, piu::input::kTest);
  m.set_held(piu::input::kService);
  m.frame(list);
  m.frame(list);
  check(m.state() == 0, "EXIT vuelve al estado 0");
  m.set_held(0);
  // The next boot reads DEMO SOUND ON.
  piu::Machine again(host);
  again.power_on();
  check(again.config().demo_sound == 1, "la EEPROM conserva DEMO SOUND");
}

void test_service_coin() {
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on(piu::MachineConfig{});
  press(m, list, piu::input::kService);
  check(m.coins() == 1 && host.sounds.back() == 0, "SERVICE es una moneda");
  press(m, list, piu::input::kClear);
  check(m.coins() == 0, "CLEAR borra las monedas");
}

void test_stage_cfg() {
  const piu::StageCfg cfg = piu::parse_stage_cfg(make_host().files["stage.cfg"]);
  check(cfg.titles.size() == 2 && cfg.titles[1].id == 102 && near(cfg.titles[1].bpm, 90.5f) && cfg.titles[1].name == "Song B",
        "T: numero, bpm y titulo");
  check(cfg.songs.size() == 16 && cfg.songs[0].id == 101 && cfg.songs[0].level == 1, "S: nivel y cancion");
  check(cfg.songs[1].flag == 1 && cfg.songs[1].level == 6, "S de 12 o mas: bandera y -10");
  check(cfg.first[piu::kListEasy] == 0 && cfg.count[piu::kListEasy] == 4, "EASY: 4 (el comentario // no cuenta)");
  check(cfg.first[piu::kListRemix] == 6 && cfg.count[piu::kListRemix] == 2, "REMIX");
  check(cfg.first[piu::kListRemixCz] == 10 && cfg.count[piu::kListRemixCz] == 1, "REMIXCZ");
  check(cfg.first[piu::kListMenu] == 11 && cfg.count[piu::kListMenu] == 5 && cfg.songs[11].id == 2, "MENU hasta MODE END");
}

// From the attract loop, with a credit, to the mode carousel ready for the pads (phase 2,
// past its first 3 frames).
void to_modes(piu::Machine& m, piu::DrawList& list, bool two = false) {
  for (int i = 0; i < 10; ++i) m.coin();
  run_frames(m, list, 2);
  press(m, list, piu::input::kCenter);
  if (two) press(m, list, piu::input::kCenter << piu::input::kPlayer2Shift);
  int guard = 0;
  while (!(m.state() == 0xb && m.select_phase() == 2) && guard++ < 2000) m.frame(list);
  run_frames(m, list, 4);
}

// The same panel twice, 4 frames apart (a press restarts the frame count, and the pads are
// read from its 4th frame).
void twice(piu::Machine& m, piu::DrawList& list, std::uint32_t bits) {
  press(m, list, bits);
  run_frames(m, list, 3);
  press(m, list, bits);
}

void run_to_phase(piu::Machine& m, piu::DrawList& list, int phase) {
  int guard = 0;
  while (!(m.state() == 0xb && m.select_phase() == phase) && guard++ < 2000) m.frame(list);
  run_frames(m, list, 4);
}

void test_selection() {
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on(piu::MachineConfig{});
  for (int i = 0; i < 5; ++i) m.coin();
  run_frames(m, list, 2);
  press(m, list, piu::input::kCenter);
  int guard = 0;
  while (m.state() != 0xb && guard++ < 200) m.frame(list);
  check(m.state() == 0xb, "a la seleccion");
  // The PREX loads the mode screen on the frame it enters the selection.
  check(!host.tracks.empty() && host.tracks.back() == 2, "la seleccion toca la pista 2");
  check(m.select_phase() == 1, "fase 1");
  run_frames(m, list, 48);
  check(m.select_phase() == 1, "la fase 1 dura 48 cuadros");
  m.frame(list);
  check(m.select_phase() == 2, "luego el carrusel de modos");
  run_frames(m, list, 4);
  // The carousel starts on EASY: center twice.
  twice(m, list, piu::input::kCenter);
  check((m.players() & 0x110) == 0x110, "centro dos veces: EASY (0x110)");
  // The confirmation, then the codes' effect 3 for the center stepped on that frame.
  check(host.sounds.size() >= 2 && host.sounds[host.sounds.size() - 2] == (4 | 3 << 8) &&
            host.sounds.back() == (3 | 2 << 8),
        "efecto 4 en el canal 3");
  // Phase 3: 097.dat for 30 frames; phase 8 holds the screen 120 frames and loads; 9 waits
  // 30 frames; then the list (10).
  // (The press of the choice already ran one frame of phase 3.)
  const auto frames_in = [&](int phase) {
    int n = 0;
    while (m.select_phase() == phase && n < 1000) m.frame(list), ++n;
    return n;
  };
  check(frames_in(3) == 29, "fase 3: 30 cuadros");
  check(frames_in(8) == 121, "fase 8: 2 s y la carga");
  check(frames_in(9) == 31, "fase 9: 30 cuadros y el paso");
  check(m.select_phase() == 10, "la lista");
  run_frames(m, list, 4);
  press(m, list, piu::input::kDownRight);  // 102 in the middle
  run_frames(m, list, 4);
  press(m, list, piu::input::kCenter);
  run_frames(m, list, 30);
  check(host.tracks.back() == 1000 + 102, "vista previa: D102");
  press(m, list, piu::input::kCenter);
  m.frame(list);  // phase 11
  check(m.state() == 1, "arranque de la cancion");
  // 1,200 ticks from phase 11 (phases 10 and 11 both restart the clock).
  run_frames(m, list, 298);
  check(m.state() == 1, "aun cargando");
  m.frame(list);
  check(m.state() == 2, "el juego empieza a los 5 s");
  m.frame(list);
  check(host.tracks.back() == 102, "toca 102.AUD, no la pista del chart");
  // Row 8 at 120 bpm and 2 rows a beat: beat 4, 2 s, 120 frames.
  run_frames(m, list, 118);
  press(m, list, piu::input::kDownLeft);
  check(m.player(0).counts[0] == 1 && m.player(0).score == 1000, "PERFECT en la fila 8");
  guard = 0;
  while (m.state() == 2 && guard++ < 1000) m.frame(list);
  check(m.player(0).counts[4] == 1, "la fila 10 sin pisar es MISS");
  check(m.state() == 0 && m.stage() == 0, "razon 0.015 < 0.6: fracaso y fin del juego");
}

void test_demo() {
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on(piu::MachineConfig{});
  // Turns 0 logo, 1 title, 2 help, 3 logo, 4 title, 5 demo.
  int guard = 0;
  while (m.state() != 2 && guard++ < 20000) m.frame(list);
  check(m.state() == 2 && (m.players() & 0x100000) != 0, "turno 5: la demo con 101_e2");
  check(host.tracks.empty() || host.tracks.back() != 101, "la demo sin DEMO SOUND no toca la pista");
  guard = 0;
  while (m.state() == 2 && guard++ < 3000) m.frame(list);
  check(m.player(0).counts[0] + m.player(0).counts[1] + m.player(0).counts[2] == 1, "la demo califica al azar");
}

void test_codes() {
  // Speed codes of three panels: UL UL UL raises it (1, 2, 4, 8, at random, 1), UR UR UR
  // lowers it (8, 4, 2, 1, at random, and from random to 4, as the binary does).
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on(piu::MachineConfig{});
  to_modes(m, list);
  for (int i = 0; i < 3; ++i) press(m, list, piu::input::kUpLeft);
  check(std::find(host.sounds.begin(), host.sounds.end(), 2 | 1 << 8) != host.sounds.end(),
        "codigo reconocido: efecto 2, canal 1");
  check(host.sounds.back() == (3 | 2 << 8), "cada panel: efecto 3, canal 2");
  check(m.modifiers(0) == 2, "UL UL UL: velocidad 2");
  for (int i = 0; i < 3; ++i) press(m, list, piu::input::kUpRight);
  check(m.modifiers(0) == 0, "UR UR UR: velocidad 1");
  for (int i = 0; i < 3; ++i) press(m, list, piu::input::kUpRight);
  check(m.modifiers(0) == 0x200, "UR UR UR desde 1: al azar");
  for (int i = 0; i < 3; ++i) press(m, list, piu::input::kUpRight);
  check(m.modifiers(0) == 4, "UR UR UR desde al azar: 4 (el binario)");
  // Five panels: UL UL UR UR C toggles VANISH; DL DR DL DR DL clears everything.
  for (std::uint32_t b : {8u, 8u, 0x10u, 0x10u, 4u}) press(m, list, b);
  check(m.modifiers(0) == (4 | 0x10), "VANISH");
  for (std::uint32_t b : {1u, 2u, 1u, 2u, 1u}) press(m, list, b);
  check(m.modifiers(0) == 0, "todo fuera");
}

void test_menu_row() {
  // The carousel: EASY, HARD, DOUBLE, CRAZY, round both ways; CRAZY plays chart 3.
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on(piu::MachineConfig{});
  to_modes(m, list);
  press(m, list, piu::input::kDownLeft);  // round to CRAZY
  run_frames(m, list, 4);
  twice(m, list, piu::input::kCenter);
  check((m.players() & (piu::kModeCrazy | 0x10)) == (piu::kModeCrazy | 0x10), "abajo-izq desde EASY: CRAZY");
  run_to_phase(m, list, 10);
  twice(m, list, piu::input::kCenter);
  m.frame(list);
  check(m.state() == 1, "CRAZY: 205_h3 arranca");
  FakeHost host2 = make_host();
  piu::Machine m2(host2);
  m2.power_on(piu::MachineConfig{});
  to_modes(m2, list);
  press(m2, list, piu::input::kDownRight);
  run_frames(m2, list, 4);
  twice(m2, list, piu::input::kCenter);
  check((m2.players() & 0x210) == 0x210, "abajo-der desde EASY: HARD");
  FakeHost host3 = make_host();
  piu::Machine m3(host3);
  m3.power_on(piu::MachineConfig{});
  to_modes(m3, list);
  int guard = 0;
  while (m3.select_phase() == 2 && guard++ < 3000) m3.frame(list);
  check((m3.players() & 0x110) == 0x110, "30 s sin pisar: EASY");
}

void test_menu_double_battle() {
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on(piu::MachineConfig{});
  to_modes(m, list);
  for (int i = 0; i < 2; ++i) {
    press(m, list, piu::input::kDownRight);
    run_frames(m, list, 4);
  }
  twice(m, list, piu::input::kCenter);
  check((m.players() & 0x20) != 0 && (m.players() & 0x40) == 0, "un jugador: el tercer lugar es DOUBLE");
  FakeHost host2 = make_host();
  piu::Machine m2(host2);
  m2.power_on(piu::MachineConfig{});
  to_modes(m2, list, true);
  check((m2.players() & 3) == 3, "dos jugadores");
  for (int i = 0; i < 2; ++i) {
    press(m2, list, piu::input::kDownRight);
    run_frames(m2, list, 4);
  }
  twice(m2, list, piu::input::kCenter);
  check((m2.players() & 0x40) != 0 && (m2.players() & 0x20) == 0, "dos jugadores: el tercer lugar es BATTLE");
  run_frames(m2, list, 30);
  check((m2.players() & 0x1000) != 0, "BATTLE marca 0x1000");
  run_to_phase(m2, list, 10);
  twice(m2, list, piu::input::kCenter);
  m2.frame(list);
  check(m2.state() == 1, "BATTLE: la lista de HARD, 101_h1");
}

void test_list_moves() {
  // The list goes round by one; the preview is AUDIO\\D<song>.AUD, after 30 frames on a
  // song marked with the center.
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on(piu::MachineConfig{});
  to_modes(m, list);
  twice(m, list, piu::input::kCenter);
  run_to_phase(m, list, 10);
  press(m, list, piu::input::kDownLeft);  // round to 104
  run_frames(m, list, 30);
  check(host.tracks.back() == -1, "moverse no toca vista previa");
  press(m, list, piu::input::kCenter);
  run_frames(m, list, 30);
  check(host.tracks.back() == 1000 + 104, "la lista da la vuelta: 104");
  press(m, list, piu::input::kCenter);
  m.frame(list);
  check(m.state() == 1, "104_e1 arranca");
}

void test_songs_stay() {
  // The Premiere takes no played song out of the list: the 2nd stage starts on 101 again.
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on(piu::MachineConfig{});
  m.set_auto_play(true);
  to_modes(m, list);
  twice(m, list, piu::input::kCenter);
  run_to_phase(m, list, 10);
  twice(m, list, piu::input::kCenter);
  int guard = 0;
  while (m.state() != 0xb && guard++ < 3000) m.frame(list);
  check(m.stage() == 1, "segunda etapa");
  run_to_phase(m, list, 10);
  press(m, list, piu::input::kCenter);
  run_frames(m, list, 30);
  check(host.tracks.back() == 1000 + 101, "101 sigue en la lista");
}

void test_list_timeout() {
  // 60 seconds on the list choose the song in the middle.
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on(piu::MachineConfig{});
  to_modes(m, list);
  twice(m, list, piu::input::kCenter);
  run_to_phase(m, list, 10);
  int guard = 0;
  while (m.state() == 0xb && guard++ < 4000) m.frame(list);
  check(m.state() == 1 && guard > 3500, "60 s: arranca la del medio");
}

void test_load_pictures() {
  // The PREX: stage 1 always shows LOAD4 (the Premiere showed LOAD1 up to 27 December 2000).
  FakeHost host = make_host();
  piu::Pixels screen = picture(640, 480);
  for (const char* name : {"png/title/load1", "png/title/load4", "png/title/t101"}) host.pictures[name] = screen;
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on(piu::MachineConfig{});
  m.set_auto_play(true);
  to_modes(m, list);
  twice(m, list, piu::input::kCenter);
  run_to_phase(m, list, 10);
  twice(m, list, piu::input::kCenter);
  int guard = 0;
  while (m.state() != 0xb && guard++ < 3000) m.frame(list);
  check(m.stage() == 1 && m.state() == 0xb, "segunda etapa");
  const std::size_t before = host.uploads;
  m.frame(list);
  check(host.uploads == before + 1 && host.last_upload == "png/title/load4", "segunda etapa: LOAD4");
  // The picture stays 4 s (240 frames) before the list.
  run_frames(m, list, 239);
  check(m.select_phase() == 8, "LOAD: 4 s en pantalla");
  m.frame(list);
  check(m.select_phase() == 9, "LOAD: luego la lista");
}

void test_timed_clock() {
  // The song's clock follows the music: with the music 2 s in at the press, row 8 (beat 4
  // at 120 bpm) is a PERFECT.
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on(piu::MachineConfig{});
  to_modes(m, list);
  twice(m, list, piu::input::kCenter);
  run_to_phase(m, list, 10);
  press(m, list, piu::input::kDownRight);
  run_frames(m, list, 4);
  press(m, list, piu::input::kCenter);
  run_frames(m, list, 30);
  press(m, list, piu::input::kCenter);
  int guard = 0;
  while (m.state() != 2 && guard++ < 400) m.frame(list);
  check(m.state() == 2, "a jugar con reloj de musica");
  double now = 10000.0;
  const double start = now;
  bool pressed = false;
  for (int f = 0; f < 200 && m.state() == 2; ++f) {
    now += 1000.0 / 60.0;
    const double song = now - start;
    const bool press_now = !pressed && song >= 2000.0;
    m.set_held(press_now ? piu::input::kDownLeft : 0);
    m.set_time(now, true, song, now - 4.0);
    m.frame(list);
    if (press_now) pressed = true;
  }
  check(m.player(0).counts[0] == 1, "con el reloj de la musica: PERFECT");
}

void test_auto_play() {
  // Port option: with nobody stepping, every arrow of the song is a PERFECT.
  FakeHost host = make_host();
  piu::Machine m(host);
  piu::DrawList list;
  m.power_on(piu::MachineConfig{});
  m.set_auto_play(true);
  to_modes(m, list);
  twice(m, list, piu::input::kCenter);
  run_to_phase(m, list, 10);
  press(m, list, piu::input::kDownRight);
  run_frames(m, list, 4);
  press(m, list, piu::input::kCenter);
  run_frames(m, list, 30);
  press(m, list, piu::input::kCenter);
  int guard = 0;
  while (m.state() != 2 && guard++ < 400) m.frame(list);
  check(m.state() == 2, "AUTO PLAY: a jugar");
  guard = 0;
  while (m.state() == 2 && guard++ < 2000) m.frame(list);
  const auto& c = m.player(0).counts;
  check(c[0] >= 2 && c[1] == 0 && c[2] == 0 && c[3] == 0 && c[4] == 0, "AUTO PLAY: todas en PERFECT");
  check(m.state() == 4 || m.state() == 5, "AUTO PLAY: la cancion pasa a resultados");
}

void test_bezel_window() {
  // A 40x30 frame, opaque, with a see-through window from (8, 5) to (32, 25) and a soft edge.
  piu::RgbaImage image;
  image.width = 40;
  image.height = 30;
  image.pixels.assign(40 * 30 * 4, 0);
  for (int y = 0; y < 30; ++y) {
    for (int x = 0; x < 40; ++x) {
      const bool inside = x >= 8 && x < 32 && y >= 5 && y < 25;
      const bool edge = inside && (x == 8 || y == 5);
      image.pixels[static_cast<std::size_t>((y * 40 + x) * 4 + 3)] = inside ? (edge ? 120 : 0) : 255;
    }
  }
  const auto hole = piu::find_bezel_hole(image);
  check(hole && std::fabs(hole->left - 8.0f / 40.0f) < 1e-6f && std::fabs(hole->right - 32.0f / 40.0f) < 1e-6f,
        "the bezel's window goes from x 8 to 32");
  check(hole && std::fabs(hole->top - 5.0f / 30.0f) < 1e-6f && std::fabs(hole->bottom - 25.0f / 30.0f) < 1e-6f,
        "the bezel's window goes from y 5 to 25");
  // An opaque middle has no window: the CRT then has black bars.
  for (std::size_t i = 3; i < image.pixels.size(); i += 4) image.pixels[i] = 255;
  check(!piu::find_bezel_hole(image).has_value(), "no window, no bezel");
  // A damaged PNG gives nothing.
  const std::uint8_t junk[8] = {0x89, 'P', 'N', 'G', 0, 0, 0, 0};
  check(!piu::decode_png(junk, sizeof junk).has_value(), "rejects a damaged PNG");
}

}  // namespace

int main() {
  test_auto_play();
  test_timed_clock();
  test_demo();
  test_codes();
  test_menu_row();
  test_menu_double_battle();
  test_list_moves();
  test_songs_stay();
  test_list_timeout();
  test_load_pictures();
  test_stage_cfg();
  test_selection();
  test_eeprom();
  test_bookkeeping();
  test_service_menu();
  test_service_coin();
  test_gl2d();
  test_sheet_edges();
  test_intro_screen();
  test_ui_text_and_sp2();
  test_bga_alpha_and_truncation();
  test_attract_loop();
  test_help_demo_sound();
  test_coins_and_start();
  test_free_play();
  test_bezel_window();
  if (failures != 0) {
    std::printf("%d fallas\n", failures);
    return EXIT_FAILURE;
  }
  std::printf("core_test: todo bien\n");
  return EXIT_SUCCESS;
}
