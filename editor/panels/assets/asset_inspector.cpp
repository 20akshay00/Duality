#include "editor/panels/assets/asset_inspector.h"

#include "duality/asset_pipeline/maps/map_converter.h"
#include "duality/asset_pipeline/project/text_file.h"
#include "duality/asset_pipeline/scenes/scene_budget.h"
#include "duality/asset_pipeline/sound/chip_sound_file.h"
#include "duality/nodes/object/registry.h"
#include "duality/asset_pipeline/sound/sound_import_settings.h"
#include "duality/pc_tools/monitor/monitor_style.h"
#include "duality/render/2d/tile_map_data.h"
#include "duality/render/text/font.h"
#include "editor/canvas/preview/canvas_textures.h"
#include "editor/canvas/view_3d/model_preview.h"
#include "editor/canvas/preview/asset_audio.h"
#include "editor/project/node_types/project_assets.h"
#include "editor/widgets/editor_icons.h"
#include "editor/widgets/pixel_sampling.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>

namespace {

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }
float px(float v) { return std::round(v * ImGui::GetStyle().FontScaleDpi); }
ImTextureRef ref(SDL_Texture *t) { return ImTextureRef(ImTextureID(reinterpret_cast<intptr_t>(t))); }

// The largest whole zoom that fits `w` x `h` in `maxW` x `maxH`, at least 1; below 1
// (a big map), the fraction that fits.
float fitZoom(int w, int h, float maxW, float maxH)
{
    if (w <= 0 || h <= 0)
        return 1;
    const float fit = std::min(maxW / float(w), maxH / float(h));
    return fit >= 1 ? std::floor(fit) : fit;
}

// A dark well behind a preview, so transparent pixels read as empty.
void well(ImVec2 size)
{
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + size.x, p.y + size.y}, monitor_style::SUNK, px(3));
}

const char *kindName(ProjectFileKind kind)
{
    switch (kind)
    {
    case ProjectFileKind::Folder: return "Folder";
    case ProjectFileKind::Scene: return "Scene";
    case ProjectFileKind::Script: return "Source file";
    case ProjectFileKind::Art: return "Art";
    case ProjectFileKind::Map: return "Map (Tiled)";
    case ProjectFileKind::TileSet: return "Tile set (Tiled)";
    case ProjectFileKind::Model: return "Model (glTF)";
    case ProjectFileKind::Sound: return "Sound effect";
    case ProjectFileKind::Music: return "Music";
    case ProjectFileKind::Font: return "Font";
    case ProjectFileKind::Material: return "Material";
    case ProjectFileKind::Story: return "Story (ink)";
    case ProjectFileKind::Project: return "Project settings";
    case ProjectFileKind::Input: return "Input actions";
    case ProjectFileKind::Text: return "Text";
    case ProjectFileKind::Packed: return "Packed in the ROM as it is";
    default: return "File";
    }
}

} // namespace

std::vector<std::string> AssetInspector::takeWrittenFiles()
{
    std::vector<std::string> out = chipSound_.takeWritten();
    for (std::string &path : material_.takeWritten())
        out.push_back(std::move(path));
    return out;
}

std::optional<FileSystemAction> AssetInspector::draw(const ProjectFileEntry &file, const std::string &absolutePath,
                                                     const ProjectAssets &assets, CanvasTextures &textures,
                                                     AssetAudio &audio, const InspectorChoices &choices,
                                                     ImFont *bold)
{
    using Kind = FileSystemAction::Kind;
    std::optional<FileSystemAction> action;
    animating_ = false;
    const bool selected = shown_ != file.path;
    if (selected)
    {
        shown_ = file.path;
        animation_.clear();
        if (const BakedArt *art = file.kind == ProjectFileKind::Art ? assets.art(file.assetName) : nullptr)
            if (!art->animations.empty())
                animation_ = art->animations[0].name;
        playError_.clear();
    }

    // Header: the icon, the name, what it is and where.
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const char *icon = file.kind == ProjectFileKind::Folder ? "folder" : nullptr;
    switch (file.kind)
    {
    case ProjectFileKind::Scene: icon = "scene"; break;
    case ProjectFileKind::Script: icon = "script"; break;
    case ProjectFileKind::Art: icon = "art"; break;
    case ProjectFileKind::Map: icon = "map"; break;
    case ProjectFileKind::TileSet: icon = "tileset"; break;
    case ProjectFileKind::Model: icon = "model"; break;
    case ProjectFileKind::Sound: icon = "sound"; break;
    case ProjectFileKind::Music: icon = "music"; break;
    case ProjectFileKind::Font: icon = "font"; break;
    case ProjectFileKind::Project: icon = "project"; break;
    case ProjectFileKind::Input: icon = "input"; break;
    case ProjectFileKind::Material:
    case ProjectFileKind::Text: icon = "text"; break;
    default: if (!icon) icon = "file";
    }
    drawIcon(ImGui::GetWindowDrawList(), {at.x, at.y + std::round((ImGui::GetTextLineHeight() - iconSize()) / 2)},
             editorIcons().file(icon));
    ImGui::SetCursorScreenPos({at.x + iconSize() + px(6), at.y});
    ImGui::TextUnformatted(file.name.c_str());
    ImGui::TextColored(colour(monitor_style::BOTTOM), "%s",
                       isChipSoundFile(file.path) ? "Chip sound (an effect)" : kindName(file.kind));
    if (!file.assetName.empty())
    {
        ImGui::SameLine();
        ImGui::TextColored(colour(monitor_style::MUTED), "\"%s\"", file.assetName.c_str());
    }
    ImGui::TextColored(colour(monitor_style::FAINT), "%s", file.path.c_str());
    ImGui::Separator();

    // Buttons, in a row.
    bool first = true;
    auto button = [&](const char *label) {
        if (!first)
            ImGui::SameLine();
        first = false;
        return ImGui::Button(label);
    };
    const bool asText = file.kind == ProjectFileKind::Script || file.kind == ProjectFileKind::Text ||
                        file.kind == ProjectFileKind::Project || file.kind == ProjectFileKind::Input ||
                        file.kind == ProjectFileKind::Material || file.kind == ProjectFileKind::Story;
    if (file.kind == ProjectFileKind::Scene && !file.assetName.empty() && button("Open scene"))
        action = FileSystemAction{Kind::OpenScene, file.path, file.assetName};
    if (file.kind == ProjectFileKind::Story && !file.assetName.empty() && button("Open story"))
        action = FileSystemAction{Kind::OpenStory, file.path, file.assetName};
    if (asText && button("Edit"))
        action = FileSystemAction{Kind::OpenScript, file.path, ""};
    if (asText && ImGui::IsItemHovered())
        ImGui::SetTooltip("In your code editor (Edit > Code editor command)");
    if (file.kind != ProjectFileKind::Folder && button("Open"))
        action = FileSystemAction{Kind::OpenExternal, file.path, ""};
    if (file.kind != ProjectFileKind::Folder && ImGui::IsItemHovered())
        ImGui::SetTooltip("In the program your system opens this kind of file with");
    if (button(file.kind == ProjectFileKind::Folder ? "Show in file manager" : "Show in folder"))
        action = FileSystemAction{Kind::ShowInFolder, file.path, ""};
    ImGui::Spacing();

    switch (file.kind)
    {
    case ProjectFileKind::Art: drawArt(file, assets, textures); break;
    case ProjectFileKind::Map: drawMap(file, absolutePath, assets, textures); break;
    case ProjectFileKind::Font: drawFont(file, textures); break;
    case ProjectFileKind::Model: drawModel(file, absolutePath, textures); break;
    case ProjectFileKind::Scene: drawScene(file, absolutePath, assets, selected); break;
    case ProjectFileKind::Material:
        if (file.assetName.empty())
            ImGui::TextColored(colour(monitor_style::WARN), "Outside materials/: the build doesn't read it.");
        else
            material_.draw(absolutePath, file.assetName, assets.catalog(), choices, bold);
        break;
    case ProjectFileKind::Sound:
        if (isChipSoundFile(file.path))
            chipSound_.draw(absolutePath, audio);
        else
            drawEffect(absolutePath, audio);
        break;
    case ProjectFileKind::Music:
    {
        std::error_code ec;
        const uintmax_t bytes = std::filesystem::file_size(std::filesystem::path(std::u8string(
                                                               absolutePath.begin(), absolutePath.end())),
                                                           ec);
        drawReport(musicReport(ec ? 0 : bytes), {});
        ImGui::TextColored(colour(monitor_style::FAINT), "(The editor can't play music yet: run the game.)");
        break;
    }
    case ProjectFileKind::Packed:
    {
        std::error_code ec;
        const uintmax_t bytes = std::filesystem::file_size(
            std::filesystem::path(std::u8string(absolutePath.begin(), absolutePath.end())), ec);
        const std::string path = file.path.substr(std::string("files/").size());
        ImGui::Text("%llu bytes", static_cast<unsigned long long>(ec ? 0 : bytes));
        ImGui::TextWrapped("Scripts read it with rom::read(\"%s\", ...).", path.c_str());
        break;
    }
    default: break;
    }
    return action;
}

// A nine-patch: a sample box twice the image's size (up to 128 x 96), drawn from its pieces as a
// NinePatchRect draws it.
void AssetInspector::drawNinePatch(const BakedArt &art, const Texture &texture, CanvasTextures &textures)
{
    const NinePatchData &patch = *art.ninePatch;
    const int w = nine_patch::drawnSide(std::min(2 * art.width, 128), patch.left, patch.right);
    const int h = nine_patch::drawnSide(std::min(2 * art.height, 96), patch.top, patch.bottom);
    const float avail = ImGui::GetContentRegionAvail().x;
    const float zoom = fitZoom(w, h, avail - px(16), px(128));
    const ImVec2 box{avail, float(h) * zoom + px(16)};
    well(box);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const ImVec2 at{p.x + std::round((avail - float(w) * zoom) / 2), p.y + px(8)};
    ImDrawList *draw = ImGui::GetWindowDrawList();
    beginPixelSampling(draw);
    nine_patch::forEachPiece(patch, w, h, [&](int piece, int x, int y) {
        if (SDL_Texture *t = textures.frame(texture, piece, nullptr))
        {
            const ImVec2 a{at.x + float(x) * zoom, at.y + float(y) * zoom};
            draw->AddImage(ref(t), a,
                           {a.x + patch.pieces[piece].width * zoom, a.y + patch.pieces[piece].height * zoom});
        }
    });
    endPixelSampling(draw);
    ImGui::SetCursorScreenPos({p.x, p.y + box.y});
    const std::string caption = "a " + std::to_string(w) + " x " + std::to_string(h) + " box" +
                                (zoom >= 1 ? ", " + std::to_string(int(zoom)) + "x" : ", scaled down to fit");
    ImGui::TextColored(colour(monitor_style::FAINT), "%s", caption.c_str());
}

void AssetInspector::drawArt(const ProjectFileEntry &file, const ProjectAssets &assets, CanvasTextures &textures)
{
    const BakedArt *art = assets.art(file.assetName);
    Texture *texture = Texture::find(file.assetName.c_str());
    if (art && texture && art->ninePatch)
    {
        drawNinePatch(*art, *texture, textures);
        drawReport(artReport(*art), assets.fileMessages(file.path));
    }
    else if (art && texture)
    {
        // The frames to cycle: the chosen animation's, or all.
        int first = 0, count = std::max(1, art->frameCount);
        if (!art->animations.empty())
        {
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
            if (ImGui::BeginCombo("Animation", animation_.empty() ? "(all frames)" : animation_.c_str()))
            {
                if (ImGui::Selectable("(all frames)", animation_.empty()))
                    animation_.clear();
                for (const ArtAnimation &a : art->animations)
                    if (ImGui::Selectable(a.name.c_str(), a.name == animation_))
                        animation_ = a.name;
                ImGui::EndCombo();
            }
            for (const ArtAnimation &a : art->animations)
                if (a.name == animation_)
                {
                    first = a.first;
                    count = std::max(1, a.count);
                }
        }
        // The frame now, from each frame's time (ticks at 60 per second).
        int frame = first;
        if (!art->background && count > 1)
        {
            animating_ = true;
            int total = 0;
            for (int i = 0; i < count; i++)
                total += std::max(1, size_t(first + i) < art->frameTicks.size() ? art->frameTicks[size_t(first + i)] : 6);
            int t = int(std::fmod(ImGui::GetTime() * 60.0, double(total)));
            for (int i = 0; i < count; i++)
            {
                const int ticks = std::max(1, size_t(first + i) < art->frameTicks.size() ? art->frameTicks[size_t(first + i)] : 6);
                if (t < ticks)
                {
                    frame = first + i;
                    break;
                }
                t -= ticks;
            }
        }
        if (SDL_Texture *t = textures.frame(*texture, frame, nullptr))
        {
            const float avail = ImGui::GetContentRegionAvail().x;
            const float zoom = fitZoom(art->width, art->height, avail - px(16), px(128));
            const ImVec2 size{art->width * zoom, art->height * zoom};
            const ImVec2 box{avail, size.y + px(16)};
            well(box);
            const ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::SetCursorScreenPos({p.x + std::round((avail - size.x) / 2), p.y + px(8)});
            beginPixelSampling(ImGui::GetWindowDrawList());
            ImGui::Image(ref(t), size);
            endPixelSampling(ImGui::GetWindowDrawList());
            ImGui::SetCursorScreenPos({p.x, p.y + box.y});
            const std::string caption =
                (art->background ? std::string("the whole image")
                                 : "frame " + std::to_string(frame + 1) + " of " + std::to_string(art->frameCount)) +
                (zoom >= 1 ? ", " + std::to_string(int(zoom)) + "x" : ", scaled down to fit");
            ImGui::TextColored(colour(monitor_style::FAINT), "%s", caption.c_str());
        }
        drawReport(artReport(*art), assets.fileMessages(file.path));
    }
    else
    {
        ImGui::TextColored(colour(monitor_style::ERR), "It didn't convert:");
        drawReport({}, assets.fileMessages(file.path));
    }
}

void AssetInspector::drawMap(const ProjectFileEntry &file, const std::string &absolutePath, const ProjectAssets &assets,
                             CanvasTextures &textures)
{
    // Its tile layers, drawn over each other, fitted to the panel's width.
    std::vector<const TileMapData *> layers;
    for (const std::string &name : assets.mapLayerNames())
        if (name.rfind(file.assetName + "/", 0) == 0)
            if (const TileMapData *m = TileMapData::find(name.c_str()))
                layers.push_back(m);
    if (layers.empty())
    {
        ImGui::TextColored(colour(monitor_style::ERR), "No tile layers converted.");
        drawReport({}, assets.fileMessages(file.path));
        return;
    }
    int w = 0, h = 0;
    for (const TileMapData *m : layers)
    {
        w = std::max(w, m->width() * m->tileSet().tileSize());
        h = std::max(h, m->height() * m->tileSet().tileSize());
    }
    const float avail = ImGui::GetContentRegionAvail().x;
    const float zoom = fitZoom(w, h, avail - px(16), px(320));
    const ImVec2 size{w * zoom, h * zoom}, box{avail, size.y + px(16)};
    well(box);
    const ImVec2 p = ImGui::GetCursorScreenPos(), o{p.x + std::round((avail - size.x) / 2), p.y + px(8)};
    beginPixelSampling(ImGui::GetWindowDrawList());
    for (const TileMapData *m : layers)
        if (SDL_Texture *t = textures.tileMap(*m))
            ImGui::GetWindowDrawList()->AddImage(ref(t), o,
                                                 {o.x + m->width() * m->tileSet().tileSize() * zoom,
                                                  o.y + m->height() * m->tileSet().tileSize() * zoom});
    endPixelSampling(ImGui::GetWindowDrawList());
    ImGui::Dummy(box);

    AssetReport r;
    r.facts.push_back({"Size", std::to_string(w) + " x " + std::to_string(h) + " pixels"});
    std::string names;
    for (const TileMapData *m : layers)
        names += std::string(names.empty() ? "" : ", ") + (std::strrchr(m->name(), '/') + 1) + " (" +
                 std::to_string(m->width()) + " x " + std::to_string(m->height()) + " tiles of " +
                 std::to_string(m->tileSet().tileSize()) + ")";
    r.facts.push_back({"Tile layers", names});
    // Where its layers live on the DS: compiled in, or read from the card by chunks (F8b).
    int stream = -1;
    std::vector<std::string> importErrors;
    readMapImportSettings(absolutePath, stream, importErrors); // a bad file: the build's message says why
    int streamedLayers = 0, chunks = 0, compiledBytes = 0;
    for (const TileMapData *m : layers)
        if (isLayerStreamed(m->width(), m->height(), stream))
        {
            streamedLayers++;
            chunks += ((m->width() + 31) / 32) * ((m->height() + 31) / 32);
        }
        else
            compiledBytes += m->width() * m->height() * 2;
    std::string stored = compiledBytes ? std::to_string((compiledBytes + 1023) / 1024) + " KB compiled into the program" : "";
    if (streamedLayers)
        stored += std::string(stored.empty() ? "" : "; ") + std::to_string(streamedLayers) +
                  (streamedLayers == 1 ? " layer" : " layers") + " read from the card as the camera nears, " +
                  std::to_string(chunks) + " chunks of 2 KB";
    stored += stream < 0 ? " (by size: layers past 64 cells are read from the card)"
                         : " (set by " + file.assetName + ".import.json)";
    r.facts.push_back({"Stored", stored});
    r.facts.push_back({"Its scene", "\"" + file.assetName + "\" (instance it: drag the file onto the canvas)"});
    drawReport(r, assets.fileMessages(file.path));
}

void AssetInspector::drawFont(const ProjectFileEntry &file, CanvasTextures &textures)
{
    const Font *font = file.assetName.empty() ? nullptr : Font::find(file.assetName.c_str());
    if (!font)
    {
        ImGui::TextColored(colour(monitor_style::FAINT), "(A font's .font.json shows its sample.)");
        return;
    }
    int w = 0, h = 0;
    SDL_Texture *t = textures.text(*font, "The quick brown fox: 0123456789", 0x7fff, 0, w, h);
    if (!t)
        return;
    const float avail = ImGui::GetContentRegionAvail().x;
    const float zoom = fitZoom(w, h, avail - px(16), px(96));
    const ImVec2 size{w * zoom, h * zoom}, box{avail, size.y + px(16)};
    well(box);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos({p.x + px(8), p.y + px(8)});
    beginPixelSampling(ImGui::GetWindowDrawList());
    ImGui::Image(ref(t), size);
    endPixelSampling(ImGui::GetWindowDrawList());
    ImGui::SetCursorScreenPos({p.x, p.y + box.y});
    AssetReport r;
    r.facts.push_back({"Line height", std::to_string(font->lineHeight()) + " pixels"});
    drawReport(r, {});
}

void AssetInspector::drawEffect(const std::string &absolutePath, AssetAudio &audio)
{
    auto it = effects_.find(absolutePath);
    if (it == effects_.end())
    {
        Effect e;
        std::vector<std::string> errors;
        MultiPcm recording;
        SoundImportSettings settings;
        if (readRecording(absolutePath, recording, errors) &&
            readSoundImportSettings(absolutePath, settings, errors))
        {
            e.source.rate = recording.rate;
            e.source.samples = toMono(recording.samples.data(), recording.frames(), recording.channels);
            e.converted = resample(e.source, MAX_SOUND_RATE);
            if (isStreamed(settings, recording.seconds()))
            {
                const int cap = settings.rate ? std::min(settings.rate, MAX_STREAM_RATE) : MAX_STREAM_RATE;
                e.report = streamReport(recording.seconds(), recording.rate, std::min(recording.rate, cap),
                                        settings.mono ? 1 : recording.channels);
            }
            else
                e.report = effectReport(e.source, e.converted);
        }
        else
            e.error = errors.empty() ? "it can't be read" : errors[0];
        it = effects_.emplace(absolutePath, std::move(e)).first;
    }
    const Effect &e = it->second;
    if (!e.error.empty())
    {
        ImGui::TextColored(colour(monitor_style::ERR), "%s", e.error.c_str());
        return;
    }
    if (audio.playing() ? ImGui::Button("Stop") : ImGui::Button("Play"))
    {
        if (audio.playing())
            audio.stop();
        else
            audio.play(e.converted, playError_); // a failure leaves its reason in playError_
    }
    ImGui::SameLine();
    ImGui::TextColored(colour(monitor_style::FAINT), "as the DS plays it");
    if (!playError_.empty())
        ImGui::TextColored(colour(monitor_style::ERR), "Can't play: %s", playError_.c_str());
    drawReport(e.report, {});
}

void AssetInspector::drawModel(const ProjectFileEntry &file, const std::string &absolutePath, CanvasTextures &textures)
{
    if (file.path.rfind("models/", 0) != 0)
    {
        ImGui::TextColored(colour(monitor_style::WARN), "Outside models/: the build doesn't read it.");
        return;
    }
    if (file.assetName.empty())
        ImGui::TextColored(colour(monitor_style::FAINT), "In a subfolder of models/: its meshes are \"%s/MESH\"; "
                                                         "only a model directly in models/ is a scene.",
                           file.path.substr(7, file.path.rfind('.') - 7).c_str());
    else if (modelPreview_)
    {
        modelPreview_->draw(file.assetName, textures, ImGui::GetContentRegionAvail().x);
        ImGui::TextColored(colour(monitor_style::FAINT), "Drag it into the 3D view to place it.");
    }
    // The cost, as the build converts it: again when the file changes.
    namespace fs = std::filesystem;
    const fs::path path(std::u8string(absolutePath.begin(), absolutePath.end()));
    std::error_code ec;
    const fs::file_time_type written = fs::last_write_time(path, ec);
    auto it = models_.find(absolutePath);
    if (it == models_.end() || it->second.written != written)
    {
        ModelFacts facts;
        facts.written = written;
        const size_t cut = absolutePath.size() - file.path.size();
        const std::string root = absolutePath.substr(0, cut) + "models";
        ConvertedModel model;
        std::vector<std::string> warnings;
        if (convertModelFile(root, absolutePath, ModelParts::All, model, facts.messages, warnings))
            facts.report = modelReport(model);
        facts.messages.insert(facts.messages.end(), warnings.begin(), warnings.end());
        it = models_.insert_or_assign(absolutePath, std::move(facts)).first;
    }
    drawReport(it->second.report, it->second.messages);
}

void AssetInspector::drawScene(const ProjectFileEntry &file, const std::string &absolutePath,
                               const ProjectAssets &assets, bool selected)
{
    namespace fs = std::filesystem;
    auto pathOf = [](const std::string &utf8) { return fs::path(std::u8string(utf8.begin(), utf8.end())); };
    std::error_code ec;
    const fs::file_time_type written = fs::last_write_time(pathOf(absolutePath), ec);
    if (selected || !scene_ || scene_->written != written)
    {
        SceneFacts facts;
        facts.written = written;
        std::string text;
        if (readTextFile(absolutePath, text))
        {
            // Instances: the game's scene files beside this one, then the maps' and models' scenes.
            const std::string folder = absolutePath.substr(0, absolutePath.find_last_of("/\\") + 1);
            const SceneSource sources = [&](const std::string &name) -> std::optional<std::string> {
                std::string other;
                if (readTextFile(folder + name + ".scene.json", other))
                    return other;
                return assets.convertedScene(name);
            };
            // Game types count as the engine type the editor shows them as.
            const BudgetedNodeOf kindOf = [&](const std::string &type) {
                const BudgetedNode engine = registeredBudgetedNode(type);
                if (engine != BudgetedNode::Other)
                    return engine;
                const TypeInfo *base = assets.gameTypes().constructibleBase(type);
                return base ? registeredBudgetedNode(base->name) : BudgetedNode::Other;
            };
            const SceneBudget budget =
                sceneBudget(text, sources, registeredSceneBudgetBook(), projectVramRecipe(), kindOf);
            facts.report = sceneReport(budget);
            for (const std::string &e : budget.errors)
                facts.messages.push_back("error: " + e);
        }
        scene_ = std::move(facts);
    }
    if (scene_->report.facts.empty() && scene_->messages.empty())
        return;
    ImGui::TextColored(colour(monitor_style::FAINT), "Everything in %s at once, as the build counts it:",
                       file.name.c_str());
    drawReport(scene_->report, scene_->messages);
}

void AssetInspector::drawReport(const AssetReport &report, const std::vector<std::string> &messages)
{
    ImGui::Spacing();
    if (!report.facts.empty() && ImGui::BeginTable("##facts", 2, ImGuiTableFlags_SizingStretchProp))
    {
        ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 6);
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
        for (const AssetFact &f : report.facts)
        {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextColored(colour(monitor_style::MUTED), "%s", f.label.c_str());
            ImGui::TableNextColumn();
            ImGui::TextWrapped("%s", f.value.c_str());
        }
        ImGui::EndTable();
    }
    for (const std::string &w : report.warnings)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, colour(monitor_style::WARN));
        ImGui::TextWrapped("%s", w.c_str());
        ImGui::PopStyleColor();
    }
    for (const std::string &m : messages)
    {
        const bool error = m.find("error") != std::string::npos;
        ImGui::PushStyleColor(ImGuiCol_Text, colour(error ? monitor_style::ERR : monitor_style::WARN));
        ImGui::TextWrapped("%s", m.c_str());
        ImGui::PopStyleColor();
    }
}
