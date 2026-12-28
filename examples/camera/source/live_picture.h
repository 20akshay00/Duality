// The DSi's live picture on the top screen: A changes the camera, B turns it off and on. Every 32 pictures
// the log says how often they come and how bright they are, since the camera slows down in the dark.

#pragma once

#include "duality/core/debug.h"
#include "duality/core/input/input.h"
#include "duality/nodes/2d/canvas/background2d.h"
#include "duality/platform/platform.h"
#include "duality/render/textures/live_camera.h"

alignas(32) inline uint16_t cameraPixels[camera::MEMORY_PIXELS];
inline camera::Memory cameraMemory{cameraPixels};

/// The live picture of one of the DSi's cameras.
class LivePicture : public Background2D
{
    DL_NODE(LivePicture, Background2D)

public:
    void ready() override
    {
        setTexture(&camera::texture());
        camera::open(camera::Side::Inner);
        askedAt_ = platform::ticks();
        if (!camera::available())
            debug::printAt(12, 6, "This needs a DSi.");
    }

    void process() override
    {
        if (input::pressed(input::Button::A))
        {
            camera::open(camera::side() == camera::Side::Inner ? camera::Side::Outer : camera::Side::Inner);
            startCounting();
        }
        else if (input::pressed(input::Button::B))
        {
            camera::isOpen() ? camera::close() : camera::open(camera::side());
            startCounting();
        }
        else if (camera::newPicture()) // (in the frame of a change it is still the other camera's)
            count();
    }

private:
    void startCounting()
    {
        pictures_ = 0;
        askedAt_ = platform::ticks();
    }

    void count()
    {
        const uint32_t now = platform::ticks();
        if (pictures_++ == 0)
        {
            debug::log("first picture after %u ms, brightness %d of 31",
                       unsigned(platform::ticksToMicros(now - askedAt_) / 1000), brightness());
            startedAt_ = now;
            return;
        }
        if (pictures_ <= PICTURES)
            return;
        const uint32_t each = platform::ticksToMicros(now - startedAt_) / PICTURES;
        debug::log("%s: a picture every %u us, brightness %d of 31",
                   camera::side() == camera::Side::Inner ? "inner" : "outer", unsigned(each), brightness());
        pictures_ = 1;
        startedAt_ = now;
    }

    static int brightness() // the green of a pixel in every 16 x 16
    {
        int green = 0;
        for (int y = 8; y < camera::HEIGHT; y += 16)
            for (int x = 8; x < camera::WIDTH; x += 16)
                green += camera::pixel(x, y).green();
        return green / (16 * 12);
    }

    static constexpr int PICTURES = 32;
    int pictures_ = 0;
    uint32_t askedAt_ = 0, startedAt_ = 0;
};
