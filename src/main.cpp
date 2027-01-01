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

static const char* FRAG = R"(
#ifdef GL_ES
precision mediump float;
#endif
varying vec2 v_uv;
uniform sampler2D u_tex;
uniform vec2 u_px;
uniform float u_intensity;
uniform float u_threshold;
uniform float u_radius;
uniform float u_refraction;
uniform float u_aberration;
uniform float u_saturation;

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }

vec3 bright(vec2 uv) {
    vec3 c = texture2D(u_tex, uv).rgb;
    float peak = max(c.r, max(c.g, c.b));
    return c * smoothstep(u_threshold, u_threshold + 0.35, peak);
}

void main() {
    // преломление: картинка изгибается у краёв ярких объектов
    vec2 d = u_px * 6.0;
    vec2 grad = vec2(
        luma(bright(v_uv + vec2(d.x, 0.0))) - luma(bright(v_uv - vec2(d.x, 0.0))),
        luma(bright(v_uv + vec2(0.0, d.y))) - luma(bright(v_uv - vec2(0.0, d.y))));
    vec2 uv = v_uv + grad * u_px * 14.0 * u_refraction;

    vec2 ca = (uv - 0.5) * 0.006 * u_aberration;
    vec3 col = vec3(
        texture2D(u_tex, uv + ca).r,
        texture2D(u_tex, uv).g,
        texture2D(u_tex, uv - ca).b);

    // свечение: выборки по спирали, ближний ореол и дальний свет
    float scale = u_radius / (u_px.y * 720.0);
    vec3 near = vec3(0.0);
    vec3 far = vec3(0.0);
    float nw = 0.0;
    float fw = 0.0;
    for (int i = 0; i < 48; i++) {
        float t = (float(i) + 0.5) / 48.0;
        float a = float(i) * 2.399963;
        vec2 off = vec2(cos(a), sin(a)) * sqrt(t) * u_px * scale;
        float w = exp(-3.0 * t);
        near += bright(uv + off * 18.0) * w;
        far += bright(uv + off * 80.0) * w;
        nw += w;
        fw += w;
    }
    vec3 glow = (near / nw + far / fw * 0.8) * u_intensity;

    col = mix(vec3(luma(col)), col, u_saturation);
    col = clamp(col, 0.0, 1.0);
    // screen-смешивание: чёрное остаётся чёрным, без дымки
    col = 1.0 - (1.0 - col) * exp(-glow * 1.6);
    gl_FragColor = vec4(col, 1.0);
}
)";

class GlowNode : public CCNode {
    CCGLProgram* m_program = nullptr;
    GLuint m_texture = 0;
    int m_width = 0;
    int m_height = 0;

    bool setup() {
        if (!CCNode::init()) return false;
        auto program = new CCGLProgram();
        if (!program->initWithVertexShaderByteArray(VERT, FRAG)) {
            program->release();
            return false;
        }
        program->addAttribute(kCCAttributeNamePosition, kCCVertexAttrib_Position);
        if (!program->link()) {
            program->release();
            return false;
        }
        program->updateUniforms();
        m_program = program;
        return true;
    }

    void set(char const* name, float value) {
        m_program->setUniformLocationWith1f(m_program->getUniformLocationForName(name), value);
    }

    float setting(char const* name) {
        return static_cast<float>(Mod::get()->getSettingValue<double>(name));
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
        if (m_texture) ccGLDeleteTexture(m_texture);
        CC_SAFE_RELEASE(m_program);
    }

    void draw() override {
        if (!Mod::get()->getSettingValue<bool>("enabled")) return;

        GLint vp[4];
        glGetIntegerv(GL_VIEWPORT, vp);
        if (vp[2] <= 0 || vp[3] <= 0) return;

        glActiveTexture(GL_TEXTURE0);
        if (!m_texture) glGenTextures(1, &m_texture);
        ccGLBindTexture2D(m_texture);

        if (vp[2] != m_width || vp[3] != m_height) {
            m_width = vp[2];
            m_height = vp[3];
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, m_width, m_height, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
        }
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, vp[0], vp[1], m_width, m_height);

        m_program->use();
        m_program->setUniformLocationWith2f(
            m_program->getUniformLocationForName("u_px"), 1.f / m_width, 1.f / m_height);
        set("u_intensity", setting("intensity"));
        set("u_threshold", setting("threshold"));
        set("u_radius", setting("radius"));
        set("u_refraction", setting("refraction"));
        set("u_aberration", setting("aberration"));
        set("u_saturation", setting("saturation"));

        static const GLfloat quad[] = { -1.f, -1.f, 1.f, -1.f, -1.f, 1.f, 1.f, 1.f };
        ccGLEnableVertexAttribs(kCCVertexAttribFlag_Position);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glVertexAttribPointer(kCCVertexAttrib_Position, 2, GL_FLOAT, GL_FALSE, 0, quad);
        ccGLBlendFunc(GL_ONE, GL_ZERO);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        ccGLBlendFunc(CC_BLEND_SRC, CC_BLEND_DST);
    }
};

class $modify(PlayLayer) {
    bool init(GJGameLevel* level, bool useReplay, bool dontCreateObjects) {
        if (!PlayLayer::init(level, useReplay, dontCreateObjects)) return false;
        if (auto glow = GlowNode::create()) {
            // под интерфейсом, поверх уровня
            int z = m_uiLayer ? m_uiLayer->getZOrder() - 1 : 1000;
            this->addChild(glow, z);
        } else {
            log::error("RTX Glow: shader failed to compile");
        }
        return true;
    }
};
