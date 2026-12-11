#pragma once

#include "Vec.hpp"

/* ========================================================================= */
/* ====================== ALL MATRICES ARE COL MAJOR ======================= */
/* ========================================================================= */

namespace valo {

/* ========================================================================= //
    Mat2
// ========================================================================= */
template <typename T> struct Mat2 {
    Vec2<T> cols[2] = { 
        {1, 0}, 
        {0, 1} 
    };

    static constexpr Mat2 identity() { return Mat2(); }

    constexpr Mat2 transpose() const {
        return {{
            {cols[0].x, cols[1].x},
            {cols[0].y, cols[1].y}
        }};
    }

    constexpr T determinant() const {
        return (cols[0].x*cols[1].y) - (cols[0].y*cols[1].x);
    }

    constexpr Mat2 inverse() const {
        T det = determinant();
        if (det == T(0)) return identity();

        T a = cols[0].x, b = cols[0].y;
        T c = cols[1].x, d = cols[1].y;

        return {{ {d / det, -b / det}, {-c / det, a / det} }};
    }

    constexpr Vec2<T> operator*(const Vec2<T>& v) const {
        return cols[0] * v.x + cols[1] * v.y;
    }

    constexpr Mat2 operator*(const Mat2& m) const {
        return {{ (*this) * m.cols[0], (*this) * m.cols[1] }};
    }

    // a column, so m[c][r] reads as it does in GLSL
    constexpr Vec2<T>& operator[](const std::size_t c) { return cols[c]; }
    constexpr const Vec2<T>& operator[](const std::size_t c) const { return cols[c]; }

    constexpr bool operator==(const Mat2& m) const { return cols[0] == m.cols[0] && cols[1] == m.cols[1]; }
    constexpr bool operator!=(const Mat2& m) const { return !(*this == m); }

    static Mat2 rotation(const T rads) {
        const T c = std::cos(rads);
        const T s = std::sin(rads);

        return {{
            { c, s},
            {-s, c}
        }};
    }

    static constexpr Mat2 scale(const Vec2<T>& s) {
        return {{
            {s.x, 0},
            {0, s.y}
        }};
    }
};

using Mat2f = Mat2<float>;
using Mat2d = Mat2<double>;
using Mat2i = Mat2<int32_t>;
using Mat2u = Mat2<uint32_t>;

static_assert(
    sizeof(Mat2f) == sizeof(float) * 4,
    "Mat2: Unexpected Padding"
);

// printed by rows, so it reads like the maths: [a, c; b, d]
template <typename T> std::ostream& operator<<(std::ostream& os, const Mat2<T>& m)
{ return os << "[" << m.cols[0].x << ", " << m.cols[1].x << "; " << m.cols[0].y << ", " << m.cols[1].y << "]"; }



/* ========================================================================= //
    Mat3
// ========================================================================= */
template <typename T> struct Mat3 {
    Vec3<T> cols[3] = { 
        {1, 0, 0}, 
        {0, 1, 0}, 
        {0, 0, 1} 
    };

    static constexpr Mat3 identity() { return Mat3(); }

    constexpr Mat3 transpose() const {
        return {{
            {cols[0].x, cols[1].x, cols[2].x},
            {cols[0].y, cols[1].y, cols[2].y},
            {cols[0].z, cols[1].z, cols[2].z}
        }};
    }

    // the scalar triple product of the columns
    constexpr T determinant() const {
        return cols[0].dot(cols[1].cross(cols[2]));
    }

    /*
        The inverse's rows are c1 x c2, c2 x c0 and c0 x c1 over the determinant:
        each is perpendicular to two columns and dots with the third to give det,
        so row i picks out column i alone.
    */
    constexpr Mat3 inverse() const {
        const Vec3<T> r0 = cols[1].cross(cols[2]);
        const Vec3<T> r1 = cols[2].cross(cols[0]);
        const Vec3<T> r2 = cols[0].cross(cols[1]);

        const T det = cols[0].dot(r0);
        if (det == T(0)) return identity();

        return Mat3{{ r0 / det, r1 / det, r2 / det }}.transpose();
    }

    constexpr Vec3<T> operator*(const Vec3<T>& v) const {
        return cols[0] * v.x + cols[1] * v.y + cols[2] * v.z;
    }

    constexpr Mat3 operator*(const Mat3& m) const {
        return {{ (*this) * m.cols[0], (*this) * m.cols[1], (*this) * m.cols[2] }};
    }

    // a column, so m[c][r] reads as it does in GLSL
    constexpr Vec3<T>& operator[](const std::size_t c) { return cols[c]; }
    constexpr const Vec3<T>& operator[](const std::size_t c) const { return cols[c]; }

    constexpr bool operator==(const Mat3& m) const { return cols[0] == m.cols[0] && cols[1] == m.cols[1] && cols[2] == m.cols[2]; }
    constexpr bool operator!=(const Mat3& m) const { return !(*this == m); }

    // Rodrigues' formula: rads counter-clockwise looking down the axis, which need not be unit length
    static Mat3 rotation(const Vec3<T>& axis, const T rads) {
        const Vec3<T> n = axis.normalized();
        const T c = std::cos(rads);
        const T s = std::sin(rads);
        const T t = 1 - c;

        return {{
            {t*n.x*n.x + c,     t*n.x*n.y + s*n.z, t*n.x*n.z - s*n.y},
            {t*n.x*n.y - s*n.z, t*n.y*n.y + c,     t*n.y*n.z + s*n.x},
            {t*n.x*n.z + s*n.y, t*n.y*n.z - s*n.x, t*n.z*n.z + c    }
        }};
    }

    static constexpr Mat3 scale(const Vec3<T>& s) {
        return {{
            {s.x, 0, 0},
            {0, s.y, 0},
            {0, 0, s.z}
        }};
    }
};

using Mat3f = Mat3<float>;
using Mat3d = Mat3<double>;
using Mat3i = Mat3<int32_t>;
using Mat3u = Mat3<uint32_t>;

static_assert(
    sizeof(Mat3f) == sizeof(float) * 9,
    "Mat3: Unexpected Padding"
);

// printed by rows, so it reads like the maths
template <typename T> std::ostream& operator<<(std::ostream& os, const Mat3<T>& m) {
    return os << "[" << m.cols[0].x << ", " << m.cols[1].x << ", " << m.cols[2].x
              << "; " << m.cols[0].y << ", " << m.cols[1].y << ", " << m.cols[2].y
              << "; " << m.cols[0].z << ", " << m.cols[1].z << ", " << m.cols[2].z << "]";
}



/* ========================================================================= //
    Mat4
// ========================================================================= */
template <typename T> struct Mat4 {
    Vec4<T> cols[4] = {
        {1, 0, 0, 0}, 
        {0, 1, 0, 0}, 
        {0, 0, 1, 0}, 
        {0, 0, 0, 1} 
    };

    static constexpr Mat4 identity() { return Mat4(); }


    static Mat4 lookAt(
        const Vec3<T>& eye, 
        const Vec3<T>& target, 
        const Vec3<T>& up
    ) {
        Vec3<T> f = (target - eye).normalized();
        Vec3<T> r = f.cross(up).normalized();
        Vec3<T> u = r.cross(f);

        return {{
            {        r.x,         u.x,        -f.x,   0},
            {        r.y,         u.y,        -f.y,   0},
            {        r.z,         u.z,        -f.z,   0},
            {-r.dot(eye), -u.dot(eye),  f.dot(eye),   1},
        }};
    }


    static constexpr Mat4 translation(const Vec3<T>& t) {
        return {{
            {  1,   0,   0,   0},
            {  0,   1,   0,   0},
            {  0,   0,   1,   0},
            {t.x, t.y, t.z,   1},
        }};
    }


    Mat4& setTranslation(const Vec3<T>& t) { cols[3] = { t, T(1) }; return *this; }
    Vec3<T> getTranslation() const { return cols[3].xyz; }


    static constexpr Mat4 scale(const Vec3<T>& s) {
        return {{
            {s.x,   0,   0,   0},
            {  0, s.y,   0,   0},
            {  0,   0, s.z,   0},
            {  0,   0,   0,   1},
        }};
    }


    static Mat4 rotationX(const T rads) {
        T c = std::cos(rads);
        T s = std::sin(rads);

        return {{
            { 1,  0,  0,  0},
            { 0,  c,  s,  0},
            { 0, -s,  c,  0},
            { 0,  0,  0,  1},
        }};
    }


    static Mat4 rotationY(const T rads) {
        T c = std::cos(rads);
        T s = std::sin(rads);

        return {{
            { c,  0, -s,  0},
            { 0,  1,  0,  0},
            { s,  0,  c,  0},
            { 0,  0,  0,  1},
        }};
    }


    static Mat4 rotationZ(const T rads) {
        T c = std::cos(rads);
        T s = std::sin(rads);

        return {{
            { c,  s,  0,  0},
            {-s,  c,  0,  0},
            { 0,  0,  1,  0},
            { 0,  0,  0,  1},
        }};
    }

    
    // reversed Z: near maps to depth 1, far to 0 (better float precision far away)
    static Mat4 perspective(
        const T fovY, const T aspect,
        const T zNear, const T zFar
    ) {
        T f = 1 / std::tan(fovY / 2);
        return {{
            {f / aspect, 0,                         0,  0},
            {         0, f,                         0,  0},
            {         0, 0,         zNear/(zFar-zNear), -1},
            {         0, 0, (zFar*zNear)/(zFar-zNear),  0},
        }};
    }


    static constexpr Mat4 orthographic(
        const T l, const T r,
        const T b, const T t,
        const T n, const T f
    ) {
        return {{
            {     2/(r-l),            0,       0, 0},
            {           0,      2/(t-b),       0, 0},
            {           0,            0, 1/(f-n), 0},
            {-(r+l)/(r-l), -(t+b)/(t-b), f/(f-n), 1}
        }};
    }


    static constexpr T det3(
        T a, T b, T c,
        T d, T e, T f,
        T g, T h, T i
    ) { return a * (e*i - f*h) - b * (d*i - f*g) + c * (d*h - e*g); }

    constexpr T cofactor(const int r, const int c) const {
        int rows[3], cs[3];
        for (int k = 0, i = 0; k < 4; ++k) if (k != r) rows[i++] = k;
        for (int k = 0, i = 0; k < 4; ++k) if (k != c) cs[i++]   = k;

        T d = det3(
            cols[cs[0]][rows[0]], cols[cs[1]][rows[0]], cols[cs[2]][rows[0]],
            cols[cs[0]][rows[1]], cols[cs[1]][rows[1]], cols[cs[2]][rows[1]],
            cols[cs[0]][rows[2]], cols[cs[1]][rows[2]], cols[cs[2]][rows[2]]
        );

        return ((r + c) % 2 == 0) ? d : -d;
    }

    constexpr T determinant() const {
        T det = 0;
        for (int c = 0; c < 4; ++c) det += cols[c][0] * cofactor(0, c);
        return det;
    }

    constexpr Mat4 inverse() const {
        Mat4 cof;
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c)
                cof.cols[c][r] = cofactor(r, c);

        T det = 0;
        for (int c = 0; c < 4; ++c) det += cols[c][0] * cof.cols[c][0];
        // exactly singular only: a tiny det is a legitimately small scale, not a failure
        if (det == T(0)) return identity();

        Mat4 inv;
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c)
                inv.cols[c][r] = cof.cols[r][c] / det;

        return inv;
    }


    constexpr Mat4 transpose() const {
        return {{
            {cols[0][0], cols[1][0], cols[2][0], cols[3][0]},
            {cols[0][1], cols[1][1], cols[2][1], cols[3][1]},
            {cols[0][2], cols[1][2], cols[2][2], cols[3][2]},
            {cols[0][3], cols[1][3], cols[2][3], cols[3][3]},
        }};
    }


    T getX() const { return cols[3].x; }
    T getY() const { return cols[3].y; }
    T getZ() const { return cols[3].z; }


    constexpr Vec4<T> operator*(const Vec4<T>& v) const {
        return v.x * cols[0] + v.y * cols[1] + v.z * cols[2] + v.w * cols[3];
    }


    constexpr Mat4 operator*(const Mat4& m) const {
        return {{
            (*this) * m.cols[0],
            (*this) * m.cols[1],
            (*this) * m.cols[2],
            (*this) * m.cols[3]
        }};
    }


    constexpr Mat3<T> toMat3() const {
        return {{
            {cols[0].x, cols[0].y, cols[0].z},
            {cols[1].x, cols[1].y, cols[1].z},
            {cols[2].x, cols[2].y, cols[2].z}
        }};
    }


    static constexpr Mat4 fromMat3(const Mat3<T>& m) {
        return {{
            {m.cols[0],  0},
            {m.cols[1],  0},
            {m.cols[2],  0},
            {0,  0,  0,  1}
        }};
    }


    constexpr Mat3<T> normalMatrix() const { return toMat3().inverse().transpose(); }
    static Mat4 rotation(const Vec3<T>& axis, const T rads) { return fromMat3(Mat3<T>::rotation(axis, rads)); }

    constexpr Vec3<T> transformPoint(const Vec3<T>& p) const {
        const Vec4<T> r = (*this) * Vec4<T>(p, 1);
        return {r.x, r.y, r.z};
    }

    constexpr Vec3<T> transformDirection(const Vec3<T>& d) const {
        const Vec4<T> r = (*this) * Vec4<T>(d, 0);
        return {r.x, r.y, r.z};
    }

    // a column, so m[c][r] reads as it does in GLSL
    constexpr Vec4<T>& operator[](const std::size_t c) { return cols[c]; }
    constexpr const Vec4<T>& operator[](const std::size_t c) const { return cols[c]; }

    constexpr bool operator==(const Mat4& m) const {
        return cols[0] == m.cols[0] && cols[1] == m.cols[1] && cols[2] == m.cols[2] && cols[3] == m.cols[3];
    }
    constexpr bool operator!=(const Mat4& m) const { return !(*this == m); }
};

using Mat4f = Mat4<float>;
using Mat4d = Mat4<double>;
using Mat4i = Mat4<int32_t>;
using Mat4u = Mat4<uint32_t>;

static_assert(
    sizeof(Mat4f) == sizeof(float) * 16,
    "Mat4: Unexpected Padding"
);

// printed by rows, so it reads like the maths
template <typename T> std::ostream& operator<<(std::ostream& os, const Mat4<T>& m) {
    os << "[";
    for (int r = 0; r < 4; ++r) {
        if (r) os << "; ";
        os << m.cols[0][r] << ", " << m.cols[1][r] << ", " << m.cols[2][r] << ", " << m.cols[3][r];
    }
    return os << "]";
}

} // namespace valo