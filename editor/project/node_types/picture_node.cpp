#include "editor/project/node_types/picture_node.h"

#include "duality/render/textures/texture.h"
#include "editor/project/node_types/script_template.h"

OrderedJson pictureNode(const std::string &name, const Texture *art)
{
    const bool background = art && (art->isBackground() || art->isBitmap());
    return OrderedJson{{"name", assetNodeName(name)},
                       {"type", background ? "Background2D" : "Sprite2D"},
                       {"props", OrderedJson{{"texture", name}}}};
}
