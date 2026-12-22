#include "client/gl_extra.h"

// raylib bundles the OpenGL function loader (glad) and initializes it at startup.
// Only the header is included here; the function pointers themselves live in raylib.
#include "external/glad.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace milly {

MsaaTarget createMsaaTarget(int width, int height, int desiredSamples, bool hdr) {
    MsaaTarget target;
    target.width = std::max(width, 1);
    target.height = std::max(height, 1);
    target.hdr = hdr;

    GLint maxSamples = 1;
    glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
    const int samples = std::clamp(desiredSamples, 1, static_cast<int>(maxSamples));
    const GLenum colorFormat = hdr ? GL_RGBA16F : GL_RGBA8;

    glGenFramebuffers(1, &target.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);

    glGenRenderbuffers(1, &target.color);
    glBindRenderbuffer(GL_RENDERBUFFER, target.color);
    if (samples > 1) {
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, colorFormat, target.width, target.height);
        GLint actual = 1;
        glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &actual);
        target.samples = std::max(static_cast<int>(actual), 1);
    } else {
        glRenderbufferStorage(GL_RENDERBUFFER, colorFormat, target.width, target.height);
        target.samples = 1;
    }
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, target.color);

    glGenRenderbuffers(1, &target.depth);
    glBindRenderbuffer(GL_RENDERBUFFER, target.depth);
    if (samples > 1) {
        glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, GL_DEPTH_COMPONENT24, target.width, target.height);
    } else {
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, target.width, target.height);
    }
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, target.depth);

    const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (!complete) destroyMsaaTarget(target);
    return target;
}

void destroyMsaaTarget(MsaaTarget& target) {
    if (target.color) glDeleteRenderbuffers(1, &target.color);
    if (target.depth) glDeleteRenderbuffers(1, &target.depth);
    if (target.fbo) glDeleteFramebuffers(1, &target.fbo);
    target = MsaaTarget{};
}

ColorTarget createColorTarget(int width, int height, bool hdr, bool singleChannel) {
    ColorTarget target;
    target.width = std::max(width, 1);
    target.height = std::max(height, 1);

    glGenTextures(1, &target.texture);
    glBindTexture(GL_TEXTURE_2D, target.texture);
    if (singleChannel) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, target.width, target.height, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
    } else if (hdr) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, target.width, target.height, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
    } else {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, target.width, target.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &target.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.texture, 0);
    const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (!complete) destroyColorTarget(target);
    return target;
}

void destroyColorTarget(ColorTarget& target) {
    if (target.fbo) glDeleteFramebuffers(1, &target.fbo);
    if (target.texture) glDeleteTextures(1, &target.texture);
    target = ColorTarget{};
}

void resolveMsaa(unsigned int srcFbo, unsigned int dstFbo, int width, int height) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, srcFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dstFbo);
    glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void blitToWindow(unsigned int srcFbo, int width, int height, int windowWidth, int windowHeight) {
    if (!srcFbo || width <= 0 || height <= 0 || windowWidth <= 0 || windowHeight <= 0) return;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, srcFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    const bool sameSize = width == windowWidth && height == windowHeight;
    glBlitFramebuffer(0, 0, width, height, 0, 0, windowWidth, windowHeight, GL_COLOR_BUFFER_BIT,
                      sameSize ? GL_NEAREST : GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void uploadBufferOrphaned(unsigned int vboId, int capacityBytes, const void* data, int dataBytes) {
    if (!vboId || !data || dataBytes <= 0 || capacityBytes <= 0) return;
    const int targetBytes = std::max(capacityBytes, dataBytes);
    glBindBuffer(GL_ARRAY_BUFFER, vboId);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(targetBytes), nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(dataBytes), data);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void markAndLimitGpuFrame(GpuFrameFence& fence) {
    if (!glFenceSync || !glClientWaitSync || !glDeleteSync) return;
    if (fence.fences[fence.slot]) {
        glDeleteSync(static_cast<GLsync>(fence.fences[fence.slot]));
        fence.fences[fence.slot] = nullptr;
    }
    fence.fences[fence.slot] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    fence.slot = (fence.slot + 1) % 2;
    if (fence.fences[fence.slot]) {
        GLsync old = static_cast<GLsync>(fence.fences[fence.slot]);
        // Wait at most 100 ms so a hung driver can never cause a permanent deadlock.
        glClientWaitSync(old, GL_SYNC_FLUSH_COMMANDS_BIT, 100ULL * 1000ULL * 1000ULL);
        glDeleteSync(old);
        fence.fences[fence.slot] = nullptr;
    }
}

void flushGpuCommands() {
    if (glFlush) glFlush();
}

void destroyGpuFrameFence(GpuFrameFence& fence) {
    if (glDeleteSync) {
        for (void*& f : fence.fences) {
            if (f) {
                glDeleteSync(static_cast<GLsync>(f));
                f = nullptr;
            }
        }
    } else {
        for (void*& f : fence.fences) f = nullptr;
    }
    fence.slot = 0;
}

void setupDepthOnlyFbo(unsigned int fbo, unsigned int depthTexture) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (depthTexture) {
        glBindTexture(GL_TEXTURE_2D, depthTexture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
        const float border[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
}

void enableShadowBias() {
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.6f, 2.5f);
}

void disableShadowBias() {
    glDisable(GL_POLYGON_OFFSET_FILL);
}

void clearColorAndDepthLinear(float r, float g, float b) {
    glDepthMask(GL_TRUE);
    glClearColor(r, g, b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void clearDepthOnly() {
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
}

void bindFbo(unsigned int fbo, int width, int height) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, width, height);
}

unsigned int createFullscreenVao() {
    unsigned int vao = 0;
    glGenVertexArrays(1, &vao);
    return vao;
}

void destroyFullscreenVao(unsigned int& vao) {
    if (vao) glDeleteVertexArrays(1, &vao);
    vao = 0;
}

void drawFullscreenTriangle(unsigned int vao) {
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
}

unsigned char* readWindowPixels(int width, int height) {
    const std::size_t rowBytes = static_cast<std::size_t>(width) * 4;
    unsigned char* raw = static_cast<unsigned char*>(std::malloc(rowBytes * static_cast<std::size_t>(height)));
    unsigned char* image = static_cast<unsigned char*>(std::malloc(rowBytes * static_cast<std::size_t>(height)));
    if (!raw || !image) {
        std::free(raw);
        std::free(image);
        return nullptr;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, raw);
    // OpenGL returns the bottom row first: flip vertically and force alpha to opaque.
    for (int y = 0; y < height; ++y) {
        std::memcpy(image + rowBytes * static_cast<std::size_t>(y),
                    raw + rowBytes * static_cast<std::size_t>(height - 1 - y), rowBytes);
    }
    for (std::size_t i = 3; i < rowBytes * static_cast<std::size_t>(height); i += 4) image[i] = 255;
    std::free(raw);
    return image;
}

namespace {
// One-time error check per newly created depth copy (avoids per-frame glGetError() pipeline stalls).
unsigned int gDepthCheckedSrc = 0;
unsigned int gDepthCheckedDst = 0;
int gDepthCheckedW = 0;
int gDepthCheckedH = 0;
bool gDepthCheckedOk = true;
} // namespace

DepthCopy createDepthCopy(int width, int height) {
    gDepthCheckedDst = 0;
    DepthCopy copy;
    copy.width = std::max(width, 1);
    copy.height = std::max(height, 1);
    glGenTextures(1, &copy.texture);
    glBindTexture(GL_TEXTURE_2D, copy.texture);
    // Same format as the render target depth (GL_DEPTH_COMPONENT24), otherwise blitting fails.
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, copy.width, copy.height, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &copy.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, copy.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, copy.texture, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!complete) destroyDepthCopy(copy);
    return copy;
}

void destroyDepthCopy(DepthCopy& copy) {
    if (copy.fbo && copy.fbo == gDepthCheckedDst) gDepthCheckedDst = 0;
    if (copy.fbo) glDeleteFramebuffers(1, &copy.fbo);
    if (copy.texture) glDeleteTextures(1, &copy.texture);
    copy = DepthCopy{};
}

bool copyDepth(unsigned int srcFbo, const DepthCopy& copy) {
    const bool needsCheck = (gDepthCheckedSrc != srcFbo || gDepthCheckedDst != copy.fbo ||
                             gDepthCheckedW != copy.width || gDepthCheckedH != copy.height);
    if (needsCheck) {
        while (glGetError() != GL_NO_ERROR) {
        } // clear prior errors: only report errors caused by the blit itself
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, srcFbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, copy.fbo);
    glBlitFramebuffer(0, 0, copy.width, copy.height, 0, 0, copy.width, copy.height, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    bool ok = gDepthCheckedOk;
    if (needsCheck) {
        ok = glGetError() == GL_NO_ERROR;
        gDepthCheckedSrc = srcFbo;
        gDepthCheckedDst = copy.fbo;
        gDepthCheckedW = copy.width;
        gDepthCheckedH = copy.height;
        gDepthCheckedOk = ok;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, srcFbo);
    return ok;
}

void enableSoftBlend() {
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
}

void disableSoftBlend() {
    blendAlphaWithDepth();
}

void blendOffNoDepth() {
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
}

void blendMultiplyNoDepth() {
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_DST_COLOR, GL_ZERO);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
}

void blendAdditiveNoDepth() {
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
}

void blendAlphaNoDepth() {
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
}

void blendAlphaWithDepth() {
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}

const char* gpuName() {
    const GLubyte* name = glGetString(GL_RENDERER);
    return name ? reinterpret_cast<const char*>(name) : "unknown";
}

const char* openglVersion() {
    const GLubyte* version = glGetString(GL_VERSION);
    return version ? reinterpret_cast<const char*>(version) : "unknown";
}

} // namespace milly
