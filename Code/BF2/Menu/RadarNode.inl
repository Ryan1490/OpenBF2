// [CHOSEN, not recovered] Ryan1490/OpenBF2#14. Included inside hfe::hud.
namespace {
namespace radar = world::radar;
namespace art = meme::radarArt;

// [CHOSEN, not recovered] #20. Input angle is clockwise from the view heading.
// The range setting changes projection only. Never extrapolate a measured point.
struct RadarPlot
{
    static float wrap(float a) { return std::atan2(std::sin(a),std::cos(a)); }
    static bool project(const std::string& mode, float a, float ratio, float halfAngle,
                        float rx, float ry, float& x, float& y, bool& edge)
    {
        if (!std::isfinite(a) || !std::isfinite(ratio) || ratio < 0.f || !(halfAngle > 0)) return false;
        a = wrap(a);
        edge = ratio > 1.f;
        const float u = (std::min)(1.f,ratio);
        if (mode == "bscan" || mode == "compass")
        {
            if (std::abs(a) > halfAngle + .00001f) return false;
            x = a / halfAngle;
            y = mode == "compass" ? 0.f : 1.f-2.f*u;
        }
        else
        {
            if (mode == "sector" && std::abs(a) > halfAngle+.00001f) return false;
            const float d = mode == "proximity" ? .92f : u;
            x = d*std::sin(a); y = -d*std::cos(a);
        }
        x *= edge ? (std::max)(0.f,rx-8.f) : rx;
        y *= edge ? (std::max)(0.f,ry-8.f) : ry;
        return true;
    }
};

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
    std::string orientation = "auto";
    float rangeOverride = 0.f;
    bool showSweep = true, showContacts = true, showHeading = true, showOffscreen = true;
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
        if (showContacts) frame.subset(slot, all, contacts, marks);
        else marks.clear();
        const double offset = art::sweepOffset(frame.now);
        const double visualTime = frame.now + offset;
        const bool worldView = mode == "world", sector = mode == "sector";
        const bool scan = mode == "bscan", compass = mode == "compass";
        const bool strip = scan || compass, rim = mode == "proximity";
        const bool north = orientation == "north" || (orientation == "auto" && mode == "tactical");
        float heading = north ? 0.f : primary.yaw;
        if (!worldView && orientation == "camera")
        {
            auto* pilot = world::playerManager ? world::playerManager->getLocalHumanPlayer() : nullptr;
            auto* camera = pilot ? pilot->getCamera() : nullptr;
            if (!camera) return;
            const auto& m = camera->getTransformation(0.f).m;
            heading = std::atan2(m[8],m[10]);
        }
        const float half = sector ? (std::min)(1.5707964f,primary.aperture*.5f) :
                           scan ? primary.aperture*.5f : 3.14159265f;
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
        if (rangeOverride > 0) range = rangeOverride;
        if (!(range > 0) || !(half > 0)) return;
        const float rx = strip ? (std::max)(1.f,bounds->width*.5f-7.f) : radius;
        const float ry = strip ? (std::max)(1.f,bounds->height*.5f-7.f) : radius;
        const auto mask = art::layer(system,style,"mask");
        const auto* selected = radar::Display::closest(marks, primary.origin);
        const auto outside = !showOffscreen || marks.empty() ? 0 : art::layer(system,style,"offscreen");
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
            if (t) draw(t,cx,cy,scale*(strip ? bounds->width : radius*2),
                        scale*(strip ? bounds->height : radius*2),angle,{1,1,1,alpha});
            return !!t;
        };
        auto line = [&](float angle, float start, float end, float width, float opacity) {
            const float distance = (start+end)*.5f;
            draw(0, cx+std::sin(angle)*distance, cy-std::cos(angle)*distance, width, end-start,
                 -angle, {.33f,.98f,.79f,opacity});
        };
        if (!worldView)
        {
            if (strip)
            {
                if (!image("background",1,0,1))
                    draw(0,cx,cy,bounds->width,bounds->height,0,{.018f,.068f,.078f,.73f});
                if (!image("grid",1,0,1))
                {
                    for (int i=-6; i<=6; ++i)
                        draw(0,cx+rx*i/6.f,scan ? cy : cy-ry*.68f,1.f,
                             scan ? ry*2 : ry*(i%3 ? .28f : .52f),0,{.33f,.98f,.79f,i ? .28f : .7f});
                    if (scan) for (int i=-2; i<=2; ++i)
                        draw(0,cx,cy+ry*i*.5f,rx*2,1,0,{.33f,.98f,.79f,.34f});
                }
                if (showHeading && std::abs(RadarPlot::wrap(primary.yaw-heading)) <= half)
                    draw(0,cx+rx*RadarPlot::wrap(primary.yaw-heading)/half,cy+ry,5,4,0,{.4f,1,.8f,1});
                image("border",1,0,1);
            }
            else if (!rim)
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
            }
            if (showSweep && !rim) for (std::size_t i = 0; i < frame.panels.size(); ++i)
            {
                const auto& p = frame.panels[i];
                if (!p.active || (!all && int(i) != slot)) continue;
                const float scale = (std::min)(1.f,p.range/range);
                if (!strip) image("range",scale,0,1);
                art::sweep(p,style,[&](const char* name, float angle, float size, float opacity) {
                    const float a = RadarPlot::wrap(art::bearing(angle, p.yaw, heading));
                    if (strip)
                    {
                        if (p.mode == radar::Pulse)
                        {
                            if (scan && size*p.range <= range)
                                draw(art::layer(system,style,name),cx,cy+ry*(1.f-2.f*size*p.range/range),
                                     rx*2,2,0,{.33f,.98f,.79f,opacity});
                        }
                        else if (std::abs(a) <= half)
                            draw(art::layer(system,style,name),cx+rx*a/half,scan ? cy+ry*(1.f-scale) : cy,
                                 2,ry*2*(scan ? scale : 1.f),0,{.33f,.98f,.79f,opacity});
                        return;
                    }
                    if (sector && p.mode != radar::Pulse && std::abs(a)>half) return;
                    if (image(name,scale*size,-a,opacity)) return;
                    art::strokes(p.mode == radar::Pulse, a, size*radius*scale, opacity,
                        [&](float phi, float start, float end, float width, float alpha) {
                            if (!sector || p.mode != radar::Pulse ||
                                std::abs(phi) <= (std::min)(1.5707964f,primary.aperture*.5f))
                                line(phi,start,end,width,alpha);
                        });
                }, offset);
            }
            if (!strip)
            {
                if (!rim && !image("center",.045f,0,1)) draw(0,cx,cy,4,4,0,{.35f,1,.8f,1});
                if (showHeading) line(primary.yaw-heading,radius*.81f,radius*.98f,2.f,.92f);
                image("border",1,0,1);
            }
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
                const float a = std::atan2(dx,dz)-heading;
                if (!RadarPlot::project(mode,a,distance/range,half,rx,ry,x,y,edge) ||
                    (edge && !outside)) continue;
                x += cx; y += cy;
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
    if (!n || (name != "ppi" && name != "sector" && name != "world" && name != "bscan" &&
               name != "tactical" && name != "compass" && name != "proximity")) return false;
    n->mode = name;
    return true;
}
bool Bf2HudBuilder::setRadarNodeRange(float value)
{
    auto* n = RadarNode::find(m_field014);
    if (!n) return false;
    if (!std::isfinite(value) || value < 0.f) return false;
    n->rangeOverride = value;
    return true;
}
bool Bf2HudBuilder::setRadarNodeOrientation(std::string value)
{
    auto* n = RadarNode::find(m_field014);
    if (!n) return false;
    value = radar::lower(value);
    if (value != "auto" && value != "vehicle" && value != "north" && value != "camera") return false;
    n->orientation = value;
    return true;
}
bool Bf2HudBuilder::setRadarNodeShowSweep(bool value)
{
    auto* n = RadarNode::find(m_field014);
    if (!n) return false;
    n->showSweep = value;
    return true;
}
bool Bf2HudBuilder::setRadarNodeShowContacts(bool value)
{
    auto* n = RadarNode::find(m_field014);
    if (!n) return false;
    n->showContacts = value;
    return true;
}
bool Bf2HudBuilder::setRadarNodeShowHeading(bool value)
{
    auto* n = RadarNode::find(m_field014);
    if (!n) return false;
    n->showHeading = value;
    return true;
}
bool Bf2HudBuilder::setRadarNodeShowOffscreen(bool value)
{
    auto* n = RadarNode::find(m_field014);
    if (!n) return false;
    n->showOffscreen = value;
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
