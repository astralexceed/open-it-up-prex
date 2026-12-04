// The list of extraction tasks, run one file at a time.

#include "extractor/extractor.h"

#include "extractor/extra_formats.h"
#include "extractor/se_formats.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>

namespace piu::extract {
namespace {

constexpr double kAudioWeightPerByte = 1.0 / 400000.0;

// Lower case, and safe as a file name everywhere: a byte that is not printable ASCII or that
// a file system refuses becomes %XX. Two notes in the 3D BGAs taken from EXTRA (908 and 919)
// have Korean names in EUC-KR, which macOS does not accept as a file name; nothing reads them.
std::string lower(const std::string& text) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  std::string out;
  out.reserve(text.size());
  for (const char ch : text) {
    const auto c = static_cast<unsigned char>(ch);
    if (c < 0x20 || c > 0x7e || std::strchr("\\/:*?\"<>|", c) != nullptr) {
      out += '%';
      out += kHex[c >> 4];
      out += kHex[c & 15];
    } else {
      out += static_cast<char>(std::tolower(c));
    }
  }
  return out;
}

std::string stem_of(const std::string& name) {
  const std::size_t dot = name.rfind('.');
  return lower(dot == std::string::npos ? name : name.substr(0, dot));
}

bool has_suffix(const std::string& name, const char* suffix) {
  const std::string lowered = lower(name);
  const std::string wanted = suffix;
  return lowered.size() >= wanted.size() && lowered.compare(lowered.size() - wanted.size(), wanted.size(), wanted) == 0;
}

bool is_ptx(const std::uint8_t* data, std::size_t size) { return size >= 16 && std::memcmp(data, "PTX\0", 4) == 0; }

Bytes to_bytes(const std::string& text) { return Bytes(text.begin(), text.end()); }

}  // namespace

bool Extractor::fail(const std::string& message) {
  error_ = message;
  return false;
}

void Extractor::add_task(double weight, std::function<bool(OutputFile&)> run) {
  total_weight_ += weight;
  tasks_.push_back({weight, std::move(run)});
}

bool Extractor::open(std::unique_ptr<ByteSource> source) {
  if (!cd_.open(std::move(source), error_)) return false;
  return prepare();
}

// Library layout (The PREX):
//   stage.cfg, piu.bin
//   png/<res>/<stem>.png      textures inside Piu/BGA/<res>.DAT (RES v2 or F2's container)
//   png/title/<stem>.png      Piu/TITLE/*.PNZ (encrypted 640x480 PNGs)
//   spr/<res>/<name>          .SPR and .SP2 inside each RES .DAT, as they are
//   bga/<res>.json            the 2D BGA inside each RES .DAT
//   f2/<res>/<name>.f2        the rest of F2's containers as they are: the 3D BGAs of the songs
//                             taken from EXTRA (901 to 922): models (.tc), image lists (.ifl)
//                             and scene (main.vsl)
//   charts/<stem>.json        Piu/STEP/*.NOT, "pump 5.0" (format 5, with held notes) or the
//                             Premiere's format
//   mp3/<stem>.mp3            Piu/AUDIO/*.AUD (encrypted MP3): nnn = song, dnnn = preview
// The PREX keeps one copy of its data in Piu itself, as the Premiere. The songs taken from
// EXTRA tell its disc from the Premiere's: the title of the first one, 901, must decrypt
// with the key of this program.
bool Extractor::prepare() {
  const auto copy_file = [this](const std::string& path, const std::string& name, double weight) {
    add_task(weight, [this, path, name](OutputFile& out) {
      auto file = cd_.read_file(path);
      if (!file) return fail("wrong-disc");
      out = {name, std::move(*file)};
      return true;
    });
  };
  const std::string data = "Piu";
  if (cd_.list(data + "/BGA").empty() || !cd_.read_file(data + "/BGA/097.DAT")) return fail("wrong-disc");

  // The key of the .AUD and .PNZ files lives in the game's program: none ships with this one.
  auto exe = cd_.read_file("Piu/PIU.EXE");
  if (!exe) return fail("wrong-disc");
  const auto key = se_key(*exe);
  if (!key) return fail("wrong-disc");
  key_ = *key;
  // With another game's program the key is not the PREX's, and the title does not decrypt.
  auto first_extra = cd_.read_file(data + "/TITLE/T901.PNZ");
  if (!first_extra || !se_decrypt(*first_extra, key_)) return fail("wrong-disc");

  copy_file("Piu/STAGE.CFG", "stage.cfg", 1.0);
  copy_file("Piu/PIU.BIN", "piu.bin", 1.0);

  bool any_res = false;
  std::vector<std::string> res_files;
  for (const IsoEntry& container : cd_.list(data + "/BGA")) {
    if (has_suffix(container.name, ".dat")) res_files.push_back("BGA/" + container.name);
  }
  for (const std::string& path : res_files) {
    const IsoEntry container{path.substr(path.find('/') + 1), 0, 0, false};
    auto bytes = cd_.read_file(data + "/" + path);
    if (!bytes) return fail("read-failed");
    auto shared = std::make_shared<Bytes>(std::move(*bytes));
    const std::string res = stem_of(container.name);
    if (const auto f2 = parse_f2(*shared)) {
      // F2's container: PNG textures decoded like the others, every other file kept as is.
      // A .bmp becomes a PNG of the same stem too: the game's loader first tries the
      // name with .png, then reads the .bmp; in EXTRA only its Repeatorment Remix had them,
      // and The PREX does not carry that song.
      containers_.push_back(shared);
      any_res = true;
      std::vector<std::string> png_stems;
      for (const ResEntry& entry : *f2) {
        if (has_suffix(entry.name, ".png")) png_stems.push_back(stem_of(entry.name));
      }
      for (const ResEntry& entry : *f2) {
        if (has_suffix(entry.name, ".bmp")) {
          if (std::find(png_stems.begin(), png_stems.end(), stem_of(entry.name)) != png_stems.end()) continue;
          add_task(1.0, [this, shared, entry, res](OutputFile& out) {
            const auto image = decode_f2_bmp(shared->data() + entry.offset, entry.size);
            if (!image) return fail("damaged");
            out = {"png/" + res + "/" + stem_of(entry.name) + ".png", encode_png(image->width, image->height, image->channels, image->pixels)};
            return true;
          });
        } else if (has_suffix(entry.name, ".png")) {
          add_task(1.0, [this, shared, entry, res](OutputFile& out) {
            const auto image = decode_png(shared->data() + entry.offset, entry.size);
            if (!image) return fail("damaged");
            out = {"png/" + res + "/" + stem_of(entry.name) + ".png", encode_png(image->width, image->height, image->channels, image->pixels)};
            return true;
          });
        } else {
          add_task(0.1, [shared, entry, res](OutputFile& out) {
            const auto begin = shared->begin() + static_cast<std::ptrdiff_t>(entry.offset);
            // Named <name>.f2: the library finds files by stem, and tea00.tc and tea00.ifl share one.
            out = {"f2/" + res + "/" + lower(entry.name) + ".f2", Bytes(begin, begin + static_cast<std::ptrdiff_t>(entry.size))};
            return true;
          });
        }
      }
      continue;
    }
    const auto entries = parse_res(*shared);
    if (!entries) return fail("damaged");
    any_res = true;
    containers_.push_back(shared);
    for (const ResEntry& entry : *entries) {
      const std::uint8_t* raw = shared->data() + entry.offset;
      if (has_suffix(entry.name, ".bga")) {
        add_task(0.3, [this, shared, entry, res](OutputFile& out) {
          const Bytes file(shared->begin() + static_cast<std::ptrdiff_t>(entry.offset),
                           shared->begin() + static_cast<std::ptrdiff_t>(entry.offset + entry.size));
          const std::string json = bga_to_json(file, entry.name);
          if (json.empty()) return fail("damaged");
          out = {"bga/" + res + ".json", to_bytes(json)};
          return true;
        });
      } else if (has_suffix(entry.name, ".spr") || has_suffix(entry.name, ".sp2")) {
        add_task(0.1, [shared, entry, res](OutputFile& out) {
          const auto begin = shared->begin() + static_cast<std::ptrdiff_t>(entry.offset);
          out = {"spr/" + res + "/" + lower(entry.name), Bytes(begin, begin + static_cast<std::ptrdiff_t>(entry.size))};
          return true;
        });
      } else if (has_suffix(entry.name, ".ptx") || has_suffix(entry.name, ".png")) {
        const bool png = has_suffix(entry.name, ".png");
        if (!png && !is_ptx(raw, entry.size)) return fail("damaged");
        add_task(1.0, [this, shared, entry, res, png](OutputFile& out) {
          const std::uint8_t* bytes = shared->data() + entry.offset;
          const auto image = png ? decode_png(bytes, entry.size) : decode_ptx(bytes, entry.size);
          if (!image) return fail("damaged");
          out = {"png/" + res + "/" + stem_of(entry.name) + ".png", encode_png(image->width, image->height, image->channels, image->pixels)};
          return true;
        });
      }
    }
  }
  if (!any_res) return fail("wrong-disc");

  for (const IsoEntry& entry : cd_.list(data + "/TITLE")) {
    if (!has_suffix(entry.name, ".pnz")) continue;
    add_task(1.0, [this, entry, data](OutputFile& out) {
      auto file = cd_.read_file(data + "/TITLE/" + entry.name);
      if (!file) return fail("read-failed");
      const auto plain = se_decrypt(*file, key_);
      if (!plain) return fail("damaged");
      const auto image = decode_png(plain->data(), plain->size());
      if (!image) return fail("damaged");
      out = {"png/title/" + stem_of(entry.name) + ".png", encode_png(image->width, image->height, image->channels, image->pixels)};
      return true;
    });
  }

  bool any_chart = false;
  for (const IsoEntry& entry : cd_.list(data + "/STEP")) {
    if (!has_suffix(entry.name, ".not")) continue;
    any_chart = true;
    add_task(0.3, [this, entry, data](OutputFile& out) {
      auto file = cd_.read_file(data + "/STEP/" + entry.name);
      if (!file) return fail("read-failed");
      const std::string json = is_not5(*file) ? not5_to_json(*file, entry.name) : not_to_json(*file, entry.name);
      if (json.empty()) return fail("damaged");
      out = {"charts/" + stem_of(entry.name) + ".json", to_bytes(json)};
      return true;
    });
  }
  if (!any_chart) return fail("wrong-disc");

  bool any_audio = false;
  for (const IsoEntry& entry : cd_.list(data + "/AUDIO")) {
    if (!has_suffix(entry.name, ".aud")) continue;
    any_audio = true;
    add_task(entry.size * kAudioWeightPerByte, [this, entry, data](OutputFile& out) {
      auto file = cd_.read_file(data + "/AUDIO/" + entry.name);
      if (!file) return fail("read-failed");
      auto plain = se_decrypt(*file, key_);
      if (!plain) return fail("damaged");
      out = {"mp3/" + stem_of(entry.name) + ".mp3", std::move(*plain)};
      return true;
    });
  }
  if (!any_audio) return fail("wrong-disc");

  return true;
}

bool Extractor::next(OutputFile& out) {
  if (!error_.empty() || index_ >= tasks_.size()) return false;
  Task& task = tasks_[index_];
  if (!task.run(out)) return false;
  done_weight_ += task.weight;
  ++index_;
  return true;
}

}  // namespace piu::extract
