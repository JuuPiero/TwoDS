// TwoDS - Mesh, MeshSimple, MeshPlane, MeshRope (pixi.js v8 scene/mesh*). Positions are
// transformed on the CPU into the batch (like pixi.js batching of small meshes); uvs are in
// [0, 1] over the texture frame (atlas frames work).
#pragma once
#include <vector>
#include "container.h"
#include "texture.h"

namespace two {

class MeshGeometry {
public:
    std::vector<float> positions;   // x, y
    std::vector<float> uvs;         // u, v in [0, 1] of the texture frame
    std::vector<uint16_t> indices;  // triangles (empty = 0, 1, 2, 3, ... as triangles)
    std::vector<uint32_t> colors;   // optional per-vertex 0xRRGGBB (multiplied by the tint)
    std::vector<float> alphas;      // optional per-vertex alpha (multiplied by the world alpha)
    uint32_t version = 1;
    void update() { version++; }
    Bounds getLocalBounds() const;
};

class Mesh : public Container {
public:
    bool roundPixels = false;
    // geometry ownership: owned = deleted with the mesh
    Mesh(MeshGeometry* geometry, Texture* texture, bool ownsGeometry = true);
    ~Mesh() override;
    MeshGeometry* geometry() const { return geometry_; }
    Texture* texture() const { return texture_; }
    void setTexture(Texture* t) { texture_ = t; }

    void _render(RenderContext& ctx) override;
    void _addOwnBounds(Bounds& b, const Matrix& m) override;
    bool _containsOwn(float lx, float ly) override;
    bool _hasContent() const override { return true; }

protected:
    virtual void beforeRender() {}
    MeshGeometry* geometry_;
    Texture* texture_;
    bool ownsGeometry_;
};

class MeshSimple : public Mesh {
public:
    MeshSimple(Texture* texture, std::vector<float> vertices, std::vector<float> uvs, std::vector<uint16_t> indices);
    std::vector<float>& vertices() { return geometry_->positions; }
    bool autoUpdate = true;
};

// A grid of verticesX x verticesY points over the texture (texture-sized), for warping.
class MeshPlane : public Mesh {
public:
    MeshPlane(Texture* texture, int verticesX = 10, int verticesY = 10);
    int verticesX() const { return vx_; }
    int verticesY() const { return vy_; }
    // vertex (i, j) position in local space (modifiable: call geometry()->update() after)
    float* vertex(int i, int j) { return &geometry_->positions[(size_t)(j * vx_ + i) * 2]; }

private:
    int vx_, vy_;
};

// A texture stretched along a list of points (the points are read every frame).
class MeshRope : public Mesh {
public:
    std::vector<Point> points;
    float textureScale;   // 0 = stretch over the whole rope, > 0 = repeat every textureScale x width (POT textures)
    MeshRope(Texture* texture, std::vector<Point> points, float textureScale = 0);
    float width = 0;      // rope thickness (default: texture height)

protected:
    void beforeRender() override;
};

}  // namespace two
