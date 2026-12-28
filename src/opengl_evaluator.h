// SPDX-License-Identifier: GPL-2.0-or-later
// The evaluators of OpenGL 1.1: Bezier curves and surfaces from control
// points (glMap1, glMap2). Only the mathematics and the maps themselves; the
// commands are in src/opengl_context.cpp.
#pragma once
#include <vector>

namespace OpenGL
{
// The targets from GL_MAP1_COLOR_4 (0xd90) and GL_MAP2_COLOR_4 (0xdb0) on, in
// the order of their numbers.
enum EvalKind : unsigned
{
    EvalColor, EvalIndex, EvalNormal, EvalTexCoord1, EvalTexCoord2, EvalTexCoord3, EvalTexCoord4,
    EvalVertex3, EvalVertex4, EvalKinds
};
constexpr int EvalComponents[EvalKinds] = {4, 1, 3, 1, 2, 3, 4, 3, 4};
constexpr int EvalMaxOrder = 30;

// The Bernstein polynomials of one direction at t, and their derivatives by t.
struct EvalBasis
{
    double value[EvalMaxOrder], slope[EvalMaxOrder];
    EvalBasis(int order, double t)
    {
        value[0] = 1.0;
        slope[0] = 0.0;
        for (int n = 1; n < order; ++n)
        {
            // The slopes of the last degree come from the values one below it.
            if (n == order - 1)
                for (int i = 0; i <= n; ++i)
                    slope[i] = n * ((i ? value[i - 1] : 0.0) - (i < n ? value[i] : 0.0));
            value[n] = value[n - 1] * t;
            for (int i = n - 1; i > 0; --i) value[i] = value[i] * (1.0 - t) + value[i - 1] * t;
            value[0] *= 1.0 - t;
        }
    }
};

// A curve is a surface of order 1 in v.
struct EvalMap
{
    int order[2] = {1, 1};
    double domain[4] = {0, 1, 0, 1};   // u1, u2, v1, v2
    std::vector<float> points;         // order[0] rows of order[1] points

    // The point at (u, v), and its derivatives when du and dv are given.
    void At(int components, double u, double v, float *out, double *du = nullptr, double *dv = nullptr) const
    {
        const double width = domain[1] - domain[0], height = domain[3] - domain[2];
        const EvalBasis bu(order[0], (u - domain[0]) / width), bv(order[1], (v - domain[2]) / height);
        for (int k = 0; k < components; ++k)
        {
            double sum = 0.0, by_u = 0.0, by_v = 0.0;
            const float *p = points.data() + k;
            for (int i = 0; i < order[0]; ++i)
                for (int j = 0; j < order[1]; ++j, p += components)
                {
                    sum += bu.value[i] * bv.value[j] * *p;
                    by_u += bu.slope[i] * bv.value[j] * *p;
                    by_v += bu.value[i] * bv.slope[j] * *p;
                }
            out[k] = float(sum);
            if (du) du[k] = by_u / width;
            if (dv) dv[k] = by_v / height;
        }
    }
};
} // namespace OpenGL
