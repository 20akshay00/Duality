#include "duality/platform/pc/input_script/input_recorder.h"

#include "duality/platform/pc/input_script/button_names.h"

void InputRecorder::add(const input::RawInput &raw)
{
    FrameInput f;
    f.buttons = raw.buttons | (raw.micLevel >= micThreshold_ && raw.micLevel > 0 ? uint32_t(input::Button::Mic) : 0u);
    f.touching = raw.touching;
    if (raw.touching)
    {
        f.touchX = raw.touchX;
        f.touchY = raw.touchY;
    }
    f.lidClosed = raw.lidClosed;
    if (frames_ > 0 && !(f == run_))
    {
        writeRun(done_);
        runFirst_ = frames_;
    }
    run_ = f;
    frames_++;
}

void InputRecorder::writeRun(std::string &out) const
{
    if (run_ == FrameInput{})
        return; // nothing held: a script leaves such frames out
    const int last = frames_ - 1;
    std::string line = std::to_string(runFirst_);
    if (last > runFirst_)
        line += "-" + std::to_string(last);
    for (const input_names::ButtonName &b : input_names::BUTTON_NAMES)
        if (run_.buttons & uint32_t(b.button))
            line += std::string(" ") + b.name;
    if (run_.touching)
        line += " touch " + std::to_string(run_.touchX) + " " + std::to_string(run_.touchY);
    if (run_.lidClosed)
        line += " lid";
    out += line + "\n";
}

std::string InputRecorder::text() const
{
    std::string out = "# recorded by the PC host (--record); replay with --input\n" + done_;
    if (frames_ > 0)
        writeRun(out);
    return out;
}
