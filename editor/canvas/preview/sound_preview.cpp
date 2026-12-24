#include "editor/canvas/preview/sound_preview.h"

#include "duality/asset_pipeline/sound/chip_sound_file.h"
#include "duality/asset_pipeline/sound/sound_converter.h"

#include <algorithm>
#include <vector>

void SoundPreview::play(const std::string &soundsFolder, const std::string &name, const AssetAudio::Levels &levels)
{
    audio_.stop();
    name_ = name;
    problem_.clear();
    const std::vector<SoundFile> files = findSoundFiles(soundsFolder);
    const auto file = std::find_if(files.begin(), files.end(), [&](const SoundFile &f) { return f.name == name; });
    if (file == files.end())
    {
        problem_ = "There is no sound \"" + name + "\" in sounds/.";
        return;
    }
    if (file->kind == SoundKind::Music)
    {
        problem_ = "The editor can't play tracker modules: run the game to hear it.";
        return;
    }
    Pcm pcm;
    std::vector<std::string> errors;
    ChipSoundSettings chip;
    const bool read = file->kind == SoundKind::Chip ? readChipSound(file->path, chip, errors)
                                                    : readEffect(file->path, pcm, errors);
    if (!read)
    {
        problem_ = errors.empty() ? "It can't be read." : errors[0];
        return;
    }
    pcm = file->kind == SoundKind::Chip ? renderChipSound(compileChipSound(chip)) : resample(pcm, MAX_SOUND_RATE);
    audio_.play(pcm, levels, problem_);
}
