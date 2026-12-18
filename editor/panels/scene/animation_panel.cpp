#include "editor/panels/scene/animation_panel.h"

#include "editor/canvas/preview/animation_preview.h"
#include "editor/canvas/preview/keyframe_preview.h"
#include "editor/document/scene_queries/node_values.h"
#include "editor/document/scene_queries/scene_paths.h"
#include "editor/document/value_edits/set_properties_command.h"
#include "editor/project/node_types/animatable_members.h"
#include "editor/widgets/editor_checkbox.h"
#include "editor/widgets/editor_metrics.h"
#include "editor/widgets/panel_focus.h"
#include "editor/widgets/text_input.h"
#include "editor/widgets/toolbar_tooltip.h"
#include "duality/asset_pipeline/project/text_file.h"
#include "duality/asset_pipeline/project/utf8_path.h"
#include "duality/asset_pipeline/scenes/runtime_keyframes.h"
#include "duality/pc_tools/monitor/monitor_style.h"

#include "imgui.h"
#include "imgui_internal.h" // SetItemKeyOwner: Ctrl+wheel zooms instead of scrolling the rows

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace {

constexpr int FPS = AnimationFile::FPS;

ImVec4 colour(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }

std::string timeText(int frame)
{
    char s[48];
    std::snprintf(s, sizeof s, "%.2f s \xC2\xB7 f%d", double(frame) / FPS, frame); // "1.25 s · f75"
    return s;
}

// A key's value as one short line, for tooltips.
std::string valueText(const OrderedJson &v)
{
    std::string s = v.is_null() ? "" : v.dump();
    for (size_t i = 0; i + 1 < s.size(); i++)
        if (s[i] == ',' && s[i + 1] != ' ')
            s.insert(i + 1, " ");
    return s;
}

// The message without the file's path in front ("animations/x.anim.json: error: ...").
std::string shortError(const std::string &e)
{
    const size_t at = e.find(": error: ");
    return at == std::string::npos ? e : e.substr(at + 9);
}

// The catalog's entry for `property` along `type`'s chain; nullptr if none.
const CatalogMember *findMember(const TypeCatalog &catalog, const std::string &type, const std::string &property)
{
    for (const CatalogType *t : catalog.chain(type))
        for (const CatalogMember &m : t->properties)
            if (m.name == property)
                return &m;
    return nullptr;
}

// The node's value of `property` as the scene shows it: set here, by its instanced scene, or the default.
OrderedJson sceneValue(const AnimationPanelContext &c, int node, const std::string &property)
{
    const NodeValues v = resolveNodeValues(c.doc->file(), node, "", c.sources);
    if (v.own.contains(property))
        return v.own[property];
    if (v.inherited.contains(property))
        return v.inherited[property];
    const CatalogMember *m = findMember(c.catalog, v.type, property);
    return m ? m->defaultValue : OrderedJson();
}

void diamond(ImDrawList *draw, ImVec2 at, float r, ImU32 fill, ImU32 edge)
{
    const ImVec2 p[4] = {{at.x, at.y - r}, {at.x + r, at.y}, {at.x, at.y + r}, {at.x - r, at.y}};
    draw->AddConvexPolyFilled(p, 4, fill);
    draw->AddPolyline(p, 4, edge, ImDrawFlags_Closed, 1.0f);
}

} // namespace

// --- The player and its file ----------------------------------------------------------------------

AnimationFile *AnimationPanel::file()
{
    auto it = hasPlayer_ ? files_.find(library_) : files_.end();
    return it == files_.end() ? nullptr : &it->second;
}

const AnimationFile *AnimationPanel::file() const
{
    auto it = hasPlayer_ ? files_.find(library_) : files_.end();
    return it == files_.end() ? nullptr : &it->second;
}

std::string AnimationPanel::playerBase() const
{
    const size_t slash = playerPath_.rfind('/');
    return slash == std::string::npos ? "" : playerPath_.substr(0, slash);
}

void AnimationPanel::followSelection(const AnimationPanelContext &c)
{
    if (c.doc != doc_ && !pinned_)
    {
        if (hasPlayer_)
            stopPreview();
        hasPlayer_ = false;
        doc_ = c.doc;
    }
    if (!c.doc || (pinned_ && hasPlayer_) || c.doc->selected < 0 || !c.doc->selectedInner.empty())
        return;
    const NodeValues v = resolveNodeValues(c.doc->file(), c.doc->selected, "", c.sources);
    if (!c.catalog.isA(v.type, "AnimationPlayer"))
        return;
    const std::string path = c.doc->nodePath(c.doc->selected);
    if (hasPlayer_ && doc_ == c.doc && path == playerPath_)
        return;
    stopPreview();
    doc_ = c.doc;
    hasPlayer_ = true;
    playerPath_ = path;
    showTab_ = true;
    animation_ = 0;
    playhead_ = 0;
    selection_.clear();
    fit_ = true;
}

void AnimationPanel::select(int animation)
{
    stopPreview();
    animation_ = animation;
    selection_.clear();
    playhead_ = 0;
    fit_ = true;
}

void AnimationPanel::setPlayhead(double frame)
{
    const AnimationFile *f = file();
    playhead_ = std::clamp(frame, 0.0, f ? double(f->length(animation_)) : 0.0);
    previewing_ = true;
}

void AnimationPanel::stopPreview()
{
    playing_ = false;
    if (previewing_)
        resetPreview_ = true;
    previewing_ = false;
    applied_.clear();
}

void AnimationPanel::syncRuntime(const AnimationPanelContext &c)
{
    AnimationFile *f = file();
    if (!f || runtimeRevision_[library_] == f->revision())
        return;
    std::vector<std::string> errors;
    c.keyframes.setLibrary(library_, f->path(), f->text(), errors);
    convertErrors_[library_] = errors;
    runtimeRevision_[library_] = f->revision();
    libraryChanged_ = true;
}

bool AnimationPanel::takePreviewReset()
{
    const bool reset = resetPreview_;
    resetPreview_ = false;
    return reset;
}

bool AnimationPanel::takeLibraryChanged()
{
    const bool changed = libraryChanged_;
    libraryChanged_ = false;
    return changed;
}

void AnimationPanel::applyPreview(const SceneDocument *shown, PreviewScene &preview, const RuntimeKeyframes &keyframes)
{
    const AnimationFile *f = file();
    if (!previewing_ || !f || shown != doc_ || animation_ >= f->animationCount())
        return;
    const KeyframeAnimation *a = keyframes.find(library_ + "/" + f->animationName(animation_));
    if (!a)
    {
        applied_.clear(); // the file doesn't convert: the panel says why
        return;
    }
    applied_ = applyKeyframesAt(preview, playerPath_, *a, fx12::fromRaw(int32_t(std::lround(playhead_ * 4096))));
}

bool AnimationPanel::keying(const SceneDocument *doc) const
{
    const AnimationFile *f = file();
    return f && doc && doc == doc_ && !playerPath_.empty() && animation_ < f->animationCount();
}

bool AnimationPanel::keyProperty(const std::string &nodePath, const std::string &type, const std::string &property,
                                 const OrderedJson &value, OutputLog &log)
{
    AnimationFile *f = file();
    if (!f || playerPath_.empty())
        return false;
    const std::string node = scene_paths::relativePath(playerBase(), nodePath);
    if (!f->keyProperty(animation_, node, type, property, int(std::lround(playhead_)), value))
    {
        log.warning("Can't key " + property + " at " + timeText(int(std::lround(playhead_))));
        return false;
    }
    previewing_ = true;
    return true;
}

bool AnimationPanel::canUndo() const { return file() && file()->canUndo(); }
bool AnimationPanel::canRedo() const { return file() && file()->canRedo(); }

void AnimationPanel::undo()
{
    if (AnimationFile *f = file())
    {
        f->undo();
        selection_.clear();
        animation_ = std::min(animation_, std::max(0, f->animationCount() - 1));
    }
}

void AnimationPanel::redo()
{
    if (AnimationFile *f = file())
    {
        f->redo();
        selection_.clear();
        animation_ = std::min(animation_, std::max(0, f->animationCount() - 1));
    }
}

bool AnimationPanel::saveAll(OutputLog &log)
{
    bool ok = true;
    for (auto &[library, f] : files_)
    {
        if (!f.isDirty())
            continue;
        std::string error;
        if (f.save(error))
            log.info("Saved " + f.path());
        else
        {
            log.error(error);
            ok = false;
        }
    }
    return ok;
}

bool AnimationPanel::anyDirty() const
{
    for (const auto &[library, f] : files_)
        if (f.isDirty())
            return true;
    return false;
}

void AnimationPanel::projectClosed()
{
    stopPreview();
    files_.clear();
    fileErrors_.clear();
    runtimeRevision_.clear();
    convertErrors_.clear();
    hasPlayer_ = false;
    pinned_ = false;
    doc_ = nullptr;
}

// --- Drawing --------------------------------------------------------------------------------------

void AnimationPanel::draw(const AnimationPanelContext &c)
{
    followSelection(c);
    // A player newly selected: its tab comes to the front of its dock, without taking the keyboard
    // focus (the scene tree keeps its arrow keys).
    if (showTab_)
    {
        if (ImGuiWindow *w = ImGui::FindWindowByName(WINDOW_ID); w && w->DockNode && w->DockNode->TabBar)
            w->DockNode->TabBar->NextSelectedTabId = w->TabId;
        showTab_ = false;
    }
    if (!ImGui::Begin(WINDOW_ID))
    {
        focused_ = false;
        ImGui::End();
        return;
    }
    focused_ = panelHasFocus();

    // The player still there? (deleted, renamed, or its scene closed)
    if (hasPlayer_ && (doc_ != c.doc || scene_paths::find(c.doc->file(), playerPath_) < 0) && !pinned_)
        hasPlayer_ = false;
    if (!hasPlayer_ || c.projectFolder.empty())
    {
        ImGui::TextDisabled("Select an AnimationPlayer.");
        outlineFocusedPanel();
        ImGui::End();
        return;
    }
    if (doc_ != c.doc || scene_paths::find(c.doc->file(), playerPath_) < 0)
    {
        ImGui::TextDisabled(doc_ == c.doc ? "The pinned player is gone." : "The pinned player is in another scene's tab.");
        ImGui::SameLine(0, editor_metrics::betweenGroups());
        if (ImGui::SmallButton("Unpin"))
            pinned_ = false;
        outlineFocusedPanel();
        ImGui::End();
        return;
    }
    if (playerPath_.empty())
    {
        ImGui::TextDisabled("A player at the scene's root has no parent for its tracks' paths: put it under a node.");
        outlineFocusedPanel();
        ImGui::End();
        return;
    }

    const int playerNode = scene_paths::find(c.doc->file(), playerPath_);
    {
        std::string library;
        const NodeValues v = resolveNodeValues(c.doc->file(), playerNode, "", c.sources);
        for (const OrderedJson *props : {&v.own, &v.inherited})
            if (library.empty() && props->contains("library") && (*props)["library"].is_string())
                library = (*props)["library"].get<std::string>();
        if (library != library_)
        {
            stopPreview();
            library_ = library;
            animation_ = 0;
            selection_.clear();
            fit_ = true;
        }
    }
    // The file, read once.
    const std::string path = c.projectFolder + "/animations/" + library_ + ".anim.json";
    std::error_code ec;
    if (!library_.empty() && !files_.count(library_) && !fileErrors_.count(library_) &&
        std::filesystem::exists(utf8Path(path), ec))
    {
        std::string text, error;
        AnimationFile f;
        if (!readTextFile(path, text))
            fileErrors_[library_] = "Can't read " + path;
        else if (!f.loadText(path, text, error))
            fileErrors_[library_] = error;
        else
            files_[library_] = std::move(f);
    }
    AnimationFile *f = file();
    if (!f)
    {
        drawNoFile(c, library_);
        outlineFocusedPanel();
        ImGui::End();
        return;
    }
    syncRuntime(c);
    if (f->animationCount() == 0)
    {
        ImGui::TextDisabled("The file has no animations.");
        ImGui::SameLine(0, editor_metrics::betweenGroups());
        if (ImGui::SmallButton("New animation"))
            select(f->addAnimation("Animation"));
        outlineFocusedPanel();
        ImGui::End();
        return;
    }
    animation_ = std::clamp(animation_, 0, f->animationCount() - 1);

    if (playing_)
    {
        playhead_ += ImGui::GetIO().DeltaTime * FPS;
        const int length = f->length(animation_);
        if (playhead_ >= length)
        {
            if (f->loops(animation_))
                playhead_ = std::fmod(playhead_, double(length));
            else
            {
                playhead_ = length;
                playing_ = false;
            }
        }
    }

    drawTopBar(c, *f);
    drawKeyStrip(c, *f);
    drawTimeline(c, *f);
    outlineFocusedPanel();
    ImGui::End();
}

void AnimationPanel::drawNoFile(const AnimationPanelContext &c, const std::string &library)
{
    const std::string playerName = playerPath_.substr(playerPath_.rfind('/') + 1);
    if (fileErrors_.count(library))
    {
        ImGui::TextColored(colour(monitor_style::ERR), "%s", fileErrors_[library].c_str());
        if (ImGui::SmallButton("Read it again"))
            fileErrors_.erase(library);
        return;
    }
    if (!library.empty() && !animationsOf(library).empty())
    {
        ImGui::TextDisabled("%s plays model '%s''s animations: the Inspector lists them.", playerName.c_str(),
                            library.c_str());
        return;
    }
    const auto createFile = [&](const std::string &name) {
        const std::string filePath = c.projectFolder + "/animations/" + name + ".anim.json";
        std::error_code ec;
        std::filesystem::create_directories(utf8Path(filePath).parent_path(), ec);
        AnimationFile f;
        f.create(filePath);
        std::string error;
        if (!f.save(error))
        {
            c.log.error(error);
            return;
        }
        c.log.info("Made " + filePath);
        files_[name] = std::move(f);
        fileErrors_.erase(name);
        if (name != library_)
        {
            OrderedJson values = OrderedJson::object();
            values["library"] = name;
            c.doc->execute(std::make_unique<SetPropertiesCommand>(scene_paths::find(c.doc->file(), playerPath_), "",
                                                                  values, "Set library"));
        }
    };
    if (!library.empty())
    {
        ImGui::TextDisabled("animations/%s.anim.json doesn't exist.", library.c_str());
        ImGui::SameLine(0, editor_metrics::betweenGroups());
        if (ImGui::SmallButton("Make it"))
            createFile(library);
        return;
    }
    ImGui::TextDisabled("%s has no animation file. New file: animations/", playerName.c_str());
    ImGui::SameLine(0, 0);
    if (newLibrary_.empty())
        newLibrary_ = c.doc->sceneName().empty() ? "animations" : c.doc->sceneName();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
    textInput("##library", newLibrary_);
    ImGui::SameLine(0, 0);
    ImGui::TextDisabled(".anim.json");
    ImGui::SameLine(0, editor_metrics::betweenGroups());
    const bool valid = !newLibrary_.empty() && newLibrary_.find_first_of("\\:*?\"<>|. ") == std::string::npos;
    ImGui::BeginDisabled(!valid);
    if (ImGui::SmallButton("Make it"))
        createFile(newLibrary_);
    ImGui::EndDisabled();
}

void AnimationPanel::drawTopBar(const AnimationPanelContext &c, AnimationFile &f)
{
    const float gap = editor_metrics::inGroup(), groupGap = editor_metrics::betweenGroups();
    // Pin.
    if (pinned_)
        ImGui::PushStyleColor(ImGuiCol_Button, colour(monitor_style::TOP & 0x80FFFFFFu));
    if (ImGui::Button(pinned_ ? "Pinned" : "Pin"))
        pinned_ = !pinned_;
    if (pinned_)
        ImGui::PopStyleColor();
    toolbarTooltip("animation.pin");
    ImGui::SameLine(0, gap);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(colour(monitor_style::MUTED), "%s", playerPath_.substr(playerPath_.rfind('/') + 1).c_str());

    // The animation, and New / Rename / Delete.
    ImGui::SameLine(0, groupGap);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9);
    if (ImGui::BeginCombo("##animation", f.animationName(animation_).c_str()))
    {
        for (int a = 0; a < f.animationCount(); a++)
            if (ImGui::Selectable(f.animationName(a).c_str(), a == animation_) && a != animation_)
                select(a);
        ImGui::EndCombo();
    }
    toolbarTooltip("animation.choose");
    const auto namePopup = [&](const char *id, const char *button, auto &&apply) {
        if (ImGui::BeginPopup(id))
        {
            if (ImGui::IsWindowAppearing())
                ImGui::SetKeyboardFocusHere();
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10);
            const bool enter = textInput("##name", nameField_, ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::SameLine(0, gap);
            if ((ImGui::Button(button) || enter) && apply())
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
    };
    ImGui::SameLine(0, gap);
    if (ImGui::Button("New"))
    {
        nameField_.clear();
        ImGui::OpenPopup("new animation");
    }
    toolbarTooltip("animation.new");
    namePopup("new animation", "Add", [&] {
        const int a = f.addAnimation(nameField_);
        if (a >= 0)
            select(a);
        return a >= 0;
    });
    ImGui::SameLine(0, gap);
    if (ImGui::Button("Rename"))
    {
        nameField_ = f.animationName(animation_);
        ImGui::OpenPopup("rename animation");
    }
    toolbarTooltip("animation.rename");
    namePopup("rename animation", "Rename", [&] { return f.renameAnimation(animation_, nameField_); });
    ImGui::SameLine(0, gap);
    ImGui::BeginDisabled(f.animationCount() < 2); // the converter wants at least one
    if (ImGui::Button("Delete"))
    {
        f.removeAnimation(animation_);
        select(std::max(0, animation_ - 1));
    }
    ImGui::EndDisabled();
    toolbarTooltip("animation.delete", ImGuiHoveredFlags_AllowWhenDisabled);

    // Length and loop.
    ImGui::SameLine(0, groupGap);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Length");
    ImGui::SameLine(0, gap);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4.5f);
    if (!ImGui::IsItemActive())
        lengthField_ = double(f.length(animation_)) / FPS;
    ImGui::InputDouble("##length", &lengthField_, 0, 0, "%.2f s");
    if (ImGui::IsItemDeactivatedAfterEdit())
        f.setLength(animation_, std::clamp(int(std::lround(lengthField_ * FPS)), 1, 65535));
    toolbarTooltip("animation.length");
    ImGui::SameLine(0, gap);
    bool loop = f.loops(animation_);
    if (editor_checkbox::draw("Loop", &loop))
        f.setLoop(animation_, loop);
    toolbarTooltip("animation.loop");

    // Play.
    ImGui::SameLine(0, groupGap);
    if (ImGui::Button("|<"))
        setPlayhead(0);
    toolbarTooltip("animation.start");
    ImGui::SameLine(0, gap);
    if (ImGui::Button(playing_ ? "Pause" : "Play", {ImGui::CalcTextSize("Pause").x + ImGui::GetStyle().FramePadding.x * 2, 0}))
    {
        if (!playing_ && playhead_ >= f.length(animation_) && !f.loops(animation_))
            playhead_ = 0;
        playing_ = !playing_;
        previewing_ = true;
    }
    toolbarTooltip("animation.play");
    ImGui::SameLine(0, gap);
    ImGui::BeginDisabled(!previewing_);
    if (ImGui::Button("Stop"))
    {
        stopPreview();
        playhead_ = 0;
    }
    ImGui::EndDisabled();
    toolbarTooltip("animation.stop", ImGuiHoveredFlags_AllowWhenDisabled);
    ImGui::SameLine(0, groupGap);
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(colour(previewing_ ? monitor_style::TOP : monitor_style::MUTED), "%s",
                       timeText(int(std::lround(playhead_))).c_str());
    if (f.isDirty())
    {
        ImGui::SameLine(0, groupGap);
        ImGui::TextColored(colour(monitor_style::MUTED), "unsaved");
    }

    // Why the preview can't show it.
    const std::vector<std::string> &errors = convertErrors_[library_];
    if (!errors.empty())
    {
        ImGui::TextColored(colour(monitor_style::ERR), "%s", shortError(errors[0]).c_str());
        if (ImGui::IsItemHovered() && errors.size() > 1)
        {
            ImGui::BeginTooltip();
            for (const std::string &e : errors)
                ImGui::TextUnformatted(shortError(e).c_str());
            ImGui::EndTooltip();
        }
    }
    (void)c;
}

void AnimationPanel::drawKeyStrip(const AnimationPanelContext &c, AnimationFile &f)
{
    const float gap = editor_metrics::inGroup(), groupGap = editor_metrics::betweenGroups();
    // Drop keys that no longer exist (after an undo, a shorter length).
    selection_.erase(std::remove_if(selection_.begin(), selection_.end(),
                                    [&](const AnimationKeyRef &r) {
                                        return r.track >= f.trackCount(animation_) ||
                                               r.key >= int(f.keys(animation_, r.track).size());
                                    }),
                     selection_.end());
    if (selection_.empty())
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("Select a key to edit it here; right-click a key or a row for its menu.");
        return;
    }
    const AnimationKeyRef first = selection_[0];
    const AnimationTrackInfo track = f.track(animation_, first.track);
    const AnimationKeyInfo key = f.keys(animation_, first.track)[size_t(first.key)];
    ImGui::AlignTextToFramePadding();
    if (selection_.size() == 1)
    {
        ImGui::TextColored(colour(monitor_style::MUTED), "%s \xC2\xB7 %s", track.node.c_str(), track.member.c_str());
        ImGui::SameLine(0, groupGap);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Frame");
        ImGui::SameLine(0, gap);
        int frame = key.frame;
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4);
        ImGui::InputInt("##frame", &frame, 0, 0);
        if (ImGui::IsItemDeactivatedAfterEdit() && frame != key.frame)
        {
            const int to = std::clamp(frame, 0, f.length(animation_));
            if (f.moveKeys(animation_, selection_, to - key.frame))
                for (int k = 0; k < int(f.keys(animation_, first.track).size()); k++)
                    if (f.keys(animation_, first.track)[size_t(k)].frame == to)
                        selection_ = {{first.track, k}};
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", timeText(key.frame).c_str());
        if (!track.method)
        {
            ImGui::SameLine(0, groupGap);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Value");
            ImGui::SameLine(0, gap);
            if (const CatalogMember *m = findMember(c.catalog, track.type, track.member))
            {
                ImGui::PushItemWidth(ImGui::GetFontSize() * 12);
                ImGui::BeginGroup();
                if (std::optional<OrderedJson> v = valueEditor_.draw(*m, key.value, c.catalog, c.choices))
                {
                    f.setKeyValue(animation_, first, *v);
                    previewing_ = true;
                }
                ImGui::EndGroup();
                ImGui::PopItemWidth();
            }
            else
                ImGui::TextUnformatted(valueText(key.value).c_str());
        }
    }
    else
        ImGui::Text("%d keys", int(selection_.size()));
    if (track.method && selection_.size() == 1)
        return;
    // The curve to the next key.
    const auto curveCombo = [&](const char *id, const std::string &current, const std::vector<std::string> &names,
                                bool trans) {
        ImGui::SameLine(0, gap);
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 5);
        if (ImGui::BeginCombo(id, current.c_str()))
        {
            for (const std::string &n : names)
                if (ImGui::Selectable(n.c_str(), n == current))
                    f.setCurve(animation_, selection_, trans ? n : key.trans, trans ? key.ease : n);
            ImGui::EndCombo();
        }
    };
    ImGui::SameLine(0, groupGap);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Curve");
    curveCombo("##trans", key.trans, AnimationFile::transNames(), true);
    curveCombo("##ease", key.ease, AnimationFile::easeNames(), false);
}

void AnimationPanel::keyMenu(AnimationFile &f)
{
    if (ImGui::BeginPopup("key menu"))
    {
        const AnimationKeyRef first = selection_.empty() ? AnimationKeyRef{0, 0} : selection_[0];
        const bool valueKeys = !selection_.empty() && !f.track(animation_, first.track).method;
        if (valueKeys)
        {
            const AnimationKeyInfo key = f.keys(animation_, first.track)[size_t(first.key)];
            if (ImGui::BeginMenu("Curve"))
            {
                for (const std::string &n : AnimationFile::transNames())
                    if (ImGui::MenuItem(n.c_str(), nullptr, n == key.trans))
                        f.setCurve(animation_, selection_, n, key.ease);
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Ease"))
            {
                for (const std::string &n : AnimationFile::easeNames())
                    if (ImGui::MenuItem(n.c_str(), nullptr, n == key.ease))
                        f.setCurve(animation_, selection_, key.trans, n);
                ImGui::EndMenu();
            }
        }
        if (ImGui::MenuItem("Move the playhead here") && !selection_.empty())
            setPlayhead(f.keys(animation_, first.track)[size_t(first.key)].frame);
        if (ImGui::MenuItem(selection_.size() > 1 ? "Delete keys" : "Delete key", "Delete"))
        {
            f.removeKeys(animation_, selection_);
            selection_.clear();
        }
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("row menu"))
    {
        if (menuTrack_ >= 0 && menuTrack_ < f.trackCount(animation_))
        {
            const AnimationTrackInfo track = f.track(animation_, menuTrack_);
            if (ImGui::MenuItem(("Add a key at " + timeText(menuFrame_)).c_str()))
            {
                // The value the track has just before, so the curve starts flat; the strip changes it.
                OrderedJson value;
                for (const AnimationKeyInfo &k : f.keys(animation_, menuTrack_))
                    if (value.is_null() || k.frame <= menuFrame_)
                        value = k.value;
                f.setKey(animation_, menuTrack_, menuFrame_, track.method ? OrderedJson() : value);
                for (int k = 0; k < int(f.keys(animation_, menuTrack_).size()); k++)
                    if (f.keys(animation_, menuTrack_)[size_t(k)].frame == menuFrame_)
                        selection_ = {{menuTrack_, k}};
            }
            if (!track.method && ImGui::MenuItem("Step (hold each key, no blending)", nullptr, track.step))
                f.setStep(animation_, menuTrack_, !track.step);
            if (ImGui::MenuItem("Remove track"))
            {
                f.removeTrack(animation_, menuTrack_);
                selection_.clear();
            }
        }
        ImGui::EndPopup();
    }
}

void AnimationPanel::drawTimeline(const AnimationPanelContext &c, AnimationFile &f)
{
    ImGuiIO &io = ImGui::GetIO();
    ImDrawList *draw = ImGui::GetWindowDrawList();
    const float rowH = ImGui::GetFrameHeight();
    const float nameW = std::round(ImGui::GetFontSize() * 14);
    const int length = f.length(animation_);
    const float avail = ImGui::GetContentRegionAvail().x;
    const ImVec2 rulerAt = ImGui::GetCursorScreenPos();
    const float timeX = rulerAt.x + nameW, timeW = std::max(avail - nameW, 8.0f);
    if (fit_)
    {
        pixelsPerFrame_ = std::clamp(timeW * 0.95f / float(length), 0.25f, 40.0f);
        scroll_ = 0;
        fit_ = false;
    }
    const auto xOf = [&](double frame) { return timeX + float((frame - scroll_) * pixelsPerFrame_); };
    const auto frameAt = [&](float x) { return scroll_ + double(x - timeX) / pixelsPerFrame_; };
    const auto zoomAndPan = [&] {
        if (!ImGui::IsItemHovered())
            return;
        if (io.KeyCtrl && io.MouseWheel != 0)
        {
            ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
            const double under = frameAt(io.MousePos.x);
            pixelsPerFrame_ = std::clamp(pixelsPerFrame_ * std::pow(1.2f, io.MouseWheel), 0.25f, 40.0f);
            scroll_ = under - double(io.MousePos.x - timeX) / pixelsPerFrame_;
        }
        if (io.MouseWheelH != 0)
            scroll_ -= io.MouseWheelH * 40 / pixelsPerFrame_;
        scroll_ = std::clamp(scroll_, 0.0, double(length));
    };

    // The ruler: seconds, with a frame tick when they're far enough apart. Click or drag to scrub.
    ImGui::TextDisabled("Tracks");
    ImGui::SetCursorScreenPos({timeX, rulerAt.y});
    ImGui::InvisibleButton("ruler", {timeW, rowH});
    zoomAndPan();
    if (ImGui::IsItemActive())
        setPlayhead(std::round(frameAt(io.MousePos.x)));
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Click or drag to see the animation at that moment. Ctrl+wheel zooms.");
    {
        draw->PushClipRect({timeX, rulerAt.y}, {timeX + timeW, rulerAt.y + rowH}, true);
        draw->AddRectFilled({timeX, rulerAt.y}, {timeX + timeW, rulerAt.y + rowH}, monitor_style::SUNK);
        static constexpr int STEPS[] = {1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 1800, 3600};
        int major = STEPS[std::size(STEPS) - 1];
        for (int s : STEPS)
            if (s * pixelsPerFrame_ >= ImGui::CalcTextSize("00.00 s").x * 1.4f)
            {
                major = s;
                break;
            }
        const int firstFrame = std::max(0, int(scroll_)), lastFrame = std::min(length, int(frameAt(timeX + timeW)) + 1);
        for (int fr = firstFrame; fr <= lastFrame; fr++)
        {
            const float x = std::round(xOf(fr));
            if (fr % major == 0)
            {
                draw->AddLine({x, rulerAt.y + rowH * 0.45f}, {x, rulerAt.y + rowH}, monitor_style::MUTED);
                char label[16];
                if (major % FPS == 0)
                    std::snprintf(label, sizeof label, "%d s", fr / FPS);
                else
                    std::snprintf(label, sizeof label, "%.2f", double(fr) / FPS);
                draw->AddText({x + 3, rulerAt.y}, monitor_style::MUTED, label);
            }
            else if (pixelsPerFrame_ >= 4)
                draw->AddLine({x, rulerAt.y + rowH * 0.75f}, {x, rulerAt.y + rowH}, monitor_style::FAINT);
        }
        draw->PopClipRect();
    }

    // The rows, scrolling under the ruler; "+ Track" stays below them.
    const float footer = rowH + ImGui::GetStyle().ItemSpacing.y;
    ImGui::SetCursorScreenPos({rulerAt.x, rulerAt.y + rowH});
    ImGui::BeginChild("rows", {avail, std::max(ImGui::GetContentRegionAvail().y - footer, rowH)});
    ImDrawList *rows = ImGui::GetWindowDrawList();
    const ImVec2 clipMin = ImGui::GetWindowPos(), clipMax = {clipMin.x + ImGui::GetWindowWidth(),
                                                             clipMin.y + ImGui::GetWindowHeight()};
    const float r = std::round(rowH * 0.3f);
    bool openKeyMenu = false, openRowMenu = false;
    // Where the dragged keys go: the whole selection stops at the animation's ends.
    int dragBy = 0;
    if (draggingKeys_ && !selection_.empty())
    {
        int lowest = length, highest = 0;
        for (const AnimationKeyRef &k : selection_)
        {
            const int fr = f.keys(animation_, k.track)[size_t(k.key)].frame;
            lowest = std::min(lowest, fr);
            highest = std::max(highest, fr);
        }
        dragBy = std::clamp(dragFrames_, -lowest, length - highest);
    }
    for (int t = 0; t < f.trackCount(animation_); t++)
    {
        ImGui::PushID(t);
        const AnimationTrackInfo track = f.track(animation_, t);
        const std::vector<AnimationKeyInfo> keys = f.keys(animation_, t);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float mid = at.y + rowH * 0.5f;
        if (t % 2)
            rows->AddRectFilled(at, {at.x + avail, at.y + rowH}, monitor_style::RAISED);
        const bool fits = applied_.empty() || (t < int(applied_.size()) && applied_[size_t(t)]);

        // The name: node · member, and its kind.
        ImGui::InvisibleButton("name", {nameW - rowH, rowH});
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
        {
            menuTrack_ = t;
            menuFrame_ = int(std::lround(playhead_));
            openRowMenu = true;
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
            ImGui::SetTooltip("%s (%s): %s%s%s", track.node.c_str(), track.type.c_str(), track.member.c_str(),
                              track.method ? ", a method called at each key"
                              : track.step ? ", held from key to key"
                                           : ", blended from key to key",
                              fits ? "" : "\nNot in this scene: no such node there, or not that type.");
        {
            const std::string label = track.node + " \xC2\xB7 " + track.member;
            const char *kind = track.method ? "call" : track.step ? "step" : "value";
            const float kindW = ImGui::CalcTextSize(kind).x;
            const float textY = at.y + ImGui::GetStyle().FramePadding.y;
            const float labelEnd = at.x + nameW - rowH - kindW - editor_metrics::betweenGroups();
            ImGui::PushStyleColor(ImGuiCol_Text, colour(fits ? monitor_style::INK : monitor_style::ERR));
            ImGui::RenderTextEllipsis(rows, {at.x + editor_metrics::inGroup(), textY}, {labelEnd, at.y + rowH},
                                      labelEnd, label.c_str(), nullptr, nullptr);
            ImGui::PopStyleColor();
            rows->AddText({labelEnd + editor_metrics::inGroup(), textY}, fits ? monitor_style::FAINT : monitor_style::ERR,
                          kind);
        }
        ImGui::SameLine(0, 0);
        if (ImGui::Button("x", {rowH, rowH}))
        {
            f.removeTrack(animation_, t);
            selection_.clear();
            ImGui::PopID();
            break;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Remove the track");

        // The lane.
        ImGui::SameLine(0, 0);
        ImGui::InvisibleButton("lane", {timeW, rowH}, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        zoomAndPan();
        const bool laneHovered = ImGui::IsItemHovered();
        int hovered = -1;
        if (laneHovered)
            for (int k = 0; k < int(keys.size()); k++)
                if (std::fabs(xOf(keys[size_t(k)].frame) - io.MousePos.x) <= r + 2)
                    hovered = k;
        const auto isSelected = [&](int k) {
            return std::find(selection_.begin(), selection_.end(), AnimationKeyRef{t, k}) != selection_.end();
        };
        if (ImGui::IsItemClicked(ImGuiMouseButton_Left))
        {
            if (hovered >= 0)
            {
                if (io.KeyShift)
                {
                    if (isSelected(hovered))
                        selection_.erase(std::find(selection_.begin(), selection_.end(), AnimationKeyRef{t, hovered}));
                    else
                        selection_.push_back({t, hovered});
                }
                else if (!isSelected(hovered))
                    selection_ = {{t, hovered}};
                draggingKeys_ = isSelected(hovered);
                dragStartX_ = io.MousePos.x;
                dragFrames_ = 0;
                setPlayhead(keys[size_t(hovered)].frame);
            }
            else if (!io.KeyShift)
                selection_.clear();
        }
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
        {
            if (hovered >= 0)
            {
                if (!isSelected(hovered))
                    selection_ = {{t, hovered}};
                openKeyMenu = true;
            }
            else
            {
                menuTrack_ = t;
                menuFrame_ = std::clamp(int(std::lround(frameAt(io.MousePos.x))), 0, length);
                openRowMenu = true;
            }
        }
        if (hovered >= 0 && !draggingKeys_ && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
        {
            const AnimationKeyInfo &k = keys[size_t(hovered)];
            if (track.method)
                ImGui::SetTooltip("%s: calls %s", timeText(k.frame).c_str(), track.member.c_str());
            else
                ImGui::SetTooltip("%s: %s\nThen %s %s to the next key", timeText(k.frame).c_str(),
                                  valueText(k.value).c_str(), k.trans.c_str(), k.ease.c_str());
        }

        // Its keys, and what happens between them: a line where the value blends, a stair where it holds.
        rows->PushClipRect({timeX, std::max(at.y, clipMin.y)}, {timeX + timeW, std::min(at.y + rowH, clipMax.y)}, true);
        rows->AddRectFilled({xOf(length), at.y}, {timeX + timeW, at.y + rowH}, monitor_style::SUNK);
        const auto keyX = [&](int k) {
            return xOf(keys[size_t(k)].frame + (draggingKeys_ && isSelected(k) ? dragBy : 0));
        };
        if (!track.method)
            for (int k = 0; k + 1 < int(keys.size()); k++)
            {
                const float x0 = keyX(k), x1 = keyX(k + 1);
                if (track.step)
                {
                    rows->AddLine({x0, mid + r * 0.6f}, {x1, mid + r * 0.6f}, monitor_style::MUTED);
                    rows->AddLine({x1, mid + r * 0.6f}, {x1, mid - r * 0.6f}, monitor_style::MUTED);
                }
                else
                    rows->AddLine({x0, mid}, {x1, mid}, monitor_style::MUTED, 2.0f);
            }
        for (int k = 0; k < int(keys.size()); k++)
        {
            const bool sel = isSelected(k);
            const ImU32 fill = sel ? monitor_style::TOP : k == hovered ? monitor_style::INK : monitor_style::MUTED;
            const ImVec2 p{std::round(keyX(k)), mid};
            if (track.method)
                rows->AddRectFilled({p.x - r * 0.8f, p.y - r * 0.8f}, {p.x + r * 0.8f, p.y + r * 0.8f}, sel ? fill : monitor_style::BOTTOM);
            else
                diamond(rows, p, r, fill, monitor_style::SUNK);
        }
        rows->PopClipRect();
        ImGui::PopID();
    }
    if (f.trackCount(animation_) == 0)
        ImGui::TextDisabled("No tracks yet: + Track below, or a key button in the Inspector.");
    // The playhead over the rows.
    {
        const float x = std::round(xOf(playhead_));
        if (x >= timeX && x <= timeX + timeW)
            rows->AddLine({x, clipMin.y}, {x, clipMax.y}, previewing_ ? monitor_style::TOP : monitor_style::FAINT);
    }
    if (openKeyMenu)
        ImGui::OpenPopup("key menu");
    if (openRowMenu)
        ImGui::OpenPopup("row menu");
    keyMenu(f);
    ImGui::EndChild();
    {
        const float x = std::round(xOf(playhead_));
        if (x >= timeX && x <= timeX + timeW)
        {
            const ImU32 col = previewing_ ? monitor_style::TOP : monitor_style::FAINT;
            draw->AddLine({x, rulerAt.y}, {x, rulerAt.y + rowH}, col, 2.0f);
            draw->AddTriangleFilled({x - r, rulerAt.y}, {x + r, rulerAt.y}, {x, rulerAt.y + r}, col);
        }
    }

    // A key drag ends: the keys move, and stay selected.
    if (draggingKeys_)
    {
        dragFrames_ = int(std::lround((io.MousePos.x - dragStartX_) / pixelsPerFrame_));
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        {
            draggingKeys_ = false;
            if (dragBy != 0)
            {
                std::vector<std::pair<int, int>> landed; // track, frame
                for (const AnimationKeyRef &k : selection_)
                    landed.push_back({k.track, f.keys(animation_, k.track)[size_t(k.key)].frame + dragBy});
                if (f.moveKeys(animation_, selection_, dragBy))
                {
                    selection_.clear();
                    for (auto [t, fr] : landed)
                    {
                        const std::vector<AnimationKeyInfo> keys = f.keys(animation_, t);
                        for (int k = 0; k < int(keys.size()); k++)
                            if (keys[size_t(k)].frame == fr)
                                selection_.push_back({t, k});
                    }
                    setPlayhead(playhead_ + dragBy);
                }
            }
        }
    }
    // Delete removes the selected keys while the panel has the focus.
    if (focused_ && !selection_.empty() && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Delete, false))
    {
        f.removeKeys(animation_, selection_);
        selection_.clear();
    }

    drawAddTrack(c, f);
}

void AnimationPanel::drawAddTrack(const AnimationPanelContext &c, AnimationFile &f)
{
    if (ImGui::Button("+ Track"))
    {
        addTrackNode_ = -1;
        ImGui::OpenPopup("add track");
    }
    toolbarTooltip("animation.addTrack");
    if (!ImGui::BeginPopup("add track"))
        return;
    const float rowH = ImGui::GetFrameHeight();
    const float listH = rowH * 10;
    // The scene's nodes, by path from the player's parent; then the chosen node's members.
    ImGui::BeginChild("nodes", {ImGui::GetFontSize() * 14, listH}, ImGuiChildFlags_Borders);
    for (int n = 0; n < c.doc->nodeCount(); n++)
    {
        const std::string path = c.doc->nodePath(n);
        if (path == playerPath_)
            continue;
        const std::string relative = scene_paths::relativePath(playerBase(), path);
        if (ImGui::Selectable((relative + "##" + std::to_string(n)).c_str(), n == addTrackNode_))
            addTrackNode_ = n;
    }
    ImGui::EndChild();
    ImGui::SameLine(0, editor_metrics::inGroup());
    ImGui::BeginChild("members", {ImGui::GetFontSize() * 14, listH}, ImGuiChildFlags_Borders);
    if (addTrackNode_ < 0 || addTrackNode_ >= c.doc->nodeCount())
        ImGui::TextDisabled("Choose a node.");
    else
    {
        const std::string type = resolveNodeValues(c.doc->file(), addTrackNode_, "", c.sources).type;
        const std::string node = scene_paths::relativePath(playerBase(), c.doc->nodePath(addTrackNode_));
        const int frame = int(std::lround(playhead_));
        bool methods = false;
        for (const AnimatableMember &m : animatableMembers(c.catalog, type))
        {
            if (m.method && !methods)
            {
                ImGui::SeparatorText("Methods");
                methods = true;
            }
            const bool taken = f.trackIndex(animation_, node, m.name) >= 0;
            ImGui::BeginDisabled(taken);
            if (ImGui::Selectable((m.name + "##" + m.type).c_str()))
            {
                const OrderedJson value = m.method ? OrderedJson() : sceneValue(c, addTrackNode_, m.name);
                const int t = f.addTrack(animation_, {node, m.type, m.name, m.method, false}, frame, value);
                if (t >= 0)
                {
                    selection_ = {{t, 0}};
                    previewing_ = true;
                }
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndDisabled();
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                ImGui::SetTooltip("%s%s", m.type.c_str(), taken ? ": it has a track already" : "");
        }
    }
    ImGui::EndChild();
    ImGui::TextDisabled("The first key goes at the playhead, with the scene's value.");
    ImGui::EndPopup();
}
