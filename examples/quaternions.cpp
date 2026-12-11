// Quaternions - a test bed for math/Quat.hpp. Self-tests print first, then four
// demos, left to right:
//
//   1. Interpolating between the same two orientations three ways: slerp (top),
//      nlerp (middle) and lerping Euler angles (bottom). All three start and
//      end together; the Euler one wanders off the path in between.
//   2. A twisting tower: slab i is slerp(identity, top, i / n).
//   3. Composition: a cube tumbling by integrated angular velocity, with moons
//      placed by q * v and oriented by system * orbit * spin.
//   4. A pointer chasing a ball through a figure eight, turning with a
//      from-to rotation smoothed by slerp.
//
// Controls
//   space         pause
//   1 - 4         render scale 1, 0.5, 0.25, 0.125
//   escape        quit
//
// Flags
//   --vulkan      run on the Vulkan backend
//   --test        run the self-tests only; the exit code is the number that failed

#include <VALO.hpp>
#include <math/Quat.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "shaders/quat.vert.hpp"
#include "shaders/quat.frag.hpp"

using valo::Vec3f;
using valo::Vec4f;
using valo::Mat4f;
using valo::Quatf;

namespace {

constexpr float PI = 3.14159265f;

const Vec3f X_AXIS = {1.f, 0.f, 0.f};
const Vec3f Y_AXIS = {0.f, 1.f, 0.f};
const Vec3f Z_AXIS = {0.f, 0.f, 1.f};

// yaw about y, then pitch about x, then roll about z - applied roll first
Quatf euler(const Vec3f& ypr) {
    return Quatf::fromAxisAngle(Y_AXIS, ypr.x)
         * Quatf::fromAxisAngle(X_AXIS, ypr.y)
         * Quatf::fromAxisAngle(Z_AXIS, ypr.z);
}

// the shortest rotation taking unit vector a onto unit vector b
Quatf fromTo(const Vec3f& a, const Vec3f& b) {
    const float d = a.dot(b);
    if (d < -0.9999f) {
        const Vec3f side = std::abs(a.x) < 0.9f ? X_AXIS : Y_AXIS;
        return Quatf::fromAxisAngle(a.cross(side), PI);
    }
    return Quatf(a.cross(b), 1.f + d).normalized();
}


/* ---- self-tests ------------------------------------------------------- */

constexpr float EPS = 1e-4f;

bool near(const float a, const float b)        { return std::abs(a - b) < EPS; }
bool near(const Vec3f& a, const Vec3f& b)      { return near(a.x, b.x) && near(a.y, b.y) && near(a.z, b.z); }

bool near(const Mat4f& a, const Mat4f& b) {
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            if (!near(a.cols[c][r], b.cols[c][r])) return false;
    return true;
}

// q and -q are the same rotation
bool sameRotation(const Quatf& a, const Quatf& b) { return near(std::abs(a.dot(b)), 1.f); }

int runSelfTests() {
    int failed = 0;
    auto check = [&](const bool ok, const char* name) {
        std::printf("[quat] %s  %s\n", ok ? "ok  " : "FAIL", name);
        if (!ok) ++failed;
    };

    const float ANGLE = 0.7f;
    check(near(Quatf::fromAxisAngle(X_AXIS, ANGLE).toMat4(), Mat4f::rotationX(ANGLE)), "fromAxisAngle(x).toMat4() == rotationX");
    check(near(Quatf::fromAxisAngle(Y_AXIS, ANGLE).toMat4(), Mat4f::rotationY(ANGLE)), "fromAxisAngle(y).toMat4() == rotationY");
    check(near(Quatf::fromAxisAngle(Z_AXIS, ANGLE).toMat4(), Mat4f::rotationZ(ANGLE)), "fromAxisAngle(z).toMat4() == rotationZ");

    const Quatf a = Quatf::fromAxisAngle({1.f, 2.f, 3.f}, 1.1f);
    const Quatf b = Quatf::fromAxisAngle({-2.f, 0.5f, 1.f}, 2.3f);
    const Vec3f v = {0.3f, -1.2f, 2.f};

    check(near(a * v, (a.toMat4() * Vec4f(v, 0.f)).xyz), "q * v == toMat4() * v");
    check(near((a * b) * v, a * (b * v)),                  "(a * b) * v == a * (b * v)  - b applies first");
    check(near((a * b).toMat4(), a.toMat4() * b.toMat4()), "(a * b).toMat4() == a.toMat4() * b.toMat4()");
    check(sameRotation(a * a.conj(), Quatf::identity()),   "q * conj(q) == identity");
    check(near(a.conj() * (a * v), v),                     "conj(q) undoes q");

    const Quatf big = Quatf(a.x * 3.f, a.y * 3.f, a.z * 3.f, a.w * 3.f);
    check(sameRotation(big * big.inverse(), Quatf::identity()), "q * inverse(q) == identity, non-unit q");
    check(near(big.normalized().length(), 1.f),                 "normalized().length() == 1");

    const Vec3f axis = Vec3f{1.f, 1.f, 0.f}.normalized();
    const Quatf q0 = Quatf::fromAxisAngle(axis, 0.2f);
    const Quatf q1 = Quatf::fromAxisAngle(axis, 2.4f);
    check(sameRotation(Quatf::slerp(q0, q1, 0.f), q0),  "slerp(a, b, 0) == a");
    check(sameRotation(Quatf::slerp(q0, q1, 1.f), q1),  "slerp(a, b, 1) == b");
    check(sameRotation(Quatf::slerp(q0, q1, 0.5f), Quatf::fromAxisAngle(axis, 1.3f)), "slerp halfway == average angle");
    check(sameRotation(Quatf::slerp(q0, q1, 0.25f), Quatf::fromAxisAngle(axis, 0.75f)), "slerp is constant speed");
    check(sameRotation(Quatf::nlerp(q0, q1, 0.5f), Quatf::fromAxisAngle(axis, 1.3f)), "nlerp halfway == average angle");

    // the long way round: -q1 is the same rotation, and slerp must still take the short arc
    const Quatf negQ1 = Quatf(-q1.x, -q1.y, -q1.z, -q1.w);
    check(sameRotation(Quatf::slerp(q0, negQ1, 0.5f), Quatf::fromAxisAngle(axis, 1.3f)), "slerp takes the short arc for -q");

    check(near(fromTo(X_AXIS, Z_AXIS) * X_AXIS, Z_AXIS), "fromTo(a, b) * a == b");

    std::printf("[quat] %s\n", failed ? (std::to_string(failed) + " failed").c_str() : "all passed");
    std::fflush(stdout);
    return failed;
}


/* ---- geometry --------------------------------------------------------- */

// a unit cube, one colour per face so its orientation is always readable
std::vector<qd::QuatVertex> makeCube(std::vector<uint32_t>& indices) {
    struct Face { Vec3f n, u, v, color; };
    const Face FACES[6] = {
        {{ 1.f,  0.f,  0.f}, { 0.f, 0.f, -1.f}, {0.f, 1.f,  0.f}, {0.90f, 0.25f, 0.25f}},   // +x red
        {{-1.f,  0.f,  0.f}, { 0.f, 0.f,  1.f}, {0.f, 1.f,  0.f}, {0.20f, 0.80f, 0.85f}},   // -x cyan
        {{ 0.f,  1.f,  0.f}, { 1.f, 0.f,  0.f}, {0.f, 0.f, -1.f}, {0.30f, 0.85f, 0.30f}},   // +y green
        {{ 0.f, -1.f,  0.f}, { 1.f, 0.f,  0.f}, {0.f, 0.f,  1.f}, {0.85f, 0.30f, 0.85f}},   // -y magenta
        {{ 0.f,  0.f,  1.f}, { 1.f, 0.f,  0.f}, {0.f, 1.f,  0.f}, {0.25f, 0.40f, 0.95f}},   // +z blue
        {{ 0.f,  0.f, -1.f}, {-1.f, 0.f,  0.f}, {0.f, 1.f,  0.f}, {0.95f, 0.85f, 0.25f}},   // -z yellow
    };

    std::vector<qd::QuatVertex> verts;
    for (const Face& f : FACES) {
        const uint32_t base = uint32_t(verts.size());
        const Vec3f c = f.n * 0.5f;
        const Vec3f u = f.u * 0.5f;
        const Vec3f v = f.v * 0.5f;

        // counter-clockwise seen from outside, since u x v == n
        verts.push_back({c - u - v, f.n, f.color});
        verts.push_back({c + u - v, f.n, f.color});
        verts.push_back({c + u + v, f.n, f.color});
        verts.push_back({c - u + v, f.n, f.color});

        for (const uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) indices.push_back(base + i);
    }
    return verts;
}

} // namespace


int main(int argc, char** argv) {
    bool useVulkan = false, testOnly = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--vulkan")) useVulkan = true;
        if (!std::strcmp(argv[i], "--test"))   testOnly  = true;
    }

    const int failed = runSelfTests();
    if (testOnly) return failed;

    valo::Window window("VALO - quaternions", {1280, 720},
        valo::WinFlags::Resize | valo::WinFlags::HiDPI
      | (useVulkan ? valo::WinFlags::Vulkan : valo::WinFlags::None));

    valo::RenderConfig cfg;
    cfg.vsync = true;
    if (useVulkan) cfg.backend = valo::Backend::Vulkan;

    valo::VALO valo;
    if (!valo.init(window, cfg)) return 1;
    valo.setLayerClearColor(valo::VALO::BASE_LAYER, {0.07f, 0.08f, 0.11f, 1.f});

    std::vector<uint32_t> indices;
    const std::vector<qd::QuatVertex> verts = makeCube(indices);

    valo::RenderCommand cube;
    cube.verts   = valo.createVertexBuffer(verts.data(), uint32_t(verts.size()),
                       valo::VtxLayout({valo::VtxAttrib::Vec3f, valo::VtxAttrib::Vec3f, valo::VtxAttrib::Vec3f}));
    cube.indices = valo.createIndexBuffer(indices.data(), uint32_t(indices.size()));
    cube.program = valo.createProgram("examples/shaders/quat.vert.hpp", "examples/shaders/quat.frag.hpp");

    const Vec3f EYE    = {0.f, 1.5f, 14.f};
    const Vec3f TARGET = {0.f, 0.3f, 0.f};
    const float FOV_Y  = 0.785f;

    // demo 1: the same two orientations, reached three ways
    const Vec3f EULER_A = {-0.8f,  0.3f, 0.2f};
    const Vec3f EULER_B = { 2.6f, -1.2f, 2.4f};
    const Quatf QUAT_A  = euler(EULER_A);
    const Quatf QUAT_B  = euler(EULER_B);

    // demo 3: integrated each frame, so it is state rather than a function of time
    Quatf tumble;

    // demo 4: eases toward the target rather than snapping
    Quatf pointer;

    using clk = std::chrono::steady_clock;
    auto  lastFrame = clk::now();
    float time      = 0.f;
    bool  paused    = false;

    while (window.pollEvents()) {
        if (window.wasKeyPressed(valo::Key::Escape)) window.close();
        if (window.wasKeyPressed(valo::Key::Space))  paused = !paused;
        if (window.wasKeyPressed(valo::Key::Num1))   valo.setRenderScale(1.f);
        if (window.wasKeyPressed(valo::Key::Num2))   valo.setRenderScale(0.5f);
        if (window.wasKeyPressed(valo::Key::Num3))   valo.setRenderScale(0.25f);
        if (window.wasKeyPressed(valo::Key::Num4))   valo.setRenderScale(0.125f);

        const auto now = clk::now();
        float dt = std::min(std::chrono::duration<float>(now - lastFrame).count(), 0.1f);
        lastFrame = now;
        if (paused) dt = 0.f;
        time += dt;

        const Mat4f viewProj = Mat4f::perspective(FOV_Y, window.getAspect(), 0.1f, 100.f)
                             * Mat4f::lookAt(EYE, TARGET, Y_AXIS);

        valo.beginFrame();

        auto draw = [&](const Vec3f& pos, const Quatf& rot, const Vec3f& scale, const Vec3f& tint) {
            const Mat4f r = rot.toMat4();
            valo::RenderCommand c = cube;
            c.setUniforms(qd::QuatUniforms{viewProj * Mat4f::translation(pos) * r * Mat4f::scale(scale), r, tint, 0.f});
            valo.submit(c);
        };

        const Vec3f WHITE = {1.f, 1.f, 1.f};

        // 1. slerp / nlerp / Euler lerp, ping-ponging at constant rate
        {
            const Vec3f base = {-6.6f, 0.f, 0.f};
            const float t    = 1.f - std::abs(2.f * (time / 4.f - std::floor(time / 4.f)) - 1.f);

            const Vec3f eulerT = EULER_A + (EULER_B - EULER_A) * t;

            draw(base + Vec3f{0.f,  2.2f, 0.f}, Quatf::slerp(QUAT_A, QUAT_B, t), {1.f, 1.f, 1.f}, WHITE);
            draw(base + Vec3f{0.f,  0.0f, 0.f}, Quatf::nlerp(QUAT_A, QUAT_B, t), {1.f, 1.f, 1.f}, WHITE);
            draw(base + Vec3f{0.f, -2.2f, 0.f}, euler(eulerT),                    {1.f, 1.f, 1.f}, WHITE);
        }

        // 2. twisting tower
        {
            const Vec3f base = {-2.2f, 0.f, 0.f};
            const int   N    = 14;
            const Quatf top  = Quatf::fromAxisAngle(Y_AXIS, 2.8f * std::sin(0.6f * time))
                             * Quatf::fromAxisAngle(X_AXIS, 0.5f * std::sin(0.9f * time));

            for (int i = 0; i < N; ++i) {
                const float k = float(i) / float(N - 1);
                const Vec3f tint = Vec3f{1.f, 0.75f, 0.55f} * (1.f - k) + Vec3f{0.6f, 0.8f, 1.f} * k;
                draw(base + Vec3f{0.f, -2.6f + 5.2f * k, 0.f}, Quatf::slerp(Quatf::identity(), top, k), {1.5f, 0.14f, 0.7f}, tint);
            }
        }

        // 3. tumbling cube with moons
        {
            const Vec3f base = {2.2f, 0.f, 0.f};

            // integrate angular velocity: rotate by (axis, speed * dt), renormalize so drift never builds up
            const Vec3f omegaAxis = Vec3f{std::sin(0.3f * time), 1.f, std::cos(0.4f * time)}.normalized();
            tumble = (Quatf::fromAxisAngle(omegaAxis, 1.6f * dt) * tumble).normalized();
            draw(base, tumble, {0.9f, 0.9f, 0.9f}, WHITE);

            const Quatf system = Quatf::fromAxisAngle(Y_AXIS, 0.4f * time) * Quatf::fromAxisAngle(X_AXIS, 0.35f);

            struct Moon { Vec3f axis; Vec3f offset; float rate; Vec3f tint; };
            const Moon MOONS[3] = {
                {Y_AXIS,                        {1.8f, 0.f, 0.f}, 1.3f, {1.f, 0.8f, 0.6f}},
                {Vec3f{1.f, 2.f, 0.f}.normalized(), {0.f, 0.f, 1.5f}, -0.9f, {0.7f, 1.f, 0.7f}},
                {Vec3f{0.f, 1.f, 1.5f}.normalized(), {1.2f, 0.f, 0.f},  2.1f, {0.7f, 0.8f, 1.f}},
            };

            for (int i = 0; i < 3; ++i) {
                const Moon& m    = MOONS[i];
                const Quatf orbit = Quatf::fromAxisAngle(m.axis, m.rate * time);
                const Quatf spin  = Quatf::fromAxisAngle(X_AXIS, 3.f * time + float(i));
                draw(base + system * (orbit * m.offset), system * orbit * spin, {0.35f, 0.35f, 0.35f}, m.tint);
            }
        }

        // 4. pointer chasing a ball
        {
            const Vec3f base = {6.6f, 0.f, 0.f};
            const Vec3f ball = base + Vec3f{2.f * std::sin(0.9f * time), 1.6f * std::sin(1.8f * time), 1.5f * std::cos(0.9f * time)};

            const Quatf target = fromTo(Z_AXIS, (ball - base).normalized());
            pointer = Quatf::slerp(pointer, target, 1.f - std::exp(-4.f * dt));

            draw(base, pointer, {0.3f, 0.3f, 1.4f}, WHITE);
            draw(ball, Quatf::fromAxisAngle(Vec3f{1.f, 1.f, 1.f}.normalized(), 4.f * time), {0.3f, 0.3f, 0.3f}, {1.f, 0.9f, 0.5f});
        }

        valo.endFrame();
    }

    valo.shutdown();
    return 0;
}
