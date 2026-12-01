#include "Renderer.h"
#include <QOpenGLContext>
#include <cmath>
#include "core/Parallel.h"

using namespace r3d;

static const char* kMeshVS = R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=1) in vec3 aNrm; layout(location=2) in float aMask;
uniform mat4 uMVP; uniform mat4 uView; uniform mat4 uModel; uniform mat3 uNrm;
out vec3 vN; out vec3 vWN; out vec3 vVP; out vec3 vBary; out float vMask;
void main(){
  vec4 w = uModel * vec4(aPos, 1.0);
  gl_Position = uMVP * w;
  vWN = normalize(uNrm * aNrm); vN = mat3(uView) * vWN; vVP = (uView * w).xyz;
  int k = gl_VertexID % 3; vBary = vec3(k == 0, k == 1, k == 2); vMask = aMask;
})";
static const char* kMeshFS = R"(#version 330 core
in vec3 vN; in vec3 vWN; in vec3 vVP; in vec3 vBary; in float vMask;
uniform vec3 uColor; uniform float uAlpha; uniform int uMode; uniform float uWire; uniform float uHover;
out vec4 frag;
void main(){
  vec3 fn = cross(dFdx(vVP), dFdy(vVP));
  vec3 n = vN;
  if (!(dot(n, n) > 1e-12)) n = dot(fn, fn) > 0.0 ? fn : vec3(0.0, 0.0, 1.0);  // normal degenerada (polos)
  n = normalize(n); vec3 v = normalize(-vVP);
  bool back = !gl_FrontFacing;
  if (back) n = -n;
  vec3 wn = vWN;
  if (!(dot(wn, wn) > 1e-12)) wn = vec3(0.0, 0.0, 1.0);
  wn = normalize(wn) * (back ? -1.0 : 1.0);
  vec3 base = uColor;
  if (back && uMode == 0) base = mix(base, vec3(0.95, 0.28, 0.33), 0.65);
  vec3 L1 = normalize(vec3(-0.45, 0.65, 0.62)); vec3 L2 = normalize(vec3(0.7, -0.15, 0.45)); vec3 L3 = normalize(vec3(0.0, -0.8, -0.3));
  float d1 = max(dot(n, L1), 0.0), d2 = max(dot(n, L2), 0.0), d3 = max(dot(n, L3), 0.0);
  float hemi = 0.5 + 0.5 * wn.z;
  vec3 amb = mix(vec3(0.13, 0.12, 0.14), vec3(0.30, 0.32, 0.38), hemi);
  vec3 col = base * (amb + d1 * vec3(0.92, 0.88, 0.82) + d2 * vec3(0.22, 0.27, 0.36) + d3 * vec3(0.10, 0.10, 0.12));
  vec3 H = normalize(L1 + v);
  float spec = pow(max(dot(n, H), 0.0), 60.0) * 0.30 + pow(max(dot(n, normalize(L2 + v)), 0.0), 20.0) * 0.05;
  float fres = pow(1.0 - max(dot(n, v), 0.0), 3.0);
  col += vec3(spec) + fres * vec3(0.16, 0.20, 0.30);
  col = mix(col, vec3(1.0, 0.45, 0.25), clamp(vMask, 0.0, 1.0) * 0.7);
  if (uWire > 0.0) {
    vec3 d = fwidth(vBary); vec3 a = smoothstep(vec3(0.0), d * 1.1, vBary);
    float e = 1.0 - min(min(a.x, a.y), a.z);
    col = mix(col, vec3(0.06, 0.07, 0.09), e * uWire);
  }
  col += uHover * vec3(0.05, 0.07, 0.12);
  col = col / (1.0 + col * 0.15);
  col = clamp(col, 0.0, 1.0);
  if (uMode == 1) { // fantasma translúcido
    float f = 0.35 + 0.65 * fres;
    frag = vec4(uColor * (0.55 + 0.6 * d1) + fres * 0.25, clamp(uAlpha * f + 0.08, 0.0, 1.0));
  } else if (uMode == 2) { // raio-x
    frag = vec4(col, uAlpha * (0.25 + 0.6 * fres));
  } else frag = vec4(col, uAlpha);
})";
static const char* kQuadVS = R"(#version 330 core
layout(location=0) in vec2 aP; out vec2 vUV;
void main(){ vUV = aP * 0.5 + 0.5; gl_Position = vec4(aP, 0.0, 1.0); })";
static const char* kBgFS = R"(#version 330 core
in vec2 vUV; uniform float uNeon; out vec4 frag;
void main(){
  vec3 top = vec3(0.105, 0.115, 0.14), bot = vec3(0.055, 0.06, 0.07);
  vec2 c = vUV - vec2(0.5, 0.62);
  float vig = 1.0 - dot(c, c) * 0.55;
  vec3 col = mix(bot, top, smoothstep(0.0, 1.0, vUV.y)) * vig;
  if (uNeon > 0.0) {  // brilho azul no alto à esquerda, violeta embaixo à direita (cores do ícone)
    vec2 a = vUV - vec2(0.08, 0.95), b = vUV - vec2(0.95, 0.04);
    col += vec3(0.165, 0.42, 1.0) * 0.085 * exp(-dot(a, a) * 3.2) * uNeon;
    col += vec3(0.69, 0.30, 1.0) * 0.075 * exp(-dot(b, b) * 3.2) * uNeon;
  }
  frag = vec4(col, 1.0);
})";
static const char* kGridVS = R"(#version 330 core
layout(location=0) in vec2 aP; uniform mat4 uVP; uniform vec3 uC; uniform float uExt; out vec3 vWP;
void main(){ vWP = vec3(uC.xy + aP * uExt, 0.0); gl_Position = uVP * vec4(vWP, 1.0); })";
static const char* kGridFS = R"(#version 330 core
in vec3 vWP; uniform vec3 uEye; uniform float uFade; uniform float uBase; out vec4 frag;
float gl1(vec2 p, float s){ vec2 c = p / s; vec2 g = abs(fract(c - 0.5) - 0.5) / max(fwidth(c), vec2(1e-6)); return 1.0 - min(min(g.x, g.y), 1.0); }
void main(){
  vec2 p = vWP.xy;
  vec2 fw = max(fwidth(p), vec2(1e-6));
  float lod = max(fw.x, fw.y) / uBase;
  float a = gl1(p, uBase) * 0.16 * (1.0 - smoothstep(0.12, 0.45, lod))
          + gl1(p, uBase * 10.0) * 0.30 * (1.0 - smoothstep(1.2, 4.5, lod))
          + gl1(p, uBase * 100.0) * 0.42;
  vec3 col = vec3(0.52, 0.57, 0.68);
  float ax = 1.0 - min(abs(p.y) / fw.y / 1.4, 1.0);
  float ay = 1.0 - min(abs(p.x) / fw.x / 1.4, 1.0);
  if (ax > 0.0) { col = mix(col, vec3(0.95, 0.33, 0.38), ax); a = max(a, ax * 0.85); }
  if (ay > 0.0) { col = mix(col, vec3(0.45, 0.82, 0.38), ay); a = max(a, ay * 0.85); }
  float d = length(vWP - uEye);
  float fade = 1.0 - smoothstep(uFade * 0.3, uFade, d);
  frag = vec4(col, a * fade);
})";
static const char* kLineVS = R"(#version 330 core
layout(location=0) in vec4 aClip; layout(location=1) in vec4 aCol; out vec4 vCol; uniform float uBias;
void main(){ vCol = aCol; gl_Position = aClip; gl_Position.z -= uBias * aClip.w; })";
static const char* kLineFS = R"(#version 330 core
in vec4 vCol; uniform float uAlpha; out vec4 frag; void main(){ frag = vec4(vCol.rgb, vCol.a * uAlpha); })";
static const char* kMaskVS = R"(#version 330 core
layout(location=0) in vec3 aPos; uniform mat4 uMVP; uniform mat4 uModel; void main(){ gl_Position = uMVP * uModel * vec4(aPos, 1.0); })";
static const char* kMaskFS = R"(#version 330 core
out vec4 frag; void main(){ frag = vec4(1.0); })";
static const char* kOutFS = R"(#version 330 core
in vec2 vUV; uniform sampler2D uMask; uniform vec2 uPx; uniform vec3 uCol; uniform float uW; out vec4 frag;
void main(){
  float c = texture(uMask, vUV).r;
  float m = 0.0;
  int R = int(ceil(uW));
  for (int y = -R; y <= R; ++y) for (int x = -R; x <= R; ++x) {
    float d = length(vec2(x, y)); if (d > uW + 0.5) continue;
    float s = texture(uMask, vUV + vec2(x, y) * uPx).r;
    m = max(m, s * clamp(uW + 0.5 - d, 0.0, 1.0));
  }
  float edge = m * (1.0 - c);
  float inner = c * 0.06;
  if (edge + inner <= 0.0) discard;
  frag = vec4(uCol, max(edge, inner));
})";
static const char* kShadowVS = R"(#version 330 core
layout(location=0) in vec2 aP; uniform mat4 uVP; uniform vec3 uC; uniform vec2 uR; out vec2 vL;
void main(){ vL = aP; gl_Position = uVP * vec4(uC + vec3(aP * uR, 0.0), 1.0); })";
static const char* kShadowFS = R"(#version 330 core
in vec2 vL; uniform float uA; out vec4 frag;
void main(){ float d = length(vL); float a = (1.0 - smoothstep(0.25, 1.0, d)) * uA; frag = vec4(0.0, 0.0, 0.0, a); })";

static std::unique_ptr<QOpenGLShaderProgram> prog(const char* vs, const char* fs, QString& log) {
  auto p = std::make_unique<QOpenGLShaderProgram>();
  if (!p->addShaderFromSourceCode(QOpenGLShader::Vertex, vs) || !p->addShaderFromSourceCode(QOpenGLShader::Fragment, fs) || !p->link()) {
    log += p->log();
    return nullptr;
  }
  return p;
}

bool Renderer::init() {
  initializeOpenGLFunctions();
  info_ = QString("%1 | %2").arg((const char*)glGetString(GL_RENDERER), (const char*)glGetString(GL_VERSION));
  QString log;
  meshP_ = prog(kMeshVS, kMeshFS, log);
  gridP_ = prog(kGridVS, kGridFS, log);
  bgP_ = prog(kQuadVS, kBgFS, log);
  lineP_ = prog(kLineVS, kLineFS, log);
  maskP_ = prog(kMaskVS, kMaskFS, log);
  outP_ = prog(kQuadVS, kOutFS, log);
  shadowP_ = prog(kShadowVS, kShadowFS, log);
  ok_ = meshP_ && gridP_ && bgP_ && lineP_ && maskP_ && outP_ && shadowP_;
  if (!ok_) { info_ += "\n" + log; qWarning("shader: %s", qPrintable(log)); return false; }
  float q[] = {-1, -1, 1, -1, -1, 1, 1, 1};
  glGenVertexArrays(1, &quadVao_);
  glGenBuffers(1, &quadVbo_);
  glBindVertexArray(quadVao_);
  glBindBuffer(GL_ARRAY_BUFFER, quadVbo_);
  glBufferData(GL_ARRAY_BUFFER, sizeof q, q, GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  glGenVertexArrays(1, &lineVao_);
  glGenBuffers(1, &lineVbo_);
  glBindVertexArray(lineVao_);
  glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 32, nullptr);
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 32, (void*)16);
  glBindVertexArray(0);
  return true;
}

void Renderer::resize(int pw, int ph) { pw_ = std::max(1, pw); ph_ = std::max(1, ph); }

void Renderer::upload(GpuMesh& g, const Mesh& m) {
  size_t nt = m.triCount(), nv = m.V.size();
  // adjacência vértice -> triângulos (CSR)
  g.vfStart.assign(nv + 1, 0);
  for (auto v : m.F) g.vfStart[v + 1]++;
  for (size_t i = 0; i < nv; ++i) g.vfStart[i + 1] += g.vfStart[i];
  g.vfList.resize(m.F.size());
  std::vector<uint32_t> fill(g.vfStart.begin(), g.vfStart.end() - 1);
  for (size_t t = 0; t < nt; ++t)
    for (int k = 0; k < 3; ++k) g.vfList[fill[m.F[3 * t + k]]++] = (uint32_t)t;
  g.nverts = nv;
  g.data.resize(nt * 18);
  std::vector<vec3> fn(nt);
  parallelFor(nt, [&](size_t b, size_t e) {
    for (size_t t = b; t < e; ++t) {
      const vec3 &a = m.v(t, 0), &bb = m.v(t, 1), &c = m.v(t, 2);
      fn[t] = glm::cross(bb - a, c - a);  // ponderada por área
    }
  });
  const float cosC = std::cos(glm::radians(32.0f));
  parallelFor(nt, [&](size_t b, size_t e) {
    for (size_t t = b; t < e; ++t) {
      vec3 nt0 = fn[t];
      float l0 = glm::length(nt0);
      vec3 u0 = l0 > 0 ? nt0 / l0 : vec3(0, 0, 1);
      for (int k = 0; k < 3; ++k) {
        uint32_t v = m.F[3 * t + k];
        vec3 acc(0);
        for (uint32_t j = g.vfStart[v]; j < g.vfStart[v + 1]; ++j) {
          vec3 f = fn[g.vfList[j]];
          float l = glm::length(f);
          if (l <= 0) continue;
          if (glm::dot(f / l, u0) >= cosC) acc += f;
        }
        float la = glm::length(acc);
        vec3 n = la > 0 ? acc / la : u0;
        float* d = &g.data[(t * 3 + k) * 6];
        const vec3& p = m.V[v];
        d[0] = p.x; d[1] = p.y; d[2] = p.z; d[3] = n.x; d[4] = n.y; d[5] = n.z;
      }
    }
  });
  if (!g.vao) { glGenVertexArrays(1, &g.vao); glGenBuffers(1, &g.vbo); }
  glBindVertexArray(g.vao);
  glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
  glBufferData(GL_ARRAY_BUFFER, g.data.size() * 4, g.data.data(), GL_DYNAMIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 24, nullptr);
  glEnableVertexAttribArray(1);
  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 24, (void*)12);
  glDisableVertexAttribArray(2);
  glBindVertexArray(0);
  g.hasMask = false;
  g.verts = int(nt * 3);
}

void Renderer::updateTris(GpuMesh& g, const Mesh& m, const std::vector<uint32_t>& tris) {
  if (tris.empty()) return;
  if (m.V.size() != g.nverts || size_t(g.verts) != m.triCount() * 3) { upload(g, m); return; }
  const float cosC = std::cos(glm::radians(32.0f));
  auto fnorm = [&](uint32_t t) { return glm::cross(m.v(t, 1) - m.v(t, 0), m.v(t, 2) - m.v(t, 0)); };
  parallelFor(tris.size(), [&](size_t b, size_t e) {
    for (size_t i = b; i < e; ++i) {
      uint32_t t = tris[i];
      vec3 f0 = fnorm(t);
      float l0 = glm::length(f0);
      vec3 u0 = l0 > 0 ? f0 / l0 : vec3(0, 0, 1);
      for (int k = 0; k < 3; ++k) {
        uint32_t v = m.F[3 * t + k];
        vec3 acc(0);
        for (uint32_t j = g.vfStart[v]; j < g.vfStart[v + 1]; ++j) {
          vec3 f = fnorm(g.vfList[j]);
          float l = glm::length(f);
          if (l > 0 && glm::dot(f / l, u0) >= cosC) acc += f;
        }
        float la = glm::length(acc);
        vec3 n = la > 0 ? acc / la : u0;
        float* d = &g.data[(size_t(t) * 3 + k) * 6];
        const vec3& p = m.V[v];
        d[0] = p.x; d[1] = p.y; d[2] = p.z; d[3] = n.x; d[4] = n.y; d[5] = n.z;
      }
    }
  }, 256);
  uint32_t lo = *std::min_element(tris.begin(), tris.end()), hi = *std::max_element(tris.begin(), tris.end());
  glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
  glBufferSubData(GL_ARRAY_BUFFER, size_t(lo) * 72, size_t(hi - lo + 1) * 72, &g.data[size_t(lo) * 18]);
}

void Renderer::uploadMask(GpuMesh& g, const Mesh& m, const std::vector<float>& vm) {
  std::vector<float> c(m.F.size());
  for (size_t i = 0; i < m.F.size(); ++i) c[i] = m.F[i] < vm.size() ? vm[m.F[i]] : 0.0f;
  if (!g.mbo) glGenBuffers(1, &g.mbo);
  glBindVertexArray(g.vao);
  glBindBuffer(GL_ARRAY_BUFFER, g.mbo);
  glBufferData(GL_ARRAY_BUFFER, c.size() * 4, c.data(), GL_DYNAMIC_DRAW);
  glEnableVertexAttribArray(2);
  glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, 4, nullptr);
  glBindVertexArray(0);
  g.hasMask = true;
}
void Renderer::clearMask(GpuMesh& g) {
  if (!g.hasMask) return;
  glBindVertexArray(g.vao);
  glDisableVertexAttribArray(2);
  glBindVertexArray(0);
  g.hasMask = false;
}

void Renderer::release(GpuMesh& g) {
  if (g.vao) glDeleteVertexArrays(1, &g.vao);
  if (g.vbo) glDeleteBuffers(1, &g.vbo);
  if (g.mbo) glDeleteBuffers(1, &g.mbo);
  g = GpuMesh();
}

void Renderer::beginFrame(const Camera& cam, unsigned fbo) {
  cam_ = cam;
  vp_ = cam.viewProj();
  defFbo_ = fbo;
  glViewport(0, 0, pw_, ph_);
  glClearColor(0.07f, 0.075f, 0.09f, 1);
  glClearDepthf(1);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  lineData_.clear();
}

void Renderer::drawQuad() {
  glBindVertexArray(quadVao_);
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
  glBindVertexArray(0);
}

void Renderer::drawBackground() {
  glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  bgP_->bind();
  bgP_->setUniformValue("uNeon", neonBg ? 1.0f : 0.0f);
  drawQuad();
  glDepthMask(GL_TRUE);
}

void Renderer::drawShadow(const AABB& b) {
  if (!b.valid() || b.lo.z > b.size().z * 0.6f + 1.0f) return;  // só perto do chão
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  shadowP_->bind();
  shadowP_->setUniformValue("uVP", QMatrix4x4(&vp_[0][0]).transposed());
  vec3 c = b.center();
  shadowP_->setUniformValue("uC", QVector3D(c.x, c.y, 0.01f));
  shadowP_->setUniformValue("uR", QVector2D(b.size().x * 0.75f + 2, b.size().y * 0.75f + 2));
  shadowP_->setUniformValue("uA", 0.38f);
  drawQuad();
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
}

static QMatrix4x4 qm(const mat4& m) { return QMatrix4x4(&m[0][0]).transposed(); }

static void setModel(QOpenGLShaderProgram* p, const mat4* model) {
  mat4 m = model ? *model : mat4(1);
  p->setUniformValue("uModel", QMatrix4x4(&m[0][0]).transposed());
  mat3 n = glm::transpose(glm::inverse(mat3(m)));
  QMatrix3x3 q;
  for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) q(r, c) = n[c][r];
  p->setUniformValue("uNrm", q);
}

void Renderer::drawMesh(const GpuMesh& g, const QColor& c, ShadeMode mode, float hover, float alpha, const mat4* model) {
  if (!g.verts) return;
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LEQUAL);
  glDisable(GL_CULL_FACE);
  bool xray = mode == ShadeMode::XRay;
  if (xray || alpha < 1) { glEnable(GL_BLEND); glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE); }
  meshP_->bind();
  meshP_->setUniformValue("uMVP", qm(vp_));
  meshP_->setUniformValue("uView", qm(cam_.view()));
  meshP_->setUniformValue("uColor", QVector3D(c.redF(), c.greenF(), c.blueF()));
  meshP_->setUniformValue("uAlpha", alpha);
  meshP_->setUniformValue("uMode", xray ? 2 : 0);
  meshP_->setUniformValue("uWire", mode == ShadeMode::SolidWire ? 0.55f : 0.0f);
  meshP_->setUniformValue("uHover", hover);
  setModel(meshP_.get(), model);
  glBindVertexArray(g.vao);
  if (!g.hasMask) glVertexAttrib1f(2, 0.0f);
  glDrawArrays(GL_TRIANGLES, 0, g.verts);
  glBindVertexArray(0);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
}

void Renderer::drawGhost(const GpuMesh& g, const QColor& c, float alpha, bool depthTest, const mat4* model) {
  if (!g.verts) return;
  if (depthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_FALSE);
  glDisable(GL_CULL_FACE);
  meshP_->bind();
  meshP_->setUniformValue("uMVP", qm(vp_));
  meshP_->setUniformValue("uView", qm(cam_.view()));
  meshP_->setUniformValue("uColor", QVector3D(c.redF(), c.greenF(), c.blueF()));
  meshP_->setUniformValue("uAlpha", alpha);
  meshP_->setUniformValue("uMode", 1);
  meshP_->setUniformValue("uWire", 0.0f);
  meshP_->setUniformValue("uHover", 0.0f);
  setModel(meshP_.get(), model);
  glBindVertexArray(g.vao);
  glVertexAttrib1f(2, 0.0f);
  glDrawArrays(GL_TRIANGLES, 0, g.verts);
  glBindVertexArray(0);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glEnable(GL_DEPTH_TEST);
}

void Renderer::drawGrid(float extent) {
  glEnable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  gridP_->bind();
  gridP_->setUniformValue("uVP", qm(vp_));
  vec3 t = cam_.target();
  float base = 1.0f;
  if (extent > 4000) base = 10.0f;
  gridP_->setUniformValue("uC", QVector3D(std::round(t.x / (base * 100)) * base * 100, std::round(t.y / (base * 100)) * base * 100, 0));
  gridP_->setUniformValue("uExt", extent);
  gridP_->setUniformValue("uEye", QVector3D(cam_.eye.x, cam_.eye.y, cam_.eye.z));
  gridP_->setUniformValue("uFade", extent * 0.9f);
  gridP_->setUniformValue("uBase", base);
  drawQuad();
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
}

void Renderer::ensureMaskFbo() {
  if (maskFbo_ && mw_ == pw_ && mh_ == ph_) return;
  if (maskFbo_) { glDeleteFramebuffers(1, &maskFbo_); glDeleteTextures(1, &maskTex_); glDeleteRenderbuffers(1, &maskDepth_); }
  glGenFramebuffers(1, &maskFbo_);
  glGenTextures(1, &maskTex_);
  glBindTexture(GL_TEXTURE_2D, maskTex_);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, pw_, ph_, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glGenRenderbuffers(1, &maskDepth_);
  glBindRenderbuffer(GL_RENDERBUFFER, maskDepth_);
  glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, pw_, ph_);
  glBindFramebuffer(GL_FRAMEBUFFER, maskFbo_);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, maskTex_, 0);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, maskDepth_);
  mw_ = pw_; mh_ = ph_;
}

void Renderer::beginOutlineMask() {
  ensureMaskFbo();
  glBindFramebuffer(GL_FRAMEBUFFER, maskFbo_);
  glViewport(0, 0, pw_, ph_);
  glClearColor(0, 0, 0, 0);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glDisable(GL_DEPTH_TEST);
  maskP_->bind();
  maskP_->setUniformValue("uMVP", qm(vp_));
}
void Renderer::drawMaskMesh(const GpuMesh& g, const mat4* model) {
  mat4 m = model ? *model : mat4(1);
  maskP_->setUniformValue("uModel", QMatrix4x4(&m[0][0]).transposed());
  glBindVertexArray(g.vao);
  glDrawArrays(GL_TRIANGLES, 0, g.verts);
  glBindVertexArray(0);
}
void Renderer::endOutlineMask(const QColor& c, float w) {
  glBindFramebuffer(GL_FRAMEBUFFER, defFbo_);
  glViewport(0, 0, pw_, ph_);
  glDisable(GL_DEPTH_TEST);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  outP_->bind();
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, maskTex_);
  outP_->setUniformValue("uMask", 0);
  outP_->setUniformValue("uPx", QVector2D(1.0f / pw_, 1.0f / ph_));
  outP_->setUniformValue("uCol", QVector3D(c.redF(), c.greenF(), c.blueF()));
  outP_->setUniformValue("uW", w * dpr);
  drawQuad();
  glDisable(GL_BLEND);
  glEnable(GL_DEPTH_TEST);
}

void Renderer::line(const vec3& a, const vec3& b, const QColor& c, float wpx) {
  glm::vec4 ca = vp_ * glm::vec4(a, 1), cb = vp_ * glm::vec4(b, 1);
  const float nearW = 1e-4f;
  // recorta no plano próximo
  if (ca.w < nearW && cb.w < nearW) return;
  if (ca.w < nearW) ca = glm::mix(cb, ca, (cb.w - nearW) / (cb.w - ca.w));
  if (cb.w < nearW) cb = glm::mix(ca, cb, (ca.w - nearW) / (ca.w - cb.w));
  vec2 sa = vec2(ca) / ca.w * vec2(pw_, ph_) * 0.5f, sb = vec2(cb) / cb.w * vec2(pw_, ph_) * 0.5f;
  vec2 d = sb - sa;
  float l = glm::length(d);
  if (l < 1e-6f) d = vec2(1, 0); else d /= l;
  vec2 n = vec2(-d.y, d.x) * (wpx * dpr * 0.5f);
  vec2 ext = d * (wpx * dpr * 0.5f);
  auto off = [&](glm::vec4 c, vec2 o) { return glm::vec4(c.x + o.x / (pw_ * 0.5f) * c.w, c.y + o.y / (ph_ * 0.5f) * c.w, c.z, c.w); };
  glm::vec4 v[4] = {off(ca, n - ext), off(ca, -n - ext), off(cb, n + ext), off(cb, -n + ext)};
  int idx[6] = {0, 1, 2, 2, 1, 3};
  float col[4] = {(float)c.redF(), (float)c.greenF(), (float)c.blueF(), (float)c.alphaF()};
  for (int i : idx) {
    lineData_.insert(lineData_.end(), {v[i].x, v[i].y, v[i].z, v[i].w});
    lineData_.insert(lineData_.end(), col, col + 4);
  }
}
void Renderer::polyline(const std::vector<vec3>& p, const QColor& c, float w, bool closed) {
  for (size_t i = 0; i + 1 < p.size(); ++i) line(p[i], p[i + 1], c, w);
  if (closed && p.size() > 2) line(p.back(), p[0], c, w);
}
void Renderer::flushLines(bool depthTest, float alphaMul, bool keep) {
  if (lineData_.empty()) return;
  if (depthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
  glDepthMask(GL_FALSE);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  lineP_->bind();
  lineP_->setUniformValue("uBias", depthTest ? 0.0006f : 0.0f);
  lineP_->setUniformValue("uAlpha", alphaMul);
  glBindVertexArray(lineVao_);
  glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
  glBufferData(GL_ARRAY_BUFFER, lineData_.size() * 4, lineData_.data(), GL_STREAM_DRAW);
  glDrawArrays(GL_TRIANGLES, 0, GLsizei(lineData_.size() / 8));
  glBindVertexArray(0);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glEnable(GL_DEPTH_TEST);
  if (!keep) lineData_.clear();
}

void Renderer::resetState() {
  glBindVertexArray(0);
  glUseProgram(0);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glDepthMask(GL_TRUE);
  glBindFramebuffer(GL_FRAMEBUFFER, defFbo_);
}
