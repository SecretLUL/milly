// Direct OpenGL calls for features raylib does not expose:
// HDR render targets with MSAA, intermediate targets for post-processing
// (SSAO, bloom, color grading), shadow maps, and depth copies.
#pragma once

namespace milly {

struct MsaaTarget {
    unsigned int fbo = 0;
    unsigned int color = 0;
    unsigned int depth = 0;
    int width = 0;
    int height = 0;
    int samples = 0; // actual sample count provided by the GPU (1 = no MSAA, 2, 4 ...)
    bool hdr = false;
};

// Creates a render target (optionally with MSAA and HDR GL_RGBA16F). On failure, fbo == 0.
MsaaTarget createMsaaTarget(int width, int height, int desiredSamples, bool hdr = true);
void destroyMsaaTarget(MsaaTarget& target);

// Simple texture render target (no MSAA, no depth) for HDR resolve, bloom, and SSAO.
struct ColorTarget {
    unsigned int fbo = 0;
    unsigned int texture = 0;
    int width = 0;
    int height = 0;
};
// hdr = true: GL_RGBA16F, singleChannel = true: GL_R8 (for SSAO), otherwise GL_RGBA8.
ColorTarget createColorTarget(int width, int height, bool hdr, bool singleChannel = false);
void destroyColorTarget(ColorTarget& target);

// Resolves an MSAA target into a non-MSAA target of the same size and format.
void resolveMsaa(unsigned int srcFbo, unsigned int dstFbo, int width, int height);

// Blits a non-MSAA target into the default window framebuffer (scaled if sizes differ).
void blitToWindow(unsigned int srcFbo, int width, int height, int windowWidth, int windowHeight);

// Uploads dynamic instance/particle data using buffer orphaning (glBufferData(NULL, GL_STREAM_DRAW) + glBufferSubData)
// so multithreaded OpenGL drivers do not stall on prior GPU jobs across multiple uploads per frame.
void uploadBufferOrphaned(unsigned int vboId, int capacityBytes, const void* data, int dataBytes);

// Limits the number of queued frames via OpenGL fences (max 1 frame in flight for low-latency smooth pacing).
struct GpuFrameFence {
    void* fences[2] = {nullptr, nullptr};
    int slot = 0;
};
void markAndLimitGpuFrame(GpuFrameFence& fence);
void flushGpuCommands();
void destroyGpuFrameFence(GpuFrameFence& fence);

// Shadow map: depth-only target, no color, with white border (outside = unshadowed).
void setupDepthOnlyFbo(unsigned int fbo, unsigned int depthTexture);
// Slight depth offset when rendering the shadow map to prevent shadow acne.
void enableShadowBias();
void disableShadowBias();

// Clears color (in linear 0..1 values) and depth of the current render target.
void clearColorAndDepthLinear(float r, float g, float b);

// Clears only the depth of the current render target (color is preserved).
void clearDepthOnly();

// Binds an FBO and sets the viewport.
void bindFbo(unsigned int fbo, int width, int height);

// Empty VAO for a fullscreen triangle (gl_VertexID in shader, no vertex buffer).
unsigned int createFullscreenVao();
void destroyFullscreenVao(unsigned int& vao);
void drawFullscreenTriangle(unsigned int vao);

// --- Soft particles and SSAO ---
struct DepthCopy {
    unsigned int fbo = 0;
    unsigned int texture = 0;
    int width = 0;
    int height = 0;
};
DepthCopy createDepthCopy(int width, int height);
void destroyDepthCopy(DepthCopy& copy);
// Copies depth from srcFbo into the copy and re-binds srcFbo as the active target.
// Returns false if the GPU reports an error (the copy is then unusable).
bool copyDepth(unsigned int srcFbo, const DepthCopy& copy);

// Blend and depth states for special effects and post-processing.
void enableSoftBlend();
void disableSoftBlend();
void blendOffNoDepth();
void blendMultiplyNoDepth();
void blendAdditiveNoDepth();
void blendAlphaNoDepth();
void blendAlphaWithDepth();

// Reads the current window contents (RGBA, top row first).
// Caller must free() the returned buffer. Intended for visible windows only.
unsigned char* readWindowPixels(int width, int height);

// GPU name and OpenGL version as reported by the driver.
const char* gpuName();
const char* openglVersion();

} // namespace milly
