// Ounce2NX's notification manager for borealis (MIT, see LICENSE).
//
// borealis's own notification_manager.cpp and .hpp carry a GPL-3.0 header,
// and the apps are MIT, so both apps build this one in their place
// (notification_manager.cmake). borealis's Application uses only what is
// declared here: it makes one NotificationManager, passes notify() on and
// calls frame() after the views.
#pragma once

#include <borealis/core/animation.hpp>
#include <borealis/core/box.hpp>
#include <borealis/core/time.hpp>
#include <borealis/views/label.hpp>

#include <string>
#include <vector>

namespace brls
{

class NotificationManager : public Box
{
  public:
    NotificationManager();
    ~NotificationManager() override;

    // Shows text in the top right corner for a few seconds.
    void notify(const std::string& text);

    void draw(NVGcontext* vg, float x, float y, float width, float height, Style style,
        FrameContext* ctx) override;

  private:
    struct Shown
    {
        std::string text;
        Time since;
    };
    std::vector<Shown> shown;
};

} // namespace brls
