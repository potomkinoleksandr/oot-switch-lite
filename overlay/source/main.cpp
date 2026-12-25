// Ounce2NX settings over the running game: an overlay for nx-ovlloader. What it shows and saves is
// model.cpp; this file is the screens.
#define TESLA_INIT_IMPL
#include <tesla.hpp>

#include "model.hpp"

namespace {

std::unique_ptr<Model> g_model;   // null: no game to show, g_why says why
std::string g_why;
bool g_changed = false;           // something was saved since the overlay opened
uint32_t g_revision = 0;          // the pages read their values again when it moves

constexpr u16 HEADER = 205;

std::vector<std::string> wrap(const std::string& s, size_t cols, size_t maxLines)
{
    std::vector<std::string> out;
    std::string line;
    size_t i = 0;
    while (i < s.size()) {
        size_t e = s.find(' ', i);
        std::string w = s.substr(i, e == std::string::npos ? std::string::npos : e - i);
        if (!line.empty() && line.size() + 1 + w.size() > cols) {
            out.push_back(line);
            line.clear();
        }
        line += (line.empty() ? "" : " ") + w;
        i = e == std::string::npos ? s.size() : e + 1;
    }
    if (!line.empty()) {
        out.push_back(line);
    }
    if (out.size() > maxLines) {
        out.resize(maxLines);
        out.back() += "...";
    }
    return out;
}

// The top of every page: a title, a status line, and the note of the row in focus.
// when: whether the choice in focus applies at once (1), at the next start (0), or neither (-1).
tsl::elm::CustomDrawer* header(std::string title, std::function<std::string()> note,
                               std::function<int()> when = [] { return -1; })
{
    return new tsl::elm::CustomDrawer([title = std::move(title), note = std::move(note),
                                       when = std::move(when)](
                                          tsl::gfx::Renderer* r, s32 x, s32 y, s32 w, s32) {
        const tsl::Color white{0xF, 0xF, 0xF, 0xF}, grey{0xB, 0xB, 0xB, 0xF}, amber{0xF, 0xB, 0x3, 0xF};
        r->drawString(title, false, x + 20, y + 50, 28, r->a(white), w - 40);
        const bool bad = g_model && !g_model->error().empty();
        r->drawString(bad         ? g_model->error()
                      : when() == 1 ? std::string("Applies at once")
                      : g_changed ? std::string("Saved. Restart the game to apply")
                      : when() == 0 ? std::string("Applies at the next start")
                                    : std::string("Some settings need a restart"),
                      false, x + 20, y + 80, 17, r->a(bad || g_changed ? amber : grey), w - 40);
        s32 line = y + 116;
        for (const std::string& t : wrap(note(), 44, 4)) {
            r->drawString(t, false, x + 20, line, 17, r->a(white), w - 40);
            line += 23;
        }
    });
}

class ChoicePage : public tsl::Gui {
  public:
    explicit ChoicePage(uint32_t row) : row_(g_model->list()[row])
    {
        for (uint32_t c = 0; c < g_model->choices(row_); c++) {
            notes_.push_back(g_model->note(row_, c));
            live_.push_back(g_model->live(row_, c));
        }
    }

    tsl::elm::Element* createUI() override
    {
        auto* frame = new tsl::elm::HeaderOverlayFrame(HEADER);
        frame->setHeader(header(row_.title, [this] {
            for (size_t c = 0; c < items_.size(); c++) {
                if (items_[c]->hasFocus()) {
                    return notes_[c];
                }
            }
            return std::string();
        }, [this] {
            for (size_t c = 0; c < items_.size(); c++) {
                if (items_[c]->hasFocus()) {
                    return live_[c] ? 1 : 0;
                }
            }
            return -1;
        }));
        auto* list = new tsl::elm::List();
        for (uint32_t c = 0; c < notes_.size(); c++) {
            auto* item = new tsl::elm::ListItem(g_model->value(row_, c));
            item->setClickListener([this, c](u64 keys) {
                if (!(keys & HidNpadButton_A)) {
                    return false;
                }
                const bool now = g_model->live(row_, c);
                if (c != g_model->choice(row_) && g_model->set(row_, c) && !now) {
                    g_changed = true;
                }
                g_revision++;
                mark();
                return true;
            });
            items_.push_back(item);
            list->addItem(item);
        }
        mark();
        frame->setContent(list);
        return frame;
    }

  private:
    Row row_;
    std::vector<std::string> notes_;
    std::vector<bool> live_;
    std::vector<tsl::elm::ListItem*> items_; // the list owns them

    void mark()
    {
        const uint32_t now = g_model->choice(row_);
        for (uint32_t c = 0; c < items_.size(); c++) {
            items_[c]->setValue(c == now ? "\uE14B" : "");
        }
    }
};

class ModePage : public tsl::Gui {
  public:
    tsl::elm::Element* createUI() override
    {
        auto* frame = new tsl::elm::HeaderOverlayFrame(HEADER);
        frame->setHeader(header("Settings for", [] {
            return std::string("Each profile keeps its own settings. The game uses the one that fits how "
                               "the console is powered.");
        }));
        auto* list = new tsl::elm::List();
        for (uint32_t i = 0; i < o2n_mode_choice_count(); i++) {
            const uint32_t mode = o2n_mode_choice(i);
            auto* item = new tsl::elm::ListItem(o2n_mode_label(mode), mode == g_model->mode() ? "\uE14B" : "");
            item->setClickListener([mode](u64 keys) {
                if (!(keys & HidNpadButton_A)) {
                    return false;
                }
                g_model->setMode(mode);
                g_revision++;
                tsl::goBack();
                return true;
            });
            list->addItem(item);
        }
        frame->setContent(list);
        return frame;
    }
};

class MainPage : public tsl::Gui {
  public:
    tsl::elm::Element* createUI() override
    {
        auto* frame = new tsl::elm::HeaderOverlayFrame(HEADER);
        frame->setHeader(header("Ounce2NX", [this] {
            for (size_t i = 0; i < items_.size(); i++) {
                if (items_[i]->hasFocus()) {
                    return notes_[i];
                }
            }
            return std::string();
        }, [this] {
            for (size_t i = 0; i < items_.size(); i++) {
                if (items_[i]->hasFocus()) {
                    const Row& r = g_model->list()[i];
                    return g_model->live(r, g_model->choice(r)) ? 1 : 0;
                }
            }
            return -1;
        }));
        auto* list = new tsl::elm::List();
        if (g_model->perMode()) {
            mode_ = new tsl::elm::ListItem("Settings for");
            mode_->setClickListener([](u64 keys) {
                if (!(keys & HidNpadButton_A)) {
                    return false;
                }
                tsl::changeTo<ModePage>();
                return true;
            });
            list->addItem(mode_);
        }
        for (uint32_t i = 0; i < g_model->list().size(); i++) {
            auto* item = new tsl::elm::ListItem(g_model->list()[i].title);
            item->setClickListener([i](u64 keys) {
                if (!(keys & HidNpadButton_A)) {
                    return false;
                }
                tsl::changeTo<ChoicePage>(i);
                return true;
            });
            items_.push_back(item);
            list->addItem(item);
        }
        read();
        frame->setContent(list);
        return frame;
    }

    void update() override
    {
        if (seen_ != g_revision) {
            read();
        }
    }

  private:
    std::vector<tsl::elm::ListItem*> items_;
    std::vector<std::string> notes_;
    tsl::elm::ListItem* mode_ = nullptr;
    uint32_t seen_ = 0;

    void read()
    {
        seen_ = g_revision;
        notes_.resize(items_.size());
        if (mode_) {
            mode_->setValue(o2n_mode_label(g_model->mode()));
        }
        for (size_t i = 0; i < items_.size(); i++) {
            const Row& r = g_model->list()[i];
            const uint32_t c = g_model->choice(r);
            items_[i]->setValue(g_model->value(r, c));
            notes_[i] = g_model->note(r, c);
        }
    }
};

class NoGamePage : public tsl::Gui {
  public:
    tsl::elm::Element* createUI() override
    {
        auto* frame = new tsl::elm::HeaderOverlayFrame(HEADER);
        frame->setHeader(header("Ounce2NX", [] { return g_why; }));
        frame->setContent(new tsl::elm::List());
        return frame;
    }
};

// The profile the runtime uses now, asked the way sys-clk does.
uint32_t consoleMode()
{
    int op = 0, charger = -1;
    if (R_SUCCEEDED(apmInitialize())) {
        ApmPerformanceMode m;
        if (R_SUCCEEDED(apmGetPerformanceMode(&m))) {
            op = m == ApmPerformanceMode_Boost ? 1 : 0;
        }
        apmExit();
    }
    if (R_SUCCEEDED(psmInitialize())) {
        PsmChargerType t;
        if (R_SUCCEEDED(psmGetChargerType(&t))) {
            charger = (int)t;
        }
        psmExit();
    }
    return o2n_mode_profile(op, charger);
}

void openGame()
{
    u64 pid = 0, title = 0;
    if (R_FAILED(pmdmntGetApplicationProcessId(&pid))) {
        g_why = "No game is running. Start the game, then open this overlay.";
        return;
    }
    Result rc = pminfoInitialize();
    if (R_SUCCEEDED(rc)) {
        rc = pminfoGetProgramId(&title, pid);
        pminfoExit();
    }
    const std::string dir = R_SUCCEEDED(rc) ? Model::find(O2N_GAMES_DIR, title) : "";
    if (dir.empty()) {
        g_why = "The running game was not set up with Ounce2NX.";
        return;
    }
    auto m = std::make_unique<Model>();
    if (!m->load(dir)) {
        g_why = "Can't show the settings: " + m->error() + ".";
        return;
    }
    m->setMode(consoleMode());
    g_model = std::move(m);
}

class Ounce2nxOverlay : public tsl::Overlay {
  public:
    // The library has the SD card open from before this call until the overlay closes.
    void initServices() override { openGame(); }
    void exitServices() override { g_model.reset(); }

    std::unique_ptr<tsl::Gui> loadInitialGui() override
    {
        if (g_model) {
            return initially<MainPage>();
        }
        return initially<NoGamePage>();
    }
};

} // namespace

int main(int argc, char** argv) { return tsl::loop<Ounce2nxOverlay>(argc, argv); }
