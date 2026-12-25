// What the overlay shows and changes: one game's settings.ini, through Ounce2NX's own settings
// code (o2n/config.h, o2n/settings_model.h), so a choice means the same as in the settings app.
// No console calls here: tests/test_model.cpp runs it on a computer.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

extern "C" {
#include "o2n/config.h"
#include "o2n/settings_model.h"
}

struct Row {
    enum Kind { Render, Upscale, Fps, Dynamic, Floor, Texture, Option, RamCompression, GlitchCapture };
    Kind kind;
    uint32_t option = 0; // Option: index into Model::rows
    std::string title;
};

class Model {
  public:
    // The folder under root (".../games") whose game.ini has this title id, "" when there is none.
    static std::string find(const std::string& root, uint64_t titleId);
    // False when the folder has no readable game.ini.
    bool load(const std::string& dir);

    bool perMode() const { return perMode_; }
    uint32_t mode() const { return mode_; }
    void setMode(uint32_t mode);

    const std::vector<Row>& list() const { return list_; }
    uint32_t choices(const Row& r) const;
    uint32_t choice(const Row& r) const;
    std::string value(const Row& r, uint32_t choice) const;
    // The note the settings app would show with this choice made; nothing changes.
    std::string note(const Row& r, uint32_t choice) const;
    // Whether the running game takes this choice at once (the runtime with live settings, build of
    // 2026-12-24 or later), or at its next start.
    bool live(const Row& r, uint32_t choice) const;
    // Makes the choice and saves. False (settings as before) when it cannot be stored.
    bool set(const Row& r, uint32_t choice);
    const std::string& error() const { return error_; }

  private:
    std::unique_ptr<O2nGameInfo> gi_;
    std::unique_ptr<O2nConfig> cfg_, view_;
    std::vector<O2nOptionRow> rows_;
    std::vector<Row> list_;
    std::string path_, error_;
    bool perMode_ = false;
    uint32_t mode_ = O2N_MODE_HANDHELD;

    static bool perModeRow(const Row& r) { return r.kind != Row::RamCompression && r.kind != Row::GlitchCapture; }
    O2nConfig* target(const Row& r) const { return perMode_ && perModeRow(r) ? view_.get() : cfg_.get(); }
    uint32_t get(const O2nConfig* c, const Row& r) const;
    bool put(O2nConfig* c, const Row& r, uint32_t choice) const;
    void sync();
    bool save();
};
