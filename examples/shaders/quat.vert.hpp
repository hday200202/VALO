#pragma once

#include <render/ShaderRegistry.hpp>

namespace qd {

using namespace valo;

struct QuatVertex   { Vec3f pos; Vec3f normal; Vec3f color; };
struct QuatUniforms { Mat4f mvp; Mat4f rot; Vec3f tint; float pad0; };   // rot turns normals: rotation only, no scale
struct QuatVaryings { Vec3f normal; Vec3f color; };

inline void quatVS(const QuatVertex& in, const QuatUniforms& u, QuatVaryings& out) {
    out.normal    = (u.rot * Vec4f(in.normal, 0.f)).xyz;
    out.color     = in.color * u.tint;
    valo_Position = u.mvp * Vec4f(in.pos, 1.f);
}

VALO_VERTEX_SHADER(quatVS)

} // namespace qd
