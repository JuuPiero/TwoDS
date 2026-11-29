// TwoDS - ParticleContainer (pixi.js v8): many lightweight particles sharing one texture source,
// drawn in one batch without scene-graph overhead (no per-particle transforms / events).
#pragma once
#include <vector>
#include "container.h"
#include "texture.h"

namespace two {

struct Particle {
    float x = 0, y = 0;
    float scaleX = 1, scaleY = 1;
    float anchorX = 0, anchorY = 0;
    float rotation = 0;
    uint32_t tint = 0xFFFFFF;
    float alpha = 1;
    Texture* texture = nullptr;  // null = the container's texture; must share its source
};

class ParticleContainer : public Container {
public:
    std::vector<Particle> particles;  // contiguous; edit in place
    Texture* texture;                 // default texture (source shared by every particle)
    Rectangle boundsArea;             // local bounds used for culling / getBounds when set
    bool hasBoundsArea = false;
    bool roundPixels = false;

    explicit ParticleContainer(Texture* texture = nullptr, size_t reserve = 0);
    Particle& addParticle(const Particle& p) { particles.push_back(p); return particles.back(); }
    void removeParticleAt(size_t i) { if (i < particles.size()) { particles[i] = particles.back(); particles.pop_back(); } }
    void removeParticles() { particles.clear(); }

    void _render(RenderContext& ctx) override;
    void _addOwnBounds(Bounds& b, const Matrix& m) override;
    bool _hasContent() const override { return true; }
};

// pixi.js Culler: marks `culled` on cullable containers whose bounds miss the view.
class Culler {
public:
    static Culler& shared();
    void cull(Container* container, const Rectangle& view, bool skipUpdateTransform = false);
};

}  // namespace two
