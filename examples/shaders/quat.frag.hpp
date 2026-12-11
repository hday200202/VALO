#pragma once

#include "quat.vert.hpp"

#include <algorithm>

namespace qd {

constexpr Vec3f LIGHT_DIR = { 0.3995f, 0.7990f, 0.4494f };

inline void quatFS(const QuatVaryings& in, const QuatUniforms&) {
    const Vec3f n    = in.normal.normalized();
    const float diff = std::max(n.dot(LIGHT_DIR), 0.f);
    const float rim  = 0.15f * std::max(-n.y, 0.f);    // a little fill from below
    const Vec3f c    = in.color * (0.3f + 0.7f * diff + rim);

    valo_FragColor = Color(c.x, c.y, c.z, 1.f);
}

VALO_FRAGMENT_SHADER(quatFS)

} // namespace qd
