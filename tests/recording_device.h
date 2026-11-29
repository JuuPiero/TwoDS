// A Device that records what the renderer asks for (host tests of batching / masks / filters).
#pragma once
#include <string>
#include <vector>
#include "two.h"

struct RecordedDraw {
    two::DrawState state;
    uint32_t baseVertex, vertexCount, firstIndex, indexCount;
    std::vector<two::Vertex> vertices;  // copy of the drawn vertices
    std::vector<uint16_t> indices;
    two::StencilMode stencil;
    int stencilRef;
    bool scissor;
    two::Rectangle scissorRect;
    int target;  // index into targets
};

class RecordingDevice : public two::Device {
public:
    std::vector<two::Vertex> vb;
    std::vector<uint16_t> ib;
    uint32_t vcap, icap;
    std::vector<RecordedDraw> draws;
    std::vector<two::RenderTargetDesc> targets;
    std::vector<std::string> ops;  // "clear", "stencil:incr:0", "scissor:x,y,w,h", ...
    int acquires = 0;
    two::StencilMode stencil = two::StencilMode::Off;
    int stencilRef = 0;
    bool scissorOn = false;
    two::Rectangle scissor;
    float viewOffset = 0;
    std::vector<two::TextureSource*> released;

    explicit RecordingDevice(uint32_t vcap_ = 65536, uint32_t icap_ = 98304) : vb(vcap_), ib(icap_), vcap(vcap_), icap(icap_) {}

    void acquireStream(two::Vertex** v, uint32_t* vc, uint16_t** i, uint32_t* ic) override {
        acquires++;
        *v = vb.data();
        *vc = vcap;
        *i = ib.data();
        *ic = icap;
    }
    void draw(const two::DrawState& s, uint32_t baseVertex, uint32_t vertexCount, uint32_t firstIndex, uint32_t indexCount) override {
        RecordedDraw d{s, baseVertex, vertexCount, firstIndex, indexCount, {}, {}, stencil, stencilRef, scissorOn, scissor,
                       (int)targets.size() - 1};
        d.vertices.assign(vb.begin() + baseVertex, vb.begin() + baseVertex + vertexCount);
        d.indices.assign(ib.begin() + firstIndex, ib.begin() + firstIndex + indexCount);
        draws.push_back(d);
    }
    void beginTarget(const two::RenderTargetDesc& t) override {
        targets.push_back(t);
        ops.push_back(t.texture ? "target:rt" : (t.screen ? "target:bottom" : "target:top"));
    }
    void setViewOffset(float dx) override { viewOffset = dx; }
    void clear(bool color, uint32_t rgb, float alpha, bool st) override { ops.push_back("clear"); }
    void setScissor(const two::Rectangle* r) override {
        scissorOn = r != nullptr;
        if (r) scissor = *r;
        char buf[64];
        if (r) snprintf(buf, sizeof(buf), "scissor:%g,%g,%g,%g", r->x, r->y, r->width, r->height);
        else snprintf(buf, sizeof(buf), "scissor:off");
        ops.push_back(buf);
    }
    void setStencil(two::StencilMode m, uint8_t ref) override {
        stencil = m;
        stencilRef = ref;
        const char* n = m == two::StencilMode::Off ? "off" : m == two::StencilMode::Test ? "test" :
                        m == two::StencilMode::WriteIncr ? "incr" : "decr";
        ops.push_back(std::string("stencil:") + n + ":" + std::to_string(ref));
    }
    void releaseTexture(two::TextureSource* s) override { released.push_back(s); }
    void reset() {
        draws.clear();
        targets.clear();
        ops.clear();
        acquires = 0;
    }
    bool hasOp(const std::string& o) const {
        for (auto& x : ops)
            if (x == o) return true;
        return false;
    }
};

// A solid-color source of the given size (not uploaded anywhere).
inline two::TextureSource* makeSource(int w, int h, uint32_t rgba = 0xFFFFFFFF) {
    std::vector<uint8_t> px((size_t)w * h * 4);
    for (size_t i = 0; i < px.size(); i += 4) {
        px[i] = (uint8_t)(rgba >> 24);
        px[i + 1] = (uint8_t)(rgba >> 16);
        px[i + 2] = (uint8_t)(rgba >> 8);
        px[i + 3] = (uint8_t)rgba;
    }
    return two::TextureSource::fromPixels(px.data(), w, h);
}
