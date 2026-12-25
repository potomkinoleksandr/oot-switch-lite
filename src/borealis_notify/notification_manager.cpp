// Ounce2NX's notification manager for borealis (MIT, see LICENSE). See
// include/borealis/core/notification_manager.hpp for why it exists.
#include <borealis/core/application.hpp>
#include <borealis/core/font.hpp>
#include <borealis/core/notification_manager.hpp>

#include <algorithm>

namespace brls
{

namespace
{
const size_t MAX_SHOWN    = 4;
const float FONT_SIZE     = 18.0f;
const float LINE_HEIGHT   = 1.35f;
const float MARGIN        = 24.0f;
const float GAP           = 8.0f;
const float CORNER_RADIUS = 6.0f;
} // namespace

NotificationManager::NotificationManager() = default;

NotificationManager::~NotificationManager() = default;

void NotificationManager::notify(const std::string& text)
{
    if (this->shown.size() >= MAX_SHOWN)
        this->shown.erase(this->shown.begin());
    this->shown.push_back({ text, getCPUTimeUsec() });
    Application::setActiveEvent(true);
}

void NotificationManager::draw(NVGcontext* vg, float, float, float, float, Style style,
    FrameContext*)
{
    // borealis's style values for notifications: milliseconds and pixels.
    const float stay  = style["brls/animations/notification_timeout"] * 1000.0f;
    const float fade  = std::max(1.0f, style["brls/animations/notification_show"] * 1000.0f);
    const float width = style["brls/notification/width"];
    const float pad   = style["brls/notification/padding"];
    const float slide = style["brls/notification/slide"];
    const Time now    = getCPUTimeUsec();

    this->shown.erase(std::remove_if(this->shown.begin(), this->shown.end(),
                          [&](const Shown& s) { return (float)(now - s.since) >= stay + fade; }),
        this->shown.end());
    if (this->shown.empty())
        return;
    // Frames keep coming while one is on screen (the desktop app idles).
    Application::setActiveEvent(true);

    const float textWidth = width - 2.0f * pad;
    const float left      = Application::contentWidth - MARGIN - width;
    float top             = MARGIN;

    nvgFontFaceId(vg, Application::getFont(FONT_REGULAR));
    nvgFontSize(vg, FONT_SIZE);
    nvgTextLineHeight(vg, LINE_HEIGHT);
    nvgTextAlign(vg, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);

    for (const Shown& s : this->shown)
    {
        // Fades and slides in, stays, fades out.
        float age     = (float)(now - s.since);
        float opacity = 1.0f;
        if (age < fade)
            opacity = age / fade;
        else if (age > stay)
            opacity = 1.0f - (age - stay) / fade;
        opacity = std::min(1.0f, std::max(0.0f, opacity));

        float bounds[4];
        nvgTextBoxBounds(vg, 0.0f, 0.0f, textWidth, s.text.c_str(), nullptr, bounds);
        float height = (bounds[3] - bounds[1]) + 2.0f * pad;
        float x      = left + (age < fade ? (1.0f - opacity) * slide : 0.0f);

        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, top, width, height, CORNER_RADIUS);
        nvgFillColor(vg, nvgRGBA(0x26, 0x26, 0x26, (unsigned char)(0xeb * opacity)));
        nvgFill(vg);

        nvgFillColor(vg, nvgRGBA(0xff, 0xff, 0xff, (unsigned char)(0xff * opacity)));
        nvgTextBox(vg, x + pad, top + pad, textWidth, s.text.c_str(), nullptr);

        top += height + GAP;
    }
}

} // namespace brls
