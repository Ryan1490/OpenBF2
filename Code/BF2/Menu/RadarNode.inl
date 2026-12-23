// [CHOSEN, not recovered] Ryan1490/OpenBF2#14. Included inside hfe::hud.
namespace {
namespace radar = world::radar;
namespace art = meme::radarArt;

class RadarNode final : public meme::Bf2PictureNode
{
    // BFMeme identifies all picture subclasses by descriptor. Check actual owners
    // before applying a radar-only setter, including after setActiveObject.
    static std::map<meme::Object*, RadarNode*>& nodes()
    {
        static std::map<meme::Object*, RadarNode*> live;
        return live;
    }
    std::vector<radar::Mark> marks;
public:
    std::string source = "auto", mode = "ppi", contacts = "all";
    radar::Art style;
    explicit RadarNode(const char* name) : Bf2PictureNode(name) { nodes()[this] = this; }
    ~RadarNode() override { nodes().erase(this); }
    unsigned int getObjectSize() override { return sizeof(RadarNode); }
    static RadarNode* find(meme::Object* object)
    {
        auto it = nodes().find(object);
        return it == nodes().end() ? nullptr : it->second;
    }

    void paintSelf(meme::System* system, const meme::NodeState*, const meme::Rect* bounds,
                   const meme::Rect* clip, meme::RenderContext* context) override
    {
        if (!bounds || !system || bounds->width <= 0 || bounds->height <= 0) return;
        const auto& frame = radar::display();
        const bool all = source == "all";
        int slot = frame.select(all ? "auto" : source);
        if (all && (slot < 0 || !frame.panels[slot].active))
        {
            slot = -1;
            for (std::size_t i = 0; i < frame.panels.size(); ++i)
                if (frame.panels[i].art && frame.panels[i].active) { slot = int(i); break; }
        }
        if (slot < 0) return;
        const auto& primary = frame.panels[slot];
        if (!primary.active && !all) return;
        frame.subset(slot, all, contacts, marks);
        const double offset = art::sweepOffset(frame.now);
        const double visualTime = frame.now + offset;
        const bool worldView = mode == "world", sector = mode == "sector";
        if (worldView)
        {
            // The engine projection assumes an active camera and both render views.
            auto* view = hudManager ? hudManager->getSystem() : nullptr;
            auto* player = world::playerManager ? world::playerManager->getLocalHumanPlayer() : nullptr;
            if (!view || !view->getRenderView() || !view->getPreviousRenderView() ||
                !player || !player->getCamera()) return;
        }
        float radius = .5f*(std::min)(bounds->width, bounds->height);
        float cx = bounds->x + bounds->width*.5f, cy = bounds->y + bounds->height*.5f;
        float range = primary.range;
        if (all)
            for (const auto& p : frame.panels) if (p.active) range = (std::max)(range, p.range);
        if (range <= 0) return;
        const auto mask = art::layer(system,style,"mask");
        const auto* selected = radar::Display::closest(marks, primary.origin);
        const auto outside = marks.empty() ? 0 : art::layer(system,style,"offscreen");
        auto draw = [&](meme::TextureHandle texture, float x, float y, float w, float h,
                        float angle, meme::Color color) {
            if (w <= 0 || h <= 0 || color.a <= 0) return;
            meme::Rect rect{x-w*.5f, y-h*.5f, w, h, bounds->z};
            // The secondary UVs use the clip rectangle as their coordinate space.
            meme::Quad quad(&rect, clip ? clip : bounds, &color);
            if (mask && (!clip || (clip->width > 0 && clip->height > 0))) quad.texture2 = mask;
            if (angle != 0)
            {
                const float center[2] = {x,y};
                meme::rotateQuad(&quad, center, angle);
            }
            meme::drawContextTexture(context, system, texture, &quad);
        };
        auto image = [&](const char* name, float scale, float angle, float alpha) {
            auto t = art::layer(system, style, name);
            if (t) draw(t,cx,cy,scale*radius*2,scale*radius*2,angle,{1,1,1,alpha});
            return !!t;
        };
        auto line = [&](float angle, float start, float end, float width, float opacity) {
            const float distance = (start+end)*.5f;
            draw(0, cx+std::sin(angle)*distance, cy-std::cos(angle)*distance, width, end-start,
                 -angle, {.33f,.98f,.79f,opacity});
        };
        if (!worldView)
        {
            if (!image("background",1,0,1))
                draw(0,cx,cy,radius*2,radius*2,0,{.018f,.068f,.078f,.73f});
            if (!image("grid",1,0,1))
            {
                for (int i = 0; i < 32; ++i)
                {
                    float a = (i-16)*.19634954f;
                    if (!sector || std::abs(a) <= (std::min)(1.571f,primary.aperture*.5f))
                        line(a,radius*(i%4 ? .93f : .84f),radius,1.f,.72f);
                }
                line(0,0,radius*.79f,1.f,.24f);
            }
            for (std::size_t i = 0; i < frame.panels.size(); ++i)
            {
                const auto& p = frame.panels[i];
                if (!p.active || (!all && int(i) != slot)) continue;
                const float scale = p.range/range;
                image("range",scale,0,1);
                art::sweep(p,style,[&](const char* name, float angle, float size, float opacity) {
                    const float a = art::bearing(angle, p.yaw, primary.yaw);
                    if (sector && std::cos(a) < 0) return;
                    if (image(name,scale*size,-a,opacity)) return;
                    art::strokes(p.mode == radar::Pulse, a, size*radius*scale, opacity,
                        [&](float phi, float start, float end, float width, float alpha) {
                            if (!sector || p.mode != radar::Pulse ||
                                std::abs(phi) <= (std::min)(1.5707964f,primary.aperture*.5f))
                                line(phi,start,end,width,alpha);
                        });
                }, offset);
            }
            if (!image("center",.045f,0,1)) draw(0,cx,cy,4,4,0,{.35f,1,.8f,1});
            image("border",1,0,1);
        }
        const auto glow = marks.empty() ? 0 : art::layer(system,style,"contactglow");
        for (const auto& mark : marks)
        {
            float x, y;
            bool edge = false;
            if (worldView)
            {
                if (!hudManager) continue;
                const auto projected = hudManager->worldToScreen(Vec3{mark.pos.x,mark.pos.y,mark.pos.z});
                if (!(projected.z > -1.f)) continue;
                x = projected.x;
                y = projected.y;
            }
            else
            {
                const float dx = mark.pos.x-primary.origin.x, dz = mark.pos.z-primary.origin.z;
                const float distance = std::hypot(dx,dz);
                edge = distance > range;
                if (edge && !outside) continue;
                const float a = std::atan2(dx,dz)-primary.yaw;
                if (sector && std::cos(a) < std::cos((std::min)(1.5707964f,primary.aperture*.5f))) continue;
                const float r = edge ? (std::max)(0.f,radius-7.f) : distance*radius/range;
                x = cx + std::sin(a)*r;
                y = cy - std::cos(a)*r;
            }
            if (worldView && outside && (std::abs(x-cx)>bounds->width*.5f || std::abs(y-cy)>bounds->height*.5f))
            {
                edge = true;
                const float scale = (std::max)(std::abs(x-cx)/(std::max)(1.f,bounds->width*.5f-7.f),
                                                std::abs(y-cy)/(std::max)(1.f,bounds->height*.5f-7.f));
                x = cx+(x-cx)/scale; y = cy+(y-cy)/scale;
            }
            if (!(x >= bounds->x && x <= bounds->x+bounds->width && y >= bounds->y && y <= bounds->y+bounds->height)) continue;
            const auto t = edge ? outside : art::contact(system,style,mark.kind,0);
            const float size = (t ? 12.f : 5.f)+art::flash(style,mark,visualTime)*4;
            const float alpha = art::alpha(style,mark,visualTime);
            if (glow) draw(glow,x,y,size*2,size*2,0,{1,1,1,alpha});
            if (&mark == selected && !edge)
                if (auto highlight = art::layer(system,style,"selected"))
                    draw(highlight,x,y,size+10,size+10,0,{1,1,1,alpha});
            draw(t,x,y,size,size,edge ? std::atan2(cx-x,cy-y) : t ? 0.f : .785398f,{1.f,t ? 1.f : .47f,t ? 1.f : .17f,alpha});
        }
    }
};
}

bool Bf2HudBuilder::createRadarNode(std::string parent, std::string name, int x, int y, int w, int h)
{
    if (!m_system || name.empty() || parent.empty() || name.front() == '*' || w <= 0 || h <= 0 ||
        m_system->findNamedObject(name.c_str()) || m_system->findNamedObject((name+"RadarNode").c_str())) return false;
    if (widescreen::enabled(m_system))
        if (const char* replacement = widescreen::parentFor(name)) parent = replacement;
    if (!builderCast<meme::Node>(m_system->findNamedObject(parent.c_str()))) return false;
    auto* node = new RadarNode((name+"RadarNode").c_str());
    auto* transform = new meme::Bf2TransformNode(name.c_str(), x, y, w, h);
    transform->setChild(1, node);
    return registerNode(parent, transform, node, 0);
}

bool Bf2HudBuilder::setRadarNodeSource(std::string name)
{
    auto* n = RadarNode::find(m_field014);
    if (!n || name.empty()) return false;
    n->source = radar::lower(name);
    return true;
}
bool Bf2HudBuilder::setRadarNodeContacts(std::string name)
{
    auto* n = RadarNode::find(m_field014);
    name = radar::lower(name);
    if (!n || (name != "all" && name != "own" && name != "shared")) return false;
    n->contacts = name;
    return true;
}
bool Bf2HudBuilder::setRadarNodeMode(std::string name)
{
    auto* n = RadarNode::find(m_field014);
    name = radar::lower(name);
    if (!n || (name != "ppi" && name != "sector" && name != "world")) return false;
    n->mode = name;
    return true;
}
bool Bf2HudBuilder::setRadarNodeTexture(std::string name, std::string file)
{
    auto* n = RadarNode::find(m_field014);
    return n && n->style.set(true, name, file);
}
bool Bf2HudBuilder::setRadarNodeEffect(std::string name, std::string value)
{
    auto* n = RadarNode::find(m_field014);
    return n && n->style.set(false, name, value);
}
