#include "editor/panels/assets/chip_sound_panel.h"

#include "editor/panels/assets/asset_audio.h"
#include "editor/widgets/editor_checkbox.h"
#include "editor/widgets/editor_tooltip.h"
#include "duality/pc_tools/monitor/monitor_style.h"
#include "duality/asset_pipeline/sound/chip_sound_presets.h"

#include "imgui.h"

#include <cstdio>
#include <fstream>
#include <random>

namespace fs = std::filesystem;

namespace {

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

fs::path diskPath(const std::string &utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); }

// "%.2f s": decimals by the parameter's range.
std::string sliderFormat(const ChipSoundParameter &p)
{
    const double span = p.max - p.min;
    std::string f = span >= 100 ? "%.0f" : span >= 10 ? "%.1f" : "%.2f";
    if (*p.unit)
        f += std::string(" ") + p.unit;
    return f;
}

} // namespace

void ChipSoundPanel::load(const std::string &absolutePath)
{
    path_ = absolutePath;
    std::error_code ec;
    loadedTime_ = fs::last_write_time(diskPath(absolutePath), ec);
    std::vector<std::string> errors;
    error_.clear();
    if (!readChipSound(absolutePath, settings_, errors))
        error_ = errors.empty() ? "it can't be read" : errors[0];
    saved_ = settings_;
    undo_.clear();
    redo_.clear();
    playError_.clear();
}

void ChipSoundPanel::write()
{
    {
        std::ofstream out(diskPath(path_), std::ios::binary | std::ios::trunc);
        out << writeChipSound(settings_);
    }
    std::error_code ec;
    loadedTime_ = fs::last_write_time(diskPath(path_), ec);
    saved_ = settings_;
}

void ChipSoundPanel::step(std::vector<ChipSoundSettings> &from, std::vector<ChipSoundSettings> &to, AssetAudio &audio)
{
    if (from.empty())
        return;
    to.push_back(saved_);
    settings_ = from.back();
    from.pop_back();
    write();
    if (playOnChange_)
        play(audio);
}

void ChipSoundPanel::play(AssetAudio &audio)
{
    audio.play(renderChipSound(compileChipSound(settings_)), playError_); // a failure leaves its reason in playError_
}

void ChipSoundPanel::changed(AssetAudio &audio)
{
    constexpr size_t HISTORY = 200;
    undo_.push_back(saved_);
    if (undo_.size() > HISTORY)
        undo_.erase(undo_.begin());
    redo_.clear();
    write();
    if (playOnChange_)
        play(audio);
}

void ChipSoundPanel::draw(const std::string &absolutePath, AssetAudio &audio)
{
    std::error_code ec;
    if (absolutePath != path_ || fs::last_write_time(diskPath(absolutePath), ec) != loadedTime_)
        load(absolutePath); // another file, or this one changed outside
    if (!error_.empty())
    {
        ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::ERR));
        ImGui::TextWrapped("%s", error_.c_str());
        ImGui::PopStyleColor();
        return;
    }
    if (seed_ == 0)
        seed_ = std::random_device{}() | 1;
    auto nextSeed = [&] { return seed_ = seed_ * 1664525u + 1013904223u; };

    // Play, and whether changes play.
    if (audio.playing() ? ImGui::Button("Stop") : ImGui::Button("Play"))
    {
        if (audio.playing())
            audio.stop();
        else
            play(audio);
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(undo_.empty());
    if (ImGui::Button("Undo"))
        step(undo_, redo_, audio);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(redo_.empty());
    if (ImGui::Button("Redo"))
        step(redo_, undo_, audio);
    ImGui::EndDisabled();
    // While the Inspector has the focus, these keys are this sound's (focused routes win over the
    // editor's global scene undo).
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z))
        step(undo_, redo_, audio);
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z) || ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Y))
        step(redo_, undo_, audio);
    ImGui::SameLine();
    editor_checkbox::draw("Play each change", &playOnChange_);
    if (!playError_.empty())
        ImGui::TextColored(colour(monitor_style::ERR), "Can't play: %s", playError_.c_str());

    // The presets: a sound of a kind, at random; and a variation of this one.
    ImGui::Spacing();
    ImGui::TextColored(colour(monitor_style::MUTED), "Make one");
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    for (int k = 0; k <= CHIP_PRESET_COUNT; k++)
    {
        const char *label = k < CHIP_PRESET_COUNT ? chipPresetName(ChipPreset(k)) : "Mutate";
        const float width = ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2;
        if (k > 0)
        {
            ImGui::SameLine();
            if (ImGui::GetCursorScreenPos().x + width > right)
                ImGui::NewLine();
        }
        if (ImGui::Button(label))
        {
            const double volume = settings_.volume; // the person's choice stays
            settings_ = k < CHIP_PRESET_COUNT ? chipPreset(ChipPreset(k), nextSeed()) : mutateChipSound(settings_, nextSeed());
            settings_.volume = volume;
            changed(audio);
        }
        if (ImGui::IsItemHovered())
            editor_tooltip::text(k < CHIP_PRESET_COUNT ? "A new %s sound, made at random (again: another)"
                                                       : "%s: some of the numbers moved a little",
                                 label);
    }

    // The wave, then a slider for each number.
    ImGui::Spacing();
    int wave = settings_.wave == ChipWave::Noise ? 1 : 0;
    ImGui::TextColored(colour(monitor_style::MUTED), "Wave");
    ImGui::SameLine();
    bool waveChanged = ImGui::RadioButton("Square", &wave, 0);
    ImGui::SameLine();
    waveChanged |= ImGui::RadioButton("Noise", &wave, 1);
    if (waveChanged)
    {
        settings_.wave = wave ? ChipWave::Noise : ChipWave::Square;
        changed(audio);
    }
    if (ImGui::BeginTable("##chip", 2, ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 7);
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
        for (const ChipSoundParameter &p : chipSoundParameters())
        {
            if (p.squareOnly && settings_.wave == ChipWave::Noise)
                continue;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(colour(monitor_style::MUTED), "%s", p.label);
            if (ImGui::IsItemHovered())
                editor_tooltip::text("%s\n\"%s\" in the file", p.help, p.key);
            ImGui::TableNextColumn();
            ImGui::SetNextItemWidth(-1);
            ImGui::PushID(p.key);
            double &v = settings_.*(p.value);
            const std::string format = sliderFormat(p);
            if (p.whole)
            {
                int i = int(v);
                if (ImGui::SliderInt("##v", &i, int(p.min), int(p.max), format.c_str()))
                    v = i;
            }
            else
                ImGui::SliderScalar("##v", ImGuiDataType_Double, &v, &p.min, &p.max, format.c_str(),
                                    p.value == &ChipSoundSettings::frequency ? ImGuiSliderFlags_Logarithmic : 0);
            if (ImGui::IsItemDeactivatedAfterEdit())
                changed(audio);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    // What it costs and where it plays.
    ImGui::Spacing();
    const ChipSound compiled = compileChipSound(settings_);
    const int frames = chipSoundFrames(compiled);
    ImGui::TextColored(colour(monitor_style::FAINT), "%.2f s (%d frames); %d bytes in the program, no samples",
                       frames / 60.0, frames, int(sizeof(ChipSound)));
    ImGui::TextColored(colour(monitor_style::FAINT), "%s",
                       settings_.wave == ChipWave::Noise ? "Plays on a noise channel (14 or 15)"
                                                         : "Plays on a square-wave channel (8 or 9)");
}
