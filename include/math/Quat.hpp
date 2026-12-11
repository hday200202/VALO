#pragma once

#include "Vec.hpp"
#include "Mat.hpp"

namespace valo {

template <typename T> struct Quat {
    VALO_SWIZZLE_BEGIN
    union {
        struct { T x, y, z, w; };
        struct { Vec3<T> xyz; T _sw; };
    };
    VALO_SWIZZLE_END

    constexpr Quat() : x(T(0)), y(T(0)), z(T(0)), w(T(1)) {}
    constexpr Quat(const T x, const T y, const T z, const T w) : x(x), y(y), z(z), w(w) {}
    constexpr Quat(const Vec3<T>& xyz, const T w) : x(xyz.x), y(xyz.y), z(xyz.z), w(w) {}

    static constexpr Quat identity() { return Quat(); }

    constexpr Quat operator*(const Quat& q) const { return Quat(w*q.xyz + q.w*xyz + xyz.cross(q.xyz), w*q.w - xyz.dot(q.xyz)); }
    constexpr Quat conj() const { return Quat(-x, -y, -z, w); }

    constexpr T dot(const Quat& q) const { return x*q.x + y*q.y + z*q.z + w*q.w; }
    constexpr T lengthSq() const { return dot(*this); }
    T length() const { return std::sqrt(lengthSq()); }

    Quat normalized() const { const T l = length(); return Quat(x/l, y/l, z/l, w/l); }
    constexpr Quat inverse() const { const T l = lengthSq(); return Quat(-x/l, -y/l, -z/l, w/l); }

    static Quat fromAxisAngle(const Vec3<T>& axis, const T rads) {
        return Quat(axis.normalized() * std::sin(rads / 2), std::cos(rads / 2));
    }

    constexpr Vec3<T> operator*(const Vec3<T>& v) const {
        const Vec3<T> t = xyz.cross(v) * T(2);
        return v + t * w + xyz.cross(t);
    }

    Mat4<T> toMat4() const {
        const T xx = x*x, yy = y*y, zz = z*z;
        const T xy = x*y, xz = x*z, yz = y*z;
        const T wx = w*x, wy = w*y, wz = w*z;

        return {{
            {1 - 2*(yy+zz),     2*(xy+wz),     2*(xz-wy),             0},
            {    2*(xy-wz), 1 - 2*(xx+zz),     2*(yz+wx),             0},
            {    2*(xz+wy),     2*(yz-wx), 1 - 2*(xx+yy),             0},
            {            0,             0,             0,             1}
        }};
    }

    static Quat nlerp(const Quat& a, Quat b, const T t) {
        if (a.dot(b) < T(0)) b = Quat(-b.x, -b.y, -b.z, -b.w);
        return Quat(
            a.x + (b.x - a.x) * t,
            a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t,
            a.w + (b.w - a.w) * t
        ).normalized();
    }

    static Quat slerp(const Quat& a, Quat b, const T t) {
        T c = a.dot(b);
        if (c < T(0)) { b = Quat(-b.x, -b.y, -b.z, -b.w); c = -c; }
        if (c > T(0.9995)) return nlerp(a, b, t);

        const T om  = std::acos(c);
        const T s   = std::sin(om);
        const T wa  = std::sin((1 - t) * om) / s;
        const T wb  = std::sin(t * om) / s;

        return Quat(a.x*wa + b.x*wb, a.y*wa + b.y*wb, a.z*wa + b.z*wb, a.w*wa + b.w*wb);
    }
};

using Quatf = Quat<float>;
using Quatd = Quat<double>;

static_assert(
    sizeof(Quatf) == sizeof(float) * 4,
    "Quat: unexpected padding"
);

} // namespace valo