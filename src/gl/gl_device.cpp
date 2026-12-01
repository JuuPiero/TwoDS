// TwoDS - GLDevice: the Device on Opengl3DS (the only GL code of TwoDS).
//
// Streaming: two VBO / IBO pairs (one per frame, alternating) mapped persistently and
// unsynchronized with glMapBufferRange; the batcher writes vertices straight into them. A frame
// never rewrites the pair the GPU may still read (frames are synchronized: Opengl3DS waits for
// the previous frame at the first draw), and a pair that fills up mid-frame is orphaned
// (GL_MAP_INVALIDATE_BUFFER_BIT: new storage, the old one is freed once the GPU is done).
//
// Fixed-function GL with GL_TEXTURE_COMBINERS_3DS: positions are already in world space
// (modelview = identity), projection = the target's ortho view; colors x texture through the
// combiner programs of device.h. Every GL state is cached to avoid redundant calls.
#include "gl_device.h"
#include <GL/gl.h>
#include <GL/glext.h>
#include <gl3ds.h>
#ifdef __3DS__
#include <3ds/types.h>
extern "C" {
#include <3ds/allocator/linear.h>
}
#endif
#include <cstring>
#include "two/platform.h"
#include "two/renderer.h"
#include "two/texture.h"

namespace two {

namespace {
struct RtData {
    GLuint fbo = 0;
    GLuint depthStencil = 0;
};

GLenum glSrc(uint8_t s) {
    switch (s) {
        case tev::Primary: return GL_PRIMARY_COLOR;
        case tev::Texture0: return GL_TEXTURE0;
        case tev::Texture1: return GL_TEXTURE1;
        case tev::Texture2: return GL_TEXTURE2;
        case tev::Constant: return GL_CONSTANT;
        case tev::PreviousBuffer: return GL_PREVIOUS_BUFFER_3DS;
        default: return GL_PREVIOUS;
    }
}
GLenum glOp(uint8_t o) {
    switch (o) {
        case tev::OneMinusColor: return GL_ONE_MINUS_SRC_COLOR;
        case tev::Alpha: return GL_SRC_ALPHA;
        case tev::OneMinusAlpha: return GL_ONE_MINUS_SRC_ALPHA;
        case tev::R: return GL_SRC_R_3DS;
        case tev::OneMinusR: return GL_ONE_MINUS_SRC_R_3DS;
        case tev::G: return GL_SRC_G_3DS;
        case tev::OneMinusG: return GL_ONE_MINUS_SRC_G_3DS;
        case tev::B: return GL_SRC_B_3DS;
        case tev::OneMinusB: return GL_ONE_MINUS_SRC_B_3DS;
        default: return GL_SRC_COLOR;
    }
}
GLenum glFunc(uint8_t f) {
    switch (f) {
        case tev::Modulate: return GL_MODULATE;
        case tev::Add: return GL_ADD;
        case tev::AddSigned: return GL_ADD_SIGNED;
        case tev::Interpolate: return GL_INTERPOLATE;
        case tev::Subtract: return GL_SUBTRACT;
        case tev::Dot3Rgb: return GL_DOT3_RGB;
        case tev::Dot3Rgba: return GL_DOT3_RGBA;
        case tev::MultiplyAdd: return GL_MULTIPLY_ADD_3DS;
        case tev::AddMultiply: return GL_ADD_MULTIPLY_3DS;
        default: return GL_REPLACE;
    }
}
}  // namespace

// bumped by every GLDevice: TextureSource::_gpuGen tells which device created its GL objects
static uint32_t g_deviceGeneration = 0;

class GLDevice : public Device {
public:
    explicit GLDevice(const RendererOptions& o) {
        vcap_ = o.maxVertices < 1024 ? 1024 : o.maxVertices;
        icap_ = o.maxIndices < 1536 ? 1536 : o.maxIndices;
        glGenBuffers(2, vbo_);
        glGenBuffers(2, ibo_);
        for (int i = 0; i < 2; i++) {
            glBindBuffer(GL_ARRAY_BUFFER, vbo_[i]);
            glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)vcap_ * sizeof(Vertex), nullptr, GL_STREAM_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_[i]);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)icap_ * 2, nullptr, GL_STREAM_DRAW);
        }
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_CULL_FACE);
        glDisable(GL_LIGHTING);
        glDisable(GL_FOG);
        glEnable(GL_TEXTURE_COMBINERS_3DS);
        glActiveTexture(GL_TEXTURE0);
        glClientActiveTexture(GL_TEXTURE0);
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_NORMAL_ARRAY);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        glMatrixMode(GL_TEXTURE);
        glLoadIdentity();
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        glEnable(GL_BLEND);
        blendOn_ = true;
    }

    ~GLDevice() override {
        unmapAll();
        glDeleteBuffers(2, vbo_);
        glDeleteBuffers(2, ibo_);
    }

    void beginFrame() override {
        frame_++;
        streamsThisFrame_ = 0;
    }

    void endFrame() override { unmapAll(); }

    void present() override {
        if (shaderOn_) endShader();  // other GL users (ThreeDS) expect the fixed pipeline
        gl3dsSwapBuffers();
    }

    float slider3D() const override { return gl3dsGet3DSlider(); }

    float lastFrameWaitMs() const override {
        gl3dsStats st;
        gl3dsGetStats(&st);
        return st.waitMs;
    }

    void acquireStream(Vertex** v, uint32_t* vcap, uint16_t** idx, uint32_t* icap) override {
        unmapAll();
        cur_ = frame_ & 1;
        GLbitfield acc = GL_MAP_WRITE_BIT | GL_MAP_UNSYNCHRONIZED_BIT | GL_MAP_PERSISTENT_BIT_EXT;
        // a second stream in the same frame: the pair is in use by this frame's draws -> orphan
        if (streamsThisFrame_ > 0) acc = GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT | GL_MAP_PERSISTENT_BIT_EXT;
        streamsThisFrame_++;
        glBindBuffer(GL_ARRAY_BUFFER, vbo_[cur_]);
        vmap_ = (Vertex*)glMapBufferRange(GL_ARRAY_BUFFER, 0, (GLsizeiptr)vcap_ * sizeof(Vertex), acc);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_[cur_]);
        imap_ = (uint16_t*)glMapBufferRange(GL_ELEMENT_ARRAY_BUFFER, 0, (GLsizeiptr)icap_ * 2, acc);
        mapped_ = vmap_ && imap_;
        if (!mapped_) {
            log("TwoDS: stream map failed (GL error 0x%x)\n", glGetError());
            static Vertex dummyV[4];
            static uint16_t dummyI[6];
            *v = dummyV;
            *vcap = 4;
            *idx = dummyI;
            *icap = 6;
            return;
        }
        *v = vmap_;
        *vcap = vcap_;
        *idx = imap_;
        *icap = icap_;
    }

    void draw(const DrawState& s, uint32_t baseVertex, uint32_t vertexCount, uint32_t firstIndex, uint32_t indexCount) override {
        if (!mapped_ || !s.texture || !indexCount) return;
        bindTexture(s.texture);
        if (s.shader && s.shader->program) {
            drawShader(*s.shader, s, baseVertex, vertexCount, firstIndex, indexCount);
            return;
        }
        if (shaderOn_) endShader();
        const CombinerProgram* prog = s.program;
        if (!prog) prog = s.texture->premultipliedAlpha ? &programTintPremultiplied() : &programTintStraight();
        applyProgram(prog);
        applyBlend(s.blend);
        applyColorMask(s.colorMask);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_[cur_]);
        const uintptr_t off = (uintptr_t)baseVertex * sizeof(Vertex);
        if (off != lastOff_ || cur_ != lastBuf_) {
            glVertexPointer(2, GL_FLOAT, sizeof(Vertex), (const void*)off);
            glTexCoordPointer(2, GL_FLOAT, sizeof(Vertex), (const void*)(off + 8));
            glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(Vertex), (const void*)(off + 16));
            lastOff_ = off;
            lastBuf_ = cur_;
        }
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_[cur_]);
        glDrawRangeElements(GL_TRIANGLES, 0, vertexCount - 1, (GLsizei)indexCount, GL_UNSIGNED_SHORT,
                            (const void*)((uintptr_t)firstIndex * 2));
    }

    void beginTarget(const RenderTargetDesc& t) override {
        target_ = t;
        if (t.texture) {
            RtData* rt = ensureRenderTarget(t.texture);
            glBindFramebuffer(GL_FRAMEBUFFER, rt ? rt->fbo : 0);
        } else {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            gl3dsSelectScreen(t.screen == 1 ? GL3DS_SCREEN_BOTTOM : GL3DS_SCREEN_TOP);
            gl3dsSelectEye(t.eye == 1 ? GL3DS_EYE_RIGHT : GL3DS_EYE_LEFT);
        }
        glViewport(0, 0, t.width, t.height);
        viewOffset_ = 0;
        loadProjection();
        scissorOn_ = false;
        glDisable(GL_SCISSOR_TEST);
    }

    void setViewOffset(float dx) override {
        if (dx == viewOffset_) return;
        viewOffset_ = dx;
        loadProjection();
    }

    void clear(bool color, uint32_t rgb, float alpha, bool stencil) override {
        GLbitfield bits = 0;
        if (color) {
            glClearColor(((rgb >> 16) & 255) / 255.0f, ((rgb >> 8) & 255) / 255.0f, (rgb & 255) / 255.0f, alpha);
            bits |= GL_COLOR_BUFFER_BIT;
            applyColorMask(0xF);
        }
        const bool clearStencil = stencil && targetHasStencil();
        if (clearStencil) {
            glClearStencil(0);
            glStencilMask(0xFF);
            stencilWriteMask_ = 0xFF;
            // Depth and stencil share an attachment. Enable depth writes for this clear
            // so Opengl3DS can clear both together with a GX memory fill.
            glDepthMask(GL_TRUE);
            bits |= GL_STENCIL_BUFFER_BIT | GL_DEPTH_BUFFER_BIT;
        }
        if (bits) glClear(bits);
        if (clearStencil) glDepthMask(GL_FALSE);
    }

    void setScissor(const Rectangle* r) override {
        if (!r) {
            if (scissorOn_) glDisable(GL_SCISSOR_TEST);
            scissorOn_ = false;
            return;
        }
        int x = (int)r->x, w = (int)r->width, h = (int)r->height;
        int y = target_.texture ? (int)r->y : target_.height - (int)(r->y + r->height);
        if (w < 0) w = 0;
        if (h < 0) h = 0;
        glScissor(x, y, w, h);
        if (!scissorOn_) glEnable(GL_SCISSOR_TEST);
        scissorOn_ = true;
    }

    void setStencil(StencilMode mode, uint8_t ref) override {
        if (mode == StencilMode::Off) {
            if (stencilOn_) glDisable(GL_STENCIL_TEST);
            stencilOn_ = false;
            return;
        }
        if (!stencilOn_) glEnable(GL_STENCIL_TEST);
        stencilOn_ = true;
        glStencilFunc(GL_EQUAL, ref, 0xFF);
        GLenum op = mode == StencilMode::WriteIncr ? GL_INCR : mode == StencilMode::WriteDecr ? GL_DECR : GL_KEEP;
        glStencilOp(GL_KEEP, GL_KEEP, op);
        GLuint wm = mode == StencilMode::Test ? 0 : 0xFF;
        if (wm != stencilWriteMask_) {
            glStencilMask(wm);
            stencilWriteMask_ = wm;
        }
    }

    void releaseTexture(TextureSource* s) override {
        adopt(s);  // names of an older device died with its context: nothing to delete
        forgetResident(s);
        if (s->_gpuHandle) {
            GLuint n = s->_gpuHandle;
            if (boundTex_ == n) boundTex_ = 0;
            glDeleteTextures(1, &n);
            s->_gpuHandle = 0;
        }
        if (s->_gpuData) {
            RtData* rt = (RtData*)s->_gpuData;
            if (rt->fbo) glDeleteFramebuffers(1, &rt->fbo);
            if (rt->depthStencil) glDeleteRenderbuffers(1, &rt->depthStencil);
            delete rt;
            s->_gpuData = nullptr;
        }
        s->_gpuVersion = 0;
        s->_gpuStyle = 0;
    }

    size_t evictTextures(uint32_t since) override {
        size_t freed = 0;
        for (size_t i = 0; i < resident_.size();) {
            TextureSource* s = resident_[i];
            if (s->lastUseFrame < since && evictable(s)) {
                freed += s->gpuBytes;
                evict(s);  // swap-removes resident_[i]
            } else {
                i++;
            }
        }
        return freed;
    }

    uint32_t frameIndex() const override { return frame_; }
    size_t textureBytes() const override { return textureBytes_; }

private:
    // --- texture memory: uploaded textures, eviction of reloadable ones, out-of-memory recovery ---
    static bool evictable(const TextureSource* s) {
        return !s->sourcePath.empty() && TextureSource::reloader && !s->isRenderTarget && !s->keepPixels &&
               s->format == TextureFormat::Native;
    }

    void forgetResident(TextureSource* s) {
        if (!s->gpuBytes) return;
        for (size_t i = 0; i < resident_.size(); i++)
            if (resident_[i] == s) {
                resident_[i] = resident_.back();
                resident_.pop_back();
                break;
            }
        textureBytes_ -= s->gpuBytes;
        s->gpuBytes = 0;
        freedGen_++;
    }

    // drops the GPU copy (the TextureSource and its Textures stay valid; the next bind reloads it)
    void evict(TextureSource* s) {
        forgetResident(s);
        if (s->_gpuHandle) {
            GLuint n = s->_gpuHandle;
            if (boundTex_ == n) boundTex_ = 0;
            glDeleteTextures(1, &n);
            s->_gpuHandle = 0;
        }
        std::vector<uint8_t>().swap(s->nativeData);
        s->_gpuVersion = 0;
        s->_gpuStyle = 0;
        s->evicted = true;
    }

    // out of texture memory while uploading `self`: evicts reloadable textures not drawn in this frame,
    // least recently drawn first, until `need` bytes are freed; returns the bytes freed
    size_t evictForUpload(TextureSource* self, size_t need) {
        size_t freed = 0;
        while (freed < need) {
            TextureSource* oldest = nullptr;
            for (TextureSource* s : resident_)
                if (s != self && s->lastUseFrame < frame_ && evictable(s) &&
                    (!oldest || s->lastUseFrame < oldest->lastUseFrame))
                    oldest = s;
            if (!oldest) break;
            freed += oldest->gpuBytes;
            evict(oldest);
        }
        return freed;
    }

    void outOfMemory(TextureSource* s, size_t need) {
        s->_oomGen = freedGen_;
        size_t linear = 0;
#ifdef __3DS__
        linear = linearSpaceFree();
#endif
        log("TwoDS: out of texture memory: %s needs %u KB (linear heap free %u KB, textures %u KB in %u)\n",
            s->label.empty() ? "(texture)" : s->label.c_str(), (unsigned)(need >> 10), (unsigned)(linear >> 10),
            (unsigned)(textureBytes_ >> 10), (unsigned)resident_.size());
    }

    void addResident(TextureSource* s, size_t bytes) {
        s->gpuBytes = bytes;
        textureBytes_ += bytes;
        resident_.push_back(s);
    }

    std::vector<TextureSource*> resident_;  // textures holding GPU storage (gpuBytes > 0)
    size_t textureBytes_ = 0;
    uint32_t freedGen_ = 1;  // bumped whenever texture memory is released (failed uploads retry then)

    bool targetHasStencil() const { return !target_.texture || target_.texture->rtStencil; }

    // ShaderBinding draws: the program's attributes over the same stream, `pia_proj` = the
    // projection of loadProjection (column-major, GL convention: GLSL programs take it as is)
    void drawShader(const ShaderBinding& sb, const DrawState& s, uint32_t baseVertex, uint32_t vertexCount, uint32_t firstIndex, uint32_t indexCount) {
        GLuint p = (GLuint)sb.program;
        if (sb.aPos == -2) {
            sb.aPos = glGetAttribLocation(p, "pia_pos");
            sb.aUv = glGetAttribLocation(p, "pia_texcoord");
            sb.aColor = glGetAttribLocation(p, "pia_color");
            sb.uProj = glGetUniformLocation(p, "pia_proj");
        }
        glUseProgram(p);
        shaderOn_ = true;
        prog_ = nullptr;  // the program's fragment part owns the combiners
        if (alphaTest_) {
            glDisable(GL_ALPHA_TEST);
            alphaTest_ = false;
        }
        if (sb.uProj >= 0) {
            const Rectangle& v = target_.view;
            float l = v.x - viewOffset_, r = v.x + v.width - viewOffset_;
            float b = target_.texture ? v.y : v.y + v.height, t = target_.texture ? v.y + v.height : v.y;
            float m[16] = {2 / (r - l), 0, 0, 0, 0, 2 / (t - b), 0, 0, 0, 0, -1, 0, -(r + l) / (r - l), -(t + b) / (t - b), 0, 1};
            glUniformMatrix4fv(sb.uProj, 1, GL_FALSE, m);
        }
        if (sb.apply) sb.apply(sb, sb.user);
        bindTexture(s.texture);  // an extra texture's first upload goes through unit 0
        applyBlend(s.blend);
        applyColorMask(s.colorMask);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_[cur_]);
        const uintptr_t off = (uintptr_t)baseVertex * sizeof(Vertex);
        if (sb.aPos >= 0) {
            glVertexAttribPointer((GLuint)sb.aPos, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (const void*)off);
            glEnableVertexAttribArray((GLuint)sb.aPos);
        }
        if (sb.aUv >= 0) {
            glVertexAttribPointer((GLuint)sb.aUv, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (const void*)(off + 8));
            glEnableVertexAttribArray((GLuint)sb.aUv);
        }
        if (sb.aColor >= 0) {
            glVertexAttribPointer((GLuint)sb.aColor, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), (const void*)(off + 16));
            glEnableVertexAttribArray((GLuint)sb.aColor);
        }
        lastOff_ = ~(uintptr_t)0;  // the fixed arrays are re-pointed after a shader draw
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_[cur_]);
        glDrawRangeElements(GL_TRIANGLES, 0, vertexCount - 1, (GLsizei)indexCount, GL_UNSIGNED_SHORT,
                            (const void*)((uintptr_t)firstIndex * 2));
        if (sb.aPos >= 0) glDisableVertexAttribArray((GLuint)sb.aPos);
        if (sb.aUv >= 0) glDisableVertexAttribArray((GLuint)sb.aUv);
        if (sb.aColor >= 0) glDisableVertexAttribArray((GLuint)sb.aColor);
    }
    void endShader() {
        glUseProgram(0);
        shaderOn_ = false;
        prog_ = nullptr;
        lastOff_ = ~(uintptr_t)0;
    }

    void loadProjection() {
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        const Rectangle& v = target_.view;
        float l = v.x - viewOffset_, r = v.x + v.width - viewOffset_;
        if (target_.texture)
            glOrthof(l, r, v.y, v.y + v.height, -1, 1);   // view top -> texture row 0 (t = 0)
        else
            glOrthof(l, r, v.y + v.height, v.y, -1, 1);   // y down on the screens
        glMatrixMode(GL_MODELVIEW);
    }

    void unmapAll() {
        if (!mapped_) return;
        glBindBuffer(GL_ARRAY_BUFFER, vbo_[cur_]);
        glUnmapBuffer(GL_ARRAY_BUFFER);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_[cur_]);
        glUnmapBuffer(GL_ELEMENT_ARRAY_BUFFER);
        mapped_ = false;
        lastOff_ = ~(uintptr_t)0;
    }

    void applyStyle(TextureSource* s) {
        GLint f = s->scaleMode == ScaleMode::Nearest ? GL_NEAREST : GL_LINEAR;
        GLint minf = f;
        if (s->mipmaps) minf = s->scaleMode == ScaleMode::Nearest ? GL_NEAREST_MIPMAP_NEAREST : GL_LINEAR_MIPMAP_LINEAR;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minf);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
        GLint w = s->addressMode == AddressMode::Repeat ? GL_REPEAT
                  : s->addressMode == AddressMode::MirrorRepeat ? GL_MIRRORED_REPEAT : GL_CLAMP_TO_EDGE;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, w);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, w);
        s->_gpuStyle = s->styleVersion;
    }

    // A texture whose GL objects belong to an older device (its context is gone): forget them, the
    // pixels / native data upload again on this one.
    void adopt(TextureSource* s) {
        if (s->_gpuGen == gen_) return;
        s->_gpuGen = gen_;
        s->_gpuHandle = 0;
        s->gpuBytes = 0;  // counted by the old device
        s->_oomGen = 0;
        delete (RtData*)s->_gpuData;  // just the struct: its framebuffer names died with the old context
        s->_gpuData = nullptr;
        s->_gpuVersion = 0;
        s->_gpuStyle = 0;
    }

    static int nativeBpp(uint32_t f) {  // bits per pixel of a native format
        switch (f) {
            case GL_RGBA8_NATIVE_3DS: return 32;
            case GL_RGB8_NATIVE_3DS: return 24;
            case GL_LUMINANCE8_NATIVE_3DS:
            case GL_ALPHA8_NATIVE_3DS:
            case GL_LUMINANCE4_ALPHA4_NATIVE_3DS:
            case GL_ETC1_ALPHA4_NATIVE_3DS: return 8;
            case GL_LUMINANCE4_NATIVE_3DS:
            case GL_ALPHA4_NATIVE_3DS:
            case GL_ETC1_RGB8_NATIVE_3DS: return 4;
            default: return 16;
        }
    }

    static void drainErrors() {
        for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; i++) {
        }
    }

    void upload(TextureSource* s) {
        forgetResident(s);  // storage is (re)allocated below
        if (!s->_gpuHandle) {
            GLuint n;
            glGenTextures(1, &n);
            s->_gpuHandle = n;
        }
        glBindTexture(GL_TEXTURE_2D, s->_gpuHandle);
        boundTex_ = s->_gpuHandle;
        const GLsizei W = (GLsizei)s->allocWidth, H = (GLsizei)s->allocHeight;
        size_t bytes = 0;
        bool failed = false;
        if (s->isRenderTarget) {
            bytes = (size_t)W * H * 4;
            for (int attempt = 0; attempt < 2; attempt++) {
                drainErrors();
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
                failed = glGetError() == GL_OUT_OF_MEMORY;
                if (!failed || !evictForUpload(s, bytes)) break;
            }
        } else if (s->format == TextureFormat::Native) {
            // an evicted texture (or one whose upload failed): its data comes back from its file
            if (s->nativeData.empty() && evictable(s) && !TextureSource::reloader(s))
                log("TwoDS: cannot reload %s\n", s->sourcePath.c_str());
            s->evicted = false;
            const int bpp = nativeBpp(s->nativeFormat);
            for (int attempt = 0; attempt < 2; attempt++) {
                drainErrors();
                const uint8_t* p = s->nativeData.data();
                size_t left = s->nativeData.size();
                bytes = 0;
                for (int l = 0; l < s->nativeLevels; l++) {
                    GLsizei lw = W >> l, lh = H >> l;
                    if (lw < 8 || lh < 8) break;
                    size_t sz = (size_t)lw * lh * bpp / 8;
                    if (sz > left) break;
                    glCompressedTexImage2D(GL_TEXTURE_2D, l, s->nativeFormat, lw, lh, 0, (GLsizei)sz, p);
                    if (glGetError() == GL_OUT_OF_MEMORY) {
                        failed = true;
                        break;
                    }
                    p += sz;
                    left -= sz;
                    bytes += sz;
                }
                if (!failed) break;
                // what the whole chain needs (level 0 failing = nothing allocated)
                size_t need = 0;
                for (int l = 0; l < s->nativeLevels && (W >> l) >= 8 && (H >> l) >= 8; l++)
                    need += (size_t)(W >> l) * (H >> l) * bpp / 8;
                bytes = need;
                if (attempt == 1 || !evictForUpload(s, need)) break;
                failed = false;
            }
            // reloadable data is dropped either way (a failed upload reloads when memory is freed)
            if (!s->keepPixels && (!failed || evictable(s))) std::vector<uint8_t>().swap(s->nativeData);
        } else {
            GLenum fmt = GL_RGBA, type = GL_UNSIGNED_BYTE;
            int bpp = 4;
            switch (s->format) {
                case TextureFormat::RGBA4: type = GL_UNSIGNED_SHORT_4_4_4_4; bpp = 2; break;
                case TextureFormat::RGB565: fmt = GL_RGB; type = GL_UNSIGNED_SHORT_5_6_5; bpp = 2; break;
                case TextureFormat::RGBA5551: type = GL_UNSIGNED_SHORT_5_5_5_1; bpp = 2; break;
                case TextureFormat::LA8: fmt = GL_LUMINANCE_ALPHA; bpp = 2; break;
                case TextureFormat::A8: fmt = GL_ALPHA; bpp = 1; break;
                default: break;
            }
            if (!s->pixels.empty()) {
                bytes = (size_t)W * H * bpp;
                if (s->mipmaps) bytes += bytes / 3;
                for (int attempt = 0; attempt < 2; attempt++) {
                    drainErrors();
                    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
                    glTexImage2D(GL_TEXTURE_2D, 0, (GLint)fmt, W, H, 0, fmt, type, s->pixels.data());
                    if (s->mipmaps) glGenerateMipmap(GL_TEXTURE_2D);
                    failed = glGetError() == GL_OUT_OF_MEMORY;
                    if (!failed || attempt == 1 || !evictForUpload(s, bytes)) break;
                }
                // a failed upload keeps its pixels for the retry
                if (!failed && !s->keepPixels) std::vector<uint8_t>().swap(s->pixels);
            }
        }
        if (failed) {
            outOfMemory(s, bytes);  // drawn white until texture memory is freed (bindTexture retries)
        } else {
            s->_oomGen = 0;
            if (bytes) addResident(s, bytes);
        }
        s->_gpuVersion = s->version;
        applyStyle(s);
    }

    RtData* ensureRenderTarget(TextureSource* s) {
        adopt(s);
        if (!s->_gpuHandle || s->_gpuVersion != s->version) upload(s);
        RtData* rt = (RtData*)s->_gpuData;
        if (!rt) {
            rt = new RtData();
            s->_gpuData = rt;
            glGenFramebuffers(1, &rt->fbo);
            glBindFramebuffer(GL_FRAMEBUFFER, rt->fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s->_gpuHandle, 0);
            if (s->rtStencil) {
                glGenRenderbuffers(1, &rt->depthStencil);
                glBindRenderbuffer(GL_RENDERBUFFER, rt->depthStencil);
                glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, (GLsizei)s->allocWidth, (GLsizei)s->allocHeight);
                glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rt->depthStencil);
                glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, rt->depthStencil);
            }
            GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
            if (st != GL_FRAMEBUFFER_COMPLETE) log("TwoDS: render texture incomplete (0x%x)\n", st);
        }
        return rt;
    }

    // extra texture units of ShaderBinding programs (unit 0 = the batch texture)
    void bindTextureUnit(int unit, TextureSource* s) override {
        if (!s) return;
        if (unit <= 0) {
            bindTexture(s);
            return;
        }
        adopt(s);
        s->lastUseFrame = frame_;
        if (s->isRenderTarget) {
            if (!s->_gpuHandle) ensureRenderTarget(s);
        } else if (!s->_gpuHandle || s->_gpuVersion != s->version || (s->_oomGen && s->_oomGen != freedGen_)) {
            upload(s);  // binds on unit 0
            boundTex_ = s->_gpuHandle;
        }
        glActiveTexture(GL_TEXTURE0 + (GLenum)unit);
        glBindTexture(GL_TEXTURE_2D, s->_gpuHandle);
        if (s->_gpuStyle != s->styleVersion) applyStyle(s);
        glActiveTexture(GL_TEXTURE0);
    }

    void bindTexture(TextureSource* s) {
        adopt(s);
        s->lastUseFrame = frame_;
        if (s->isRenderTarget) {
            if (!s->_gpuHandle) ensureRenderTarget(s);
        } else if (!s->_gpuHandle || s->_gpuVersion != s->version || (s->_oomGen && s->_oomGen != freedGen_)) {
            upload(s);
        }
        if (boundTex_ != s->_gpuHandle) {
            glBindTexture(GL_TEXTURE_2D, s->_gpuHandle);
            boundTex_ = s->_gpuHandle;
        }
        if (s->_gpuStyle != s->styleVersion) applyStyle(s);
    }

    void applyProgram(const CombinerProgram* p) {
        if (p == prog_ && p->version == progVersion_) return;
        prog_ = p;
        progVersion_ = p->version;
        glCombinerStages3DS(p->stageCount);
        for (int i = 0; i < p->stageCount; i++) {
            const CombinerStage& s = p->stages[i];
            glCombinerSrc3DS(i, GL_RGB, glSrc(s.srcRgb[0]), glSrc(s.srcRgb[1]), glSrc(s.srcRgb[2]));
            glCombinerSrc3DS(i, GL_ALPHA, glSrc(s.srcAlpha[0]), glSrc(s.srcAlpha[1]), glSrc(s.srcAlpha[2]));
            glCombinerOp3DS(i, GL_RGB, glOp(s.opRgb[0]), glOp(s.opRgb[1]), glOp(s.opRgb[2]));
            glCombinerOp3DS(i, GL_ALPHA, glOp(s.opAlpha[0]), glOp(s.opAlpha[1]), glOp(s.opAlpha[2]));
            glCombinerFunc3DS(i, GL_RGB, glFunc(s.funcRgb));
            glCombinerFunc3DS(i, GL_ALPHA, glFunc(s.funcAlpha));
            glCombinerScale3DS(i, GL_RGB, (GLfloat)s.scaleRgb);
            glCombinerScale3DS(i, GL_ALPHA, (GLfloat)s.scaleAlpha);
            glCombinerColor3DS(i, s.constant[0], s.constant[1], s.constant[2], s.constant[3]);
            if (i < 4) {
                glCombinerBufferWrite3DS(i, GL_RGB, s.bufferWriteRgb);
                glCombinerBufferWrite3DS(i, GL_ALPHA, s.bufferWriteAlpha);
            }
        }
        glCombinerBufferColor3DS(p->bufferColor[0], p->bufferColor[1], p->bufferColor[2], p->bufferColor[3]);
        if (p->alphaTest != alphaTest_ || (p->alphaTest && p->alphaRef != alphaRef_)) {
            if (p->alphaTest) {
                glEnable(GL_ALPHA_TEST);
                glAlphaFunc(GL_GEQUAL, p->alphaRef);
            } else {
                glDisable(GL_ALPHA_TEST);
            }
            alphaTest_ = p->alphaTest;
            alphaRef_ = p->alphaRef;
        }
    }

    void applyBlend(BlendMode b) {
        if (b == blend_) return;
        blend_ = b;
        if (b == BlendMode::None) {
            if (blendOn_) glDisable(GL_BLEND);
            blendOn_ = false;
            return;
        }
        if (!blendOn_) glEnable(GL_BLEND);
        blendOn_ = true;
        GLenum eq = GL_FUNC_ADD;
        // premultiplied colors everywhere (combiner programs output premultiplied)
        switch (b) {
            case BlendMode::Add: glBlendFunc(GL_ONE, GL_ONE); break;
            case BlendMode::Multiply: glBlendFuncSeparate(GL_DST_COLOR, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); break;
            case BlendMode::Screen: glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_COLOR, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); break;
            case BlendMode::Erase: glBlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_ALPHA); break;
            case BlendMode::Min: eq = GL_MIN; glBlendFunc(GL_ONE, GL_ONE); break;
            case BlendMode::Max: eq = GL_MAX; glBlendFunc(GL_ONE, GL_ONE); break;
            case BlendMode::Subtract: eq = GL_FUNC_REVERSE_SUBTRACT; glBlendFunc(GL_ONE, GL_ONE); break;
            default: glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); break;
        }
        if (eq != blendEq_) {
            glBlendEquation(eq);
            blendEq_ = eq;
        }
    }

    void applyColorMask(uint8_t m) {
        if (m == colorMask_) return;
        colorMask_ = m;
        glColorMask((m & 1) != 0, (m & 2) != 0, (m & 4) != 0, (m & 8) != 0);
    }

    GLuint vbo_[2] = {0, 0}, ibo_[2] = {0, 0};
    uint32_t vcap_, icap_;
    Vertex* vmap_ = nullptr;
    uint16_t* imap_ = nullptr;
    bool mapped_ = false;
    int cur_ = 0;
    uint32_t frame_ = 0;
    int streamsThisFrame_ = 0;
    uintptr_t lastOff_ = ~(uintptr_t)0;
    int lastBuf_ = -1;
    RenderTargetDesc target_;
    float viewOffset_ = 0;
    GLuint boundTex_ = 0;
    uint32_t gen_ = ++g_deviceGeneration;
    const CombinerProgram* prog_ = nullptr;
    bool shaderOn_ = false;  // a ShaderBinding program is bound (glUseProgram)
    uint32_t progVersion_ = 0;
    bool alphaTest_ = false;
    float alphaRef_ = 0;
    BlendMode blend_ = BlendMode::Inherit;
    bool blendOn_ = false;
    GLenum blendEq_ = GL_FUNC_ADD;
    uint8_t colorMask_ = 0xF;
    bool scissorOn_ = false;
    bool stencilOn_ = false;
    GLuint stencilWriteMask_ = 0xFF;
};

Device* createGLDevice(const RendererOptions& o) { return new GLDevice(o); }

}  // namespace two
