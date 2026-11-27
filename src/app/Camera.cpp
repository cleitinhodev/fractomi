#include "Camera.h"
#include <algorithm>
#include <cmath>

using namespace r3d;
static float rad(float d) { return d * 0.017453292f; }

vec3 Camera::forward() const {
  float cy = std::cos(rad(yaw)), sy = std::sin(rad(yaw)), cp = std::cos(rad(pitch)), sp = std::sin(rad(pitch));
  return vec3(sy * cp, cy * cp, sp);
}
vec3 Camera::right() const { return glm::normalize(vec3(std::cos(rad(yaw)), -std::sin(rad(yaw)), 0)); }
vec3 Camera::up() const { return glm::cross(right(), forward()); }

void Camera::lookAt(const vec3& t, const vec3& from) {
  eye = from;
  vec3 d = t - from;
  dist = std::max(glm::length(d), 1e-3f);
  d /= dist;
  pitch = std::asin(std::clamp(d.z, -1.0f, 1.0f)) / 0.017453292f;
  yaw = std::atan2(d.x, d.y) / 0.017453292f;
}
void Camera::setTargetDist(const vec3& t, float d) { dist = d; eye = t - forward() * d; }

mat4 Camera::view() const { return glm::lookAt(eye, eye + forward(), up()); }
float Camera::nearPlane() const { return ortho ? -sceneRadius * 20 : std::max(0.05f, std::min(dist * 0.01f, sceneRadius * 0.005f)); }
float Camera::farPlane() const { return ortho ? sceneRadius * 20 : std::max(dist * 20.0f, sceneRadius * 30.0f); }
mat4 Camera::proj(float n, float f) const {
  float a = float(w) / std::max(1, h);
  if (n < 0) n = nearPlane();
  if (f < 0) f = farPlane();
  if (ortho) {
    float hh = dist * std::tan(rad(fovY * 0.5f));
    return glm::ortho(-hh * a, hh * a, -hh, hh, -sceneRadius * 40 - dist, sceneRadius * 40 + dist);
  }
  return glm::perspective(rad(fovY), a, n, f);
}

void Camera::ray(float px, float py, vec3& o, vec3& d) const {
  float nx = 2 * px / w - 1, ny = 1 - 2 * py / h;
  float a = float(w) / std::max(1, h);
  float th = std::tan(rad(fovY * 0.5f));
  if (ortho) {
    float hh = dist * th;
    o = eye + right() * (nx * hh * a) + up() * (ny * hh) - forward() * (sceneRadius * 20);
    d = forward();
  } else {
    o = eye;
    d = glm::normalize(forward() + right() * (nx * th * a) + up() * (ny * th));
  }
}

bool Camera::project(const vec3& p, float& sx, float& sy, float* depth) const {
  glm::vec4 c = viewProj() * glm::vec4(p, 1);
  if (c.w <= 1e-6f) return false;
  vec3 n = vec3(c) / c.w;
  sx = (n.x * 0.5f + 0.5f) * w;
  sy = (0.5f - n.y * 0.5f) * h;
  if (depth) *depth = ortho ? glm::dot(p - eye, forward()) : c.w;
  return true;
}

float Camera::pixelSize(const vec3& at) const {
  float z = ortho ? dist : std::max(glm::dot(at - eye, forward()), 1e-3f);
  return 2 * z * std::tan(rad(fovY * 0.5f)) / std::max(1, h);
}

void Camera::orbit(float dyaw, float dpitch, const vec3& pivot) {
  float np = std::clamp(pitch + dpitch, -89.5f, 89.5f);
  dpitch = np - pitch;
  // gira o olho em torno do pivô: primeiro em Z (guinada), depois no eixo "direita" (arfagem)
  vec3 rel = eye - pivot;
  mat4 Ry = glm::rotate(mat4(1), rad(-dyaw), vec3(0, 0, 1));
  rel = vec3(Ry * glm::vec4(rel, 0));
  yaw += dyaw;
  vec3 r = right();
  mat4 Rp = glm::rotate(mat4(1), rad(dpitch), r);
  rel = vec3(Rp * glm::vec4(rel, 0));
  pitch = np;
  eye = pivot + rel;
  yaw = std::fmod(yaw, 360.0f);
}

void Camera::pan(float dx, float dy, const vec3& at) {
  float s = pixelSize(at);
  eye += -right() * (dx * s) + up() * (dy * s);
}

void Camera::zoom(float factor, float px, float py, const vec3* hit) {
  // factor < 1 aproxima
  vec3 o, d;
  ray(px, py, o, d);
  if (ortho) {
    // move o olho na direção do cursor para manter o ponto sob o mouse
    vec3 p0 = hit ? *hit : target();
    float s0 = pixelSize(p0);
    float nx = px - w * 0.5f, ny = py - h * 0.5f;
    dist *= factor;
    float s1 = pixelSize(p0);
    eye += right() * (nx * (s0 - s1)) - up() * (ny * (s0 - s1));
    return;
  }
  float depth = hit ? glm::dot(*hit - eye, forward()) : dist;
  depth = std::max(depth, nearPlane() * 4);
  float move = depth * (1 - factor);
  vec3 dir = hit ? glm::normalize(*hit - eye) : d;
  float along = move / std::max(glm::dot(dir, forward()), 0.2f);
  eye += dir * along;
  dist = std::max(dist * factor, nearPlane() * 2);
  if (hit) dist = std::max(glm::dot(*hit - eye, forward()), nearPlane() * 2);
}

static float lerpAngle(float a, float b, float t) {
  float d = std::fmod(b - a + 540.0f, 360.0f) - 180.0f;
  return a + d * t;
}
Camera lerpCamera(const Camera& a, const Camera& b, float t) {
  Camera c = b;
  // interpola o alvo e a distância, não o olho (arco suave)
  vec3 ta = a.target(), tb = b.target();
  c.yaw = lerpAngle(a.yaw, b.yaw, t);
  c.pitch = a.pitch + (b.pitch - a.pitch) * t;
  float da = std::log(std::max(a.dist, 1e-3f)), db = std::log(std::max(b.dist, 1e-3f));
  c.dist = std::exp(da + (db - da) * t);
  c.setTargetDist(ta + (tb - ta) * t, c.dist);
  return c;
}
