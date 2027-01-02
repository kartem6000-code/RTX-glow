#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>

using namespace geode::prelude;

static const char* VERT = R"(
attribute vec2 a_position;
varying vec2 v_uv;
void main() {
    v_uv = a_position * 0.5 + 0.5;
    gl_Position = vec4(a_position, 0.0, 1.0);
}
)";

static const char* BRIGHT = R"(
#ifdef GL_ES
precision mediump float;
#endif
varying vec2 v_uv;
uniform sampler2D u_tex;
uniform vec2 u_step;
uniform float u_value;
vec3 pick(vec2 uv) {
    vec3 c = texture2D(u_tex, uv).rgb;
    float peak = max(c.r, max(c.g, c.b));
    return c * smoothstep(u_value, u_value + 0.35, peak);
}
void main() {
    gl_FragColor = vec4((pick(v_uv + u_step) + pick(v_uv - u_step)
        + pick(v_uv + vec2(u_step.x, -u_step.y))
        + pick(v_uv + vec2(-u_step.x, u_step.y))) * 0.25, 1.0);
}
)";

static const char* BLUR = R"(
#ifdef GL_ES
precision mediump float;
#endif
varying vec2 v_uv;
uniform sampler2D u_tex;
uniform vec2 u_step;
uniform float u_value;
void main() {
    vec3 c = texture2D(u_tex, v_uv).rgb * 4.0;
    c += texture2D(u_tex, v_uv + vec2(u_step.x, 0.0)).rgb * 2.0;
    c += texture2D(u_tex, v_uv - vec2(u_step.x, 0.0)).rgb * 2.0;
    c += texture2D(u_tex, v_uv + vec2(0.0, u_step.y)).rgb * 2.0;
    c += texture2D(u_tex, v_uv - vec2(0.0, u_step.y)).rgb * 2.0;
    c += texture2D(u_tex, v_uv + u_step).rgb;
    c += texture2D(u_tex, v_uv - u_step).rgb;
    c += texture2D(u_tex, v_uv + vec2(u_step.x, -u_step.y)).rgb;
    c += texture2D(u_tex, v_uv + vec2(-u_step.x, u_step.y)).rgb;
    gl_FragColor = vec4(c / 16.0 * u_value, 1.0);
}
)";

static const char* STREAK = R"(
#ifdef GL_ES
precision mediump float;
#endif
varying vec2 v_uv;
uniform sampler2D u_tex;
uniform vec2 u_step;
uniform float u_value;
void main() {
    vec3 sum = vec3(0.0);
    for (int i = -4; i <= 4; i++) {
        vec3 c = texture2D(u_tex, v_uv + u_step * float(i)).rgb;
        float peak = max(c.r, max(c.g, c.b));
        c *= smoothstep(u_value - 0.3, u_value, peak);
        sum += c * (1.0 - abs(float(i)) * 0.2);
    }
    gl_FragColor = vec4(sum * 0.4, 1.0);
}
)";

static const char* RAYS = R"(
#ifdef GL_ES
precision mediump float;
#endif
varying vec2 v_uv;
uniform sampler2D u_tex;
uniform vec2 u_step;
uniform float u_value;
uniform float u_length;
uniform float u_decay;
void main() {
    vec2 delta = (u_step - v_uv) * u_length / 48.0;
    vec3 sum = vec3(0.0);
    float w = 1.0;
    float total = 0.0;
    for (int i = 0; i < 48; i++) {
        vec3 c = texture2D(u_tex, v_uv + delta * float(i)).rgb;
        float peak = max(c.r, max(c.g, c.b));
        sum += c * smoothstep(u_value, u_value + 0.3, peak) * w;
        total += w;
        w *= u_decay;
    }
    gl_FragColor = vec4(sum / total * 2.0, 1.0);
}
)";

static const char* FINAL = R"(
#ifdef GL_ES
precision mediump float;
#endif
varying vec2 v_uv;
uniform sampler2D u_tex;
uniform sampler2D u_glow;
uniform sampler2D u_flare;
uniform sampler2D u_rays;
uniform vec2 u_step;
uniform float u_intensity;
uniform float u_refraction;
uniform float u_aberration;
uniform float u_saturation;
uniform float u_contrast;
uniform float u_protection;
uniform float u_sharpness;
uniform float u_sharpSize;
uniform float u_vignette;
uniform float u_flareAmount;
uniform float u_raysAmount;
float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
void main() {
    vec2 d = u_step * 6.0;
    vec2 grad = vec2(
        luma(texture2D(u_glow, v_uv + vec2(d.x, 0.0)).rgb) - luma(texture2D(u_glow, v_uv - vec2(d.x, 0.0)).rgb),
        luma(texture2D(u_glow, v_uv + vec2(0.0, d.y)).rgb) - luma(texture2D(u_glow, v_uv - vec2(0.0, d.y)).rgb));
    vec2 uv = v_uv + grad * u_step * 30.0 * u_refraction;
    vec2 ca = (uv - 0.5) * 0.006 * u_aberration;
    vec3 col = vec3(
        texture2D(u_tex, uv + ca).r,
        texture2D(u_tex, uv).g,
        texture2D(u_tex, uv - ca).b);

    // резкость
    vec2 s = u_step * u_sharpSize;
    vec3 around = (texture2D(u_tex, uv + vec2(s.x, 0.0)).rgb
        + texture2D(u_tex, uv - vec2(s.x, 0.0)).rgb
        + texture2D(u_tex, uv + vec2(0.0, s.y)).rgb
        + texture2D(u_tex, uv - vec2(0.0, s.y)).rgb) * 0.25;
    col += (texture2D(u_tex, uv).rgb - around) * u_sharpness;
    col = clamp(mix(vec3(luma(col)), col, u_saturation), 0.0, 1.0);

    vec3 light = texture2D(u_glow, uv).rgb * u_intensity * 1.4;
    light += texture2D(u_flare, v_uv).rgb * u_flareAmount * 2.0;
    light += texture2D(u_rays, v_uv).rgb * u_raysAmount;
    light *= 1.0 - u_protection * smoothstep(0.3, 1.0, luma(col));

    col = 1.0 - (1.0 - col) * exp(-light);
    col = (col - 0.5) * u_contrast + 0.5;
    col *= 1.0 - u_vignette * smoothstep(0.25, 0.75, length(v_uv - 0.5));
    gl_FragColor = vec4(clamp(col, 0.0, 1.0), 1.0);
}
)";

struct Target {
    GLuint tex = 0;
    GLuint fbo = 0;
    int w = 0;
    int h = 0;
};

static void makeTexture(GLuint& tex, int w, int h) {
    if (!tex) glGenTextures(1, &tex);
    ccGLBindTexture2D(tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
}

class GlowNode : public CCNode {
    static constexpr int LEVELS = 7;
    CCGLProgram* m_bright = nullptr;
    CCGLProgram* m_blur = nullptr;
    CCGLProgram* m_streak = nullptr;
    CCGLProgram* m_rayProgram = nullptr;
    CCGLProgram* m_final = nullptr;
    GLuint m_scene = 0;
    int m_width = 0;
    int m_height = 0;
    Target m_levels[LEVELS];
    Target m_flare[2];
    Target m_rays;

    static CCGLProgram* makeProgram(char const* frag) {
        auto program = new CCGLProgram();
        if (!program->initWithVertexShaderByteArray(VERT, frag)) {
            program->release();
            return nullptr;
        }
        program->addAttribute(kCCAttributeNamePosition, kCCVertexAttrib_Position);
        if (!program->link()) {
            program->release();
            return nullptr;
        }
        program->updateUniforms();
        return program;
    }

    bool setup() {
        if (!CCNode::init()) return false;
        m_bright = makeProgram(BRIGHT);
        m_blur = makeProgram(BLUR);
        m_streak = makeProgram(STREAK);
        m_rayProgram = makeProgram(RAYS);
        m_final = makeProgram(FINAL);
        return m_bright && m_blur && m_streak && m_rayProgram && m_final;
    }

    static void set(CCGLProgram* p, char const* name, float value) {
        p->setUniformLocationWith1f(p->getUniformLocationForName(name), value);
    }

    static void setUnit(CCGLProgram* p, char const* name, int unit) {
        p->setUniformLocationWith1i(p->getUniformLocationForName(name), unit);
    }

    static void setStep(CCGLProgram* p, float x, float y) {
        p->setUniformLocationWith2f(p->getUniformLocationForName("u_step"), x, y);
    }

    static float setting(char const* name) {
        return static_cast<float>(Mod::get()->getSettingValue<double>(name));
    }

    static void quad() {
        static const GLfloat v[] = { -1.f, -1.f, 1.f, -1.f, -1.f, 1.f, 1.f, 1.f };
        ccGLEnableVertexAttribs(kCCVertexAttribFlag_Position);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glVertexAttribPointer(kCCVertexAttrib_Position, 2, GL_FLOAT, GL_FALSE, 0, v);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }

    static void pass(CCGLProgram* p, GLuint source, Target const& out, float x, float y, float value) {
        glBindFramebuffer(GL_FRAMEBUFFER, out.fbo);
        glViewport(0, 0, out.w, out.h);
        p->use();
        ccGLBindTexture2D(source);
        setStep(p, x, y);
        set(p, "u_value", value);
        quad();
    }

    static void resizeTarget(Target& t, int w, int h) {
        t.w = w > 1 ? w : 1;
        t.h = h > 1 ? h : 1;
        makeTexture(t.tex, t.w, t.h);
        if (!t.fbo) glGenFramebuffers(1, &t.fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.tex, 0);
    }

    static void freeTarget(Target& t) {
        if (t.fbo) glDeleteFramebuffers(1, &t.fbo);
        if (t.tex) ccGLDeleteTexture(t.tex);
    }

public:
    static GlowNode* create() {
        auto node = new GlowNode();
        if (node->setup()) {
            node->autorelease();
            return node;
        }
        delete node;
        return nullptr;
    }

    ~GlowNode() override {
        for (auto& t : m_levels) freeTarget(t);
        for (auto& t : m_flare) freeTarget(t);
        freeTarget(m_rays);
        if (m_scene) ccGLDeleteTexture(m_scene);
        CC_SAFE_RELEASE(m_bright);
        CC_SAFE_RELEASE(m_blur);
        CC_SAFE_RELEASE(m_streak);
        CC_SAFE_RELEASE(m_rayProgram);
        CC_SAFE_RELEASE(m_final);
    }

    void draw() override {
        if (!Mod::get()->getSettingValue<bool>("enabled")) return;

        GLint vp[4];
        GLint screen = 0;
        glGetIntegerv(GL_VIEWPORT, vp);
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &screen);
        if (vp[2] <= 0 || vp[3] <= 0) return;
        GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
        glDisable(GL_SCISSOR_TEST);
        glActiveTexture(GL_TEXTURE0);

        if (vp[2] != m_width || vp[3] != m_height) {
            m_width = vp[2];
            m_height = vp[3];
            makeTexture(m_scene, m_width, m_height);
            for (int i = 0; i < LEVELS; i++) {
                resizeTarget(m_levels[i], m_width >> (i + 1), m_height >> (i + 1));
            }
            for (auto& t : m_flare) resizeTarget(t, m_width >> 2, m_height >> 2);
            resizeTarget(m_rays, m_width >> 2, m_height >> 2);
        }

        glBindFramebuffer(GL_FRAMEBUFFER, screen);
        ccGLBindTexture2D(m_scene);
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, vp[0], vp[1], m_width, m_height);

        ccGLBlendFunc(GL_ONE, GL_ZERO);
        pass(m_bright, m_scene, m_levels[0], 1.f / m_width, 1.f / m_height, setting("threshold"));
        for (int i = 1; i < LEVELS; i++) {
            auto& in = m_levels[i - 1];
            pass(m_blur, in.tex, m_levels[i], 1.f / in.w, 1.f / in.h, 1.f);
        }

        bool flare = Mod::get()->getSettingValue<bool>("flare");
        if (flare) {
            float x = 1.f / m_flare[0].w;
            pass(m_streak, m_levels[1].tex, m_flare[0], x, 0.f, 0.45f);
            pass(m_streak, m_flare[0].tex, m_flare[1], x * 6.f, 0.f, 0.f);
            pass(m_streak, m_flare[1].tex, m_flare[0], x * 28.f, 0.f, 0.f);
        }

        bool rays = Mod::get()->getSettingValue<bool>("rays");
        if (rays) {
            m_rayProgram->use();
            set(m_rayProgram, "u_length", setting("rays-length"));
            set(m_rayProgram, "u_decay", setting("rays-decay"));
            pass(m_rayProgram, m_levels[1].tex, m_rays,
                setting("rays-x"), setting("rays-y"), setting("rays-threshold"));
        }

        float radius = setting("radius");
        float spread = radius <= 10.f ? 0.42f + 0.058f * radius : 1.f + (radius - 10.f) * 0.015f;
        float widen = radius > 3.f ? 1.f + (radius - 3.f) * 0.08f : 1.f;
        if (widen > 1.6f) widen = 1.6f;
        ccGLBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR);
        for (int i = LEVELS - 1; i > 0; i--) {
            auto& in = m_levels[i];
            pass(m_blur, in.tex, m_levels[i - 1], widen / in.w, widen / in.h, spread);
        }

        ccGLBlendFunc(GL_ONE, GL_ZERO);
        glBindFramebuffer(GL_FRAMEBUFFER, screen);
        glViewport(vp[0], vp[1], vp[2], vp[3]);

        auto p = m_final;
        p->use();
        setUnit(p, "u_glow", 1);
        setUnit(p, "u_flare", 2);
        setUnit(p, "u_rays", 3);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_levels[0].tex);
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, m_flare[0].tex);
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, m_rays.tex);
        glActiveTexture(GL_TEXTURE0);
        ccGLBindTexture2D(m_scene);
        setStep(p, 1.f / m_width, 1.f / m_height);
        set(p, "u_intensity", setting("intensity"));
        set(p, "u_refraction", Mod::get()->getSettingValue<bool>("refraction-enabled") ? setting("refraction") : 0.f);
        set(p, "u_sharpSize", setting("sharp-size"));
        set(p, "u_aberration", setting("aberration"));
        set(p, "u_saturation", setting("saturation"));
        set(p, "u_contrast", setting("contrast"));
        set(p, "u_protection", setting("protection"));
        set(p, "u_sharpness", setting("sharpness"));
        set(p, "u_vignette", setting("vignette"));
        set(p, "u_flareAmount", flare ? setting("flare-intensity") : 0.f);
        set(p, "u_raysAmount", rays ? setting("rays-intensity") : 0.f);
        quad();

        ccGLBlendFunc(CC_BLEND_SRC, CC_BLEND_DST);
        if (scissor) glEnable(GL_SCISSOR_TEST);
    }
};

class $modify(PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects)) return false;
        if (auto glow = GlowNode::create()) {
            int z = m_uiLayer ? m_uiLayer->getZOrder() - 1 : 1000;
            this->addChild(glow, z);
        } else {
            log::error("RTX Glow: shader failed to compile");
        }
        return true;
    }
};
