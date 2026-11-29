// TwoDS - the batcher: geometry is written straight into the device's vertex / index stream;
// consecutive geometry with the same DrawState is drawn with one call. A batch ends when the
// state changes (texture, blend, program, color mask), when 65536 vertices are reached, when the
// stream is full, or when the renderer forces it (masks, render targets, filters).
#pragma once
#include "device.h"
#include "texture.h"

namespace two {

enum class BreakReason : uint8_t { Texture, Blend, Full, Other };

class Batcher {
public:
    Device* device = nullptr;
    RenderStats* stats = nullptr;

    void begin(Device* d, RenderStats* s) {
        device = d;
        stats = s;
        device->acquireStream(&vb_, &vcap_, &ib_, &icap_);
        vn_ = in_ = bv0_ = bi0_ = 0;
        open_ = false;
    }

    // Space for nv vertices and ni indices drawn with state s. Index values written by the caller
    // must add *base (the first vertex's index inside the current batch).
    // (always inlined: the per-sprite cost is dominated by this call otherwise; the rare paths
    // changeState / makeRoom stay out of line)
    TWO_ALWAYS_INLINE Vertex* reserve(const DrawState& s, uint32_t nv, uint32_t ni, uint16_t** idx, uint16_t* base) {
        if (!open_ || s != cur_) changeState(s);
        if (vn_ + nv > vcap_ || in_ + ni > icap_ || vn_ - bv0_ + nv > 65536u) makeRoom(nv, ni);
        *base = (uint16_t)(vn_ - bv0_);
        *idx = ib_ + in_;
        Vertex* v = vb_ + vn_;
        vn_ += nv;
        in_ += ni;
        return v;
    }

    // One textured quad: corners xy[0..7] (top-left, top-right, bottom-right, bottom-left).
    TWO_ALWAYS_INLINE void quad(const DrawState& s, const float* xy, const TextureUvs& uv, uint32_t color) {
        uint16_t* idx;
        uint16_t b;
        Vertex* v = reserve(s, 4, 6, &idx, &b);
        v[0].x = xy[0]; v[0].y = xy[1]; v[0].u = uv.x0; v[0].v = uv.y0; v[0].color = color;
        v[1].x = xy[2]; v[1].y = xy[3]; v[1].u = uv.x1; v[1].v = uv.y1; v[1].color = color;
        v[2].x = xy[4]; v[2].y = xy[5]; v[2].u = uv.x2; v[2].v = uv.y2; v[2].color = color;
        v[3].x = xy[6]; v[3].y = xy[7]; v[3].u = uv.x3; v[3].v = uv.y3; v[3].color = color;
        writeQuadIndices(idx, b);
        stats->quads++;
    }

    static inline void writeQuadIndices(uint16_t* idx, uint16_t b) {
        idx[0] = b; idx[1] = (uint16_t)(b + 1); idx[2] = (uint16_t)(b + 2);
        idx[3] = b; idx[4] = (uint16_t)(b + 2); idx[5] = (uint16_t)(b + 3);
    }

    // Submits the open batch (if it has geometry). The next reserve starts a new one.
    void flush(BreakReason why = BreakReason::Other) {
        if (open_ && in_ > bi0_) submit(why);
        open_ = false;
    }

    const DrawState& state() const { return cur_; }

private:
    TWO_NOINLINE void changeState(const DrawState& s) {
        if (open_ && in_ > bi0_) {
            BreakReason why = s.texture != cur_.texture ? BreakReason::Texture : BreakReason::Blend;
            submit(why);
        }
        cur_ = s;
        open_ = true;
        bv0_ = vn_;
        bi0_ = in_;
    }
    TWO_NOINLINE void makeRoom(uint32_t nv, uint32_t ni) {
        if (in_ > bi0_) submit(BreakReason::Full);
        if (vn_ + nv > vcap_ || in_ + ni > icap_) {
            device->acquireStream(&vb_, &vcap_, &ib_, &icap_);
            vn_ = in_ = 0;
            stats->streamRestarts++;
        }
        bv0_ = vn_;
        bi0_ = in_;
    }
    void submit(BreakReason why) {
        device->draw(cur_, bv0_, vn_ - bv0_, bi0_, in_ - bi0_);
        stats->drawCalls++;
        stats->vertices += vn_ - bv0_;
        stats->indices += in_ - bi0_;
        switch (why) {
            case BreakReason::Texture: stats->breaksTexture++; break;
            case BreakReason::Blend: stats->breaksBlend++; break;
            case BreakReason::Full: stats->breaksFull++; break;
            default: stats->breaksOther++; break;
        }
        bv0_ = vn_;
        bi0_ = in_;
    }

    Vertex* vb_ = nullptr;
    uint16_t* ib_ = nullptr;
    uint32_t vcap_ = 0, icap_ = 0, vn_ = 0, in_ = 0, bv0_ = 0, bi0_ = 0;
    DrawState cur_;
    bool open_ = false;
};

}  // namespace two
