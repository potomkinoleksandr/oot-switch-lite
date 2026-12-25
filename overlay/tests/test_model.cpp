// usage: test_model <game.ini> <settings.ini> <empty work folder>
#include "../source/model.hpp"
extern "C" {
#include "o2n/upscale.h"
}
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <unistd.h>
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); exit(1); } } while (0)
static std::string slurp(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
static void spit(const std::string& p, const std::string& t) { std::ofstream(p, std::ios::binary) << t; }
static bool there(const std::string& p) { struct stat st; return !stat(p.c_str(), &st); }
int main(int, char** v)
{
    std::string game = slurp(v[1]), user = slurp(v[2]), root = v[3], dir = root + "/oot-test", ini = dir + "/settings.ini";
    CHECK(game.size() > 1000 && user.size() > 100);
    mkdir(dir.c_str(), 0755); mkdir((root + "/other").c_str(), 0755); mkdir((root + "/.x").c_str(), 0755);
    spit(dir + "/game.ini", game); spit(root + "/other/game.ini", "title_id = 0x0100000000001234\n");
    CHECK(Model::find(root, 0x01003b3f305ea000) == dir); CHECK(Model::find(root, 0x0100000000001234) == root + "/other");
    CHECK(Model::find(root, 5).empty()); CHECK(Model::find(root + "/none", 5).empty());

    // Every row, every choice, in every profile, with the user's settings and with none at all.
    unsigned sets = 0;
    for (int start = 0; start < 2; start++) {
        for (uint32_t mode = 0; mode < O2N_MODE_COUNT; mode++) {
            if (start == 1 && mode) continue; // one shared set of settings
            Model probe; if (start) unlink(ini.c_str()); else spit(ini, user);
            CHECK(probe.load(dir)); CHECK(probe.perMode() == !start); CHECK(probe.list().size() > 15);
            if (!start && !mode) printf("%zu rows\n", probe.list().size());
            for (const Row& r : probe.list()) {
                uint32_t n = probe.choices(r); CHECK(n >= 1 && n < 64);
                for (uint32_t c = 0; c < n; c++) {
                    if (start) unlink(ini.c_str()); else spit(ini, user);
                    Model m; CHECK(m.load(dir)); m.setMode(mode);
                    CHECK(!m.value(r, c).empty()); m.note(r, c);
                    std::vector<uint32_t> was; for (auto& q : m.list()) was.push_back(m.choice(q));
                    CHECK(m.choice(r) < n);
                    CHECK(m.set(r, c)); CHECK(m.choice(r) == c); sets++;
                    // read again from the file: the choice, and no other row moved
                    Model k; CHECK(k.load(dir)); k.setMode(mode); CHECK(k.choice(r) == c);
                    size_t i = 0; for (auto& q : k.list()) { if (q.title != r.title && k.choice(q) != was[i]) { printf("%s=%u moved %s\n", r.title.c_str(), c, q.title.c_str()); CHECK(r.kind == Row::Render && q.kind == Row::Floor); } i++; }
                    CHECK(!there(ini + ".new") && !there(ini + ".check"));
                    // what the runtime starts with in that profile
                    if (r.kind == Row::Option) {
                        auto gi = std::make_unique<O2nGameInfo>(); auto a = std::make_unique<O2nConfig>(), b = std::make_unique<O2nConfig>();
                        CHECK(o2n_game_info_load(gi.get(), (dir + "/game.ini").c_str()) && o2n_config_load(a.get(), ini.c_str()));
                        o2n_config_game_defaults(a.get(), gi.get()); o2n_config_for_mode(a.get(), mode, b.get());
                        std::string on; for (uint32_t o = 0; o < gi->option_count; o++) if (o2n_option_on(gi.get(), b.get(), o, nullptr) && std::string(gi->option[o].label).rfind(r.title + ": ", 0) == 0) on = std::string(gi->option[o].label).substr(r.title.size() + 2);
                        if (on != m.value(r, c)) { printf("%s: boot has '%s', shown '%s'\n", r.title.c_str(), on.c_str(), m.value(r, c).c_str()); CHECK(on.empty() && c == 0); }
                    }
                }
            }
        }
    }
    // The upscaler row: each choice is the name the runtime reads.
    for (uint32_t c = 0; c < O2N_UP_COUNT; c++) {
        spit(ini, user); Model m; CHECK(m.load(dir)); const Row* u = nullptr; for (auto& r : m.list()) if (r.kind == Row::Upscale) u = &r;
        CHECK(u && m.choices(*u) == O2N_UP_COUNT); m.setMode(O2N_MODE_HANDHELD); CHECK(m.set(*u, c));
        auto a = std::make_unique<O2nConfig>(), b = std::make_unique<O2nConfig>(); auto gi = std::make_unique<O2nGameInfo>();
        CHECK(o2n_game_info_load(gi.get(), (dir + "/game.ini").c_str()) && o2n_config_load(a.get(), ini.c_str())); o2n_config_for_mode(a.get(), O2N_MODE_HANDHELD, b.get());
        CHECK(o2n_present_upscale(gi.get(), b.get()) == c); printf("Upscaling: %s (%s)\n", m.value(*u, c).c_str(), m.note(*u, c).c_str());
    }
    { Model m; CHECK(m.load(dir)); for (auto& r : m.list()) { uint32_t c = m.choice(r); printf("%-22s %-28s %s\n", r.title.c_str(), m.value(r, c).c_str(), m.live(r, c) ? "at once" : "next start"); } }
    // A choice there and back leaves the user's own choices as they were.
    spit(ini, user); { Model m; CHECK(m.load(dir)); for (auto& r : m.list()) if (r.title == "30 FPS logic") { uint32_t w = m.choice(r); printf("30 FPS logic:"); for (uint32_t c = 0; c < m.choices(r); c++) printf(" [%s]%s", m.value(r, c).c_str(), c == w ? "*" : ""); puts(""); } }
    // A save that cannot be written: refused, file and shown choice as before.
    spit(ini, user); { Model m; CHECK(m.load(dir)); const Row& r = m.list()[0]; uint32_t w = m.choice(r); chmod(dir.c_str(), 0555); CHECK(!m.set(r, w ? 0 : 1)); CHECK(!m.error().empty()); CHECK(m.choice(r) == w); chmod(dir.c_str(), 0755); CHECK(slurp(ini) == user); }
    // A save cut between the two file steps is finished at the next load; an unreadable file is not replaced.
    rename(ini.c_str(), (ini + ".new").c_str()); { Model m; CHECK(m.load(dir) && m.perMode() && there(ini)); }
    chmod(ini.c_str(), 0); { Model m; CHECK(!m.load(dir)); } chmod(ini.c_str(), 0644);
    unlink((dir + "/game.ini").c_str()); { Model m; CHECK(!m.load(dir)); }
    printf("%u choices saved and read back\nall checks passed\n", sets);
}
