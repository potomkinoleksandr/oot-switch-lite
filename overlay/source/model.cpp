#include "model.hpp"

extern "C" {
#include "o2n/modeplan.h"
#include "o2n/upscale.h"
}

#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>

namespace {

bool exists(const std::string& p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0;
}

bool readAll(const std::string& p, std::string& out)
{
    FILE* f = std::fopen(p.c_str(), "rb");
    if (!f) {
        return false;
    }
    out.clear();
    char b[1024];
    size_t n;
    while ((n = std::fread(b, 1, sizeof(b), f)) > 0) {
        out.append(b, n);
    }
    bool ok = !std::ferror(f);
    std::fclose(f);
    return ok;
}

} // namespace

std::string Model::find(const std::string& root, uint64_t titleId)
{
    std::string found;
    DIR* d = opendir(root.c_str());
    if (!d) {
        return found;
    }
    auto gi = std::make_unique<O2nGameInfo>();
    while (dirent* e = readdir(d)) {
        if (e->d_name[0] == '.') {
            continue;
        }
        std::string dir = root + "/" + e->d_name;
        std::string ini = dir + "/" O2N_GAME_INFO_NAME;
        if (exists(ini) && o2n_game_info_load(gi.get(), ini.c_str()) && gi->title_id == titleId) {
            found = dir;
            break;
        }
    }
    closedir(d);
    return found;
}

bool Model::load(const std::string& dir)
{
    gi_ = std::make_unique<O2nGameInfo>();
    cfg_ = std::make_unique<O2nConfig>();
    view_ = std::make_unique<O2nConfig>();
    list_.clear();
    rows_.clear();
    error_.clear();
    path_ = dir + "/" O2N_SETTINGS_NAME;
    if (!o2n_game_info_load(gi_.get(), (dir + "/" O2N_GAME_INFO_NAME).c_str())) {
        error_ = "game.ini is missing";
        return false;
    }
    // A save cut short after the old file went: the new one is whole.
    if (!exists(path_) && exists(path_ + ".new")) {
        std::rename((path_ + ".new").c_str(), path_.c_str());
    }
    // A file that is there but cannot be read must not be taken for "no settings yet": the next
    // save would write the defaults over it.
    std::string text;
    if (exists(path_) && !readAll(path_, text)) {
        error_ = "settings.ini can't be read";
        return false;
    }
    // As the settings app loads them (src/settings/game_tab.cpp).
    o2n_config_load(cfg_.get(), path_.c_str());
    o2n_config_game_defaults(cfg_.get(), gi_.get());
    o2n_config_prune_options(cfg_.get(), gi_.get());
    perMode_ = o2n_per_mode_on(cfg_.get());
    sync();

    rows_.resize(O2N_OPTION_MAX);
    rows_.resize(o2n_option_rows(gi_.get(), rows_.data(), O2N_OPTION_MAX));
    bool sized = o2n_graphics_rows(gi_.get());
    auto add = [this](Row::Kind k, const char* t) { list_.push_back({k, 0, t}); };
    if (sized) {
        add(Row::Render, "Render resolution");
    }
    // Also in a game whose size the runtime does not set (Zelda): it still stretches that game's
    // 960x540 picture to the screen, with the upscaler chosen here.
    if (sized || !gi_->upscale_group[0]) {
        add(Row::Upscale, "Upscaling");
    }
    add(Row::Fps, "FPS limit");
    if (sized && o2n_dynamic_rows(gi_.get())) {
        add(Row::Dynamic, "Dynamic resolution");
        add(Row::Floor, "Lowest resolution");
    }
    add(Row::Texture, "Texture size");
    for (uint32_t i = 0; i < rows_.size(); i++) {
        char t[96];
        o2n_option_row_title(gi_.get(), &rows_[i], t, sizeof(t));
        list_.push_back({Row::Option, i, t});
    }
    add(Row::RamCompression, "RAM compression");
    add(Row::GlitchCapture, "Glitch capture");
    return true;
}

void Model::sync()
{
    if (perMode_) {
        o2n_mode_view(gi_.get(), cfg_.get(), mode_, view_.get());
    }
}

void Model::setMode(uint32_t mode)
{
    mode_ = mode;
    sync();
}

uint32_t Model::choices(const Row& r) const
{
    switch (r.kind) {
    case Row::Render: return o2n_floor_choices(gi_.get()) + 1;
    case Row::Upscale: return o2n_upscale_choices(gi_.get());
    case Row::Fps: return o2n_fps_choice_count(gi_.get());
    case Row::Floor: return o2n_floor_choices(gi_.get());
    case Row::Texture: return o2n_texture_choices();
    case Row::Option: return o2n_option_row_choices(&rows_[r.option]);
    default: return 2;
    }
}

uint32_t Model::get(const O2nConfig* c, const Row& r) const
{
    const O2nGameInfo* gi = gi_.get();
    switch (r.kind) {
    case Row::Render: return o2n_render_choice(gi, c);
    case Row::Upscale: return o2n_upscale_choice(gi, c);
    case Row::Fps: return o2n_fps_choice_index(gi, c->fps_limit);
    case Row::Dynamic: return c->dynamic;
    case Row::Floor: return o2n_floor_choice(gi, c);
    case Row::Texture: return o2n_texture_choice(c);
    case Row::Option: return (uint32_t)o2n_option_row_choice(gi, c, &rows_[r.option]);
    case Row::RamCompression: return c->ram_compression;
    case Row::GlitchCapture: return c->draw_dump_sticks;
    }
    return 0;
}

bool Model::put(O2nConfig* c, const Row& r, uint32_t n) const
{
    const O2nGameInfo* gi = gi_.get();
    switch (r.kind) {
    case Row::Render: o2n_render_set(gi, c, n); break;
    case Row::Upscale: o2n_upscale_set(gi, c, n); break;
    case Row::Fps: c->fps_limit = o2n_fps_choice_value(gi, n); break;
    case Row::Dynamic: c->dynamic = n != 0; break;
    case Row::Floor: o2n_floor_set(gi, c, n); break;
    case Row::Texture: o2n_texture_set(c, n); break;
    case Row::Option: return o2n_option_row_set(gi, c, &rows_[r.option], (int)n);
    case Row::RamCompression: c->ram_compression = n != 0; break;
    case Row::GlitchCapture: c->draw_dump_sticks = n != 0; break;
    }
    return true;
}

uint32_t Model::choice(const Row& r) const { return get(target(r), r); }

std::string Model::value(const Row& r, uint32_t n) const
{
    char t[96] = "";
    switch (r.kind) {
    case Row::Render: o2n_size_text(gi_.get(), n, t, sizeof(t)); break;
    case Row::Floor: o2n_size_text(gi_.get(), n + 1, t, sizeof(t)); break;
    case Row::Upscale: o2n_upscale_value(gi_.get(), n, t, sizeof(t)); break;
    case Row::Texture: o2n_texture_value(n, t, sizeof(t)); break;
    case Row::Option: o2n_option_row_value(gi_.get(), target(r), &rows_[r.option], (int)n, t, sizeof(t)); break;
    case Row::Fps: {
        uint32_t v = o2n_fps_choice_value(gi_.get(), n);
        v ? std::snprintf(t, sizeof(t), "%u", (unsigned)v) : std::snprintf(t, sizeof(t), "Off");
        break;
    }
    default: std::snprintf(t, sizeof(t), "%s", n ? "On" : "Off");
    }
    return t;
}

std::string Model::note(const Row& r, uint32_t n) const
{
    auto c = std::make_unique<O2nConfig>(*target(r));
    put(c.get(), r, n);
    const O2nGameInfo* gi = gi_.get();
    char t[256] = "";
    switch (r.kind) {
    case Row::Render: o2n_render_note(gi, c.get(), t, sizeof(t)); break;
    case Row::Upscale: o2n_upscale_note(gi, c.get(), t, sizeof(t)); break;
    case Row::Fps: return o2n_fps_note(gi, c.get());
    case Row::Dynamic: o2n_dynamic_note(gi, c.get(), t, sizeof(t)); break;
    case Row::Floor: o2n_floor_note(gi, c.get(), t, sizeof(t)); break;
    case Row::Texture: o2n_texture_note(c.get(), t, sizeof(t)); break;
    case Row::Option: o2n_option_row_note(gi, c.get(), &rows_[r.option], t, sizeof(t)); break;
    case Row::RamCompression: return "More free memory, short pauses";
    case Row::GlitchCapture: return "Press both sticks at a glitch to save those frames";
    }
    return t;
}

bool Model::live(const Row& r, uint32_t) const
{
    switch (r.kind) {
    case Row::Fps: return o2n_mode_fps_live(gi_.get());
    case Row::Option: return o2n_option_live(gi_.get(), rows_[r.option].member[0]);
    case Row::Upscale: return !gi_->upscale_group[0];
    default: return false;
    }
}

bool Model::set(const Row& r, uint32_t n)
{
    error_.clear();
    if (n >= choices(r)) {
        return false;
    }
    auto before = std::make_unique<O2nConfig>(*cfg_);
    bool ok = put(target(r), r, n);
    if (ok && perMode_ && perModeRow(r)) {
        ok = o2n_mode_view_store(gi_.get(), cfg_.get(), mode_, view_.get());
    }
    if (!ok) {
        error_ = "No room for another choice";
    } else if (!save()) {
        error_ = "Couldn't write settings.ini";
        ok = false;
    }
    if (!ok) {
        *cfg_ = *before;
    }
    sync();
    return ok;
}

// The new file is written beside the old one and read back before it takes its place; the card's
// file system cannot rename over a file, so the old one goes first (load() finishes a cut save).
bool Model::save()
{
    std::string next = path_ + ".new", text, again;
    if (!o2n_config_save(cfg_.get(), next.c_str()) || !readAll(next, text)) {
        return false;
    }
    auto back = std::make_unique<O2nConfig>();
    std::string check = path_ + ".check";
    bool same = o2n_config_load(back.get(), next.c_str()) && o2n_config_save(back.get(), check.c_str()) &&
                readAll(check, again) && text == again && !text.empty();
    std::remove(check.c_str());
    if (!same) {
        std::remove(next.c_str());
        return false;
    }
    std::remove(path_.c_str());
    return std::rename(next.c_str(), path_.c_str()) == 0;
}
