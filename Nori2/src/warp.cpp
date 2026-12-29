/*
    This file is part of Nori, a simple educational ray tracer

    Copyright (c) 2015 by Wenzel Jakob

    Nori is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License Version 3
    as published by the Free Software Foundation.

    Nori is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program. If not, see <http://www.gnu.org/licenses/>.
*/

#include <nori/warp.h>
#include <nori/vector.h>
#include <nori/frame.h>

#include <cmath>

NORI_NAMESPACE_BEGIN

Point2f Warp::squareToUniformSquare(const Point2f &sample) {
    return sample;
}

float Warp::squareToUniformSquarePdf(const Point2f &sample) {
    return ((sample.array() >= 0).all() && (sample.array() <= 1).all()) ? 1.0f : 0.0f;
}

Point2f Warp::squareToTent(const Point2f &sample) {
    throw NoriException("Warp::squareToTent() is not yet implemented!");
}

float Warp::squareToTentPdf(const Point2f &p) {
    throw NoriException("Warp::squareToTentPdf() is not yet implemented!");
}

Point2f Warp::squareToUniformDisk(const Point2f &sample) {
    // Map [0, 1]^2 to [-1, 1]^2
    float a = 2.0f * sample[0] - 1.0f;
    float b = 2.0f * sample[1] - 1.0f;

    if (a == 0.0f && b == 0.0f) {
        return Point2f(0.0f, 0.0f);
    }

    float r, phi;
    if (a * a > b * b) {
        r = a;
        phi = (static_cast<float>(M_PI) / 4.0f) * (b / a);
    } else {
        r = b;
        phi = (static_cast<float>(M_PI) / 2.0f) - (static_cast<float>(M_PI) / 4.0f) * (a / b);
    }

    return Point2f(r * std::cos(phi), r * std::sin(phi));
}

float Warp::squareToUniformDiskPdf(const Point2f &p) {
    // Check if the point lies inside the unit disk x^2 + y^2 <= 1
    if (p.x() * p.x() + p.y() * p.y() > 1.0f) {
        return 0.0f;
    }

    return static_cast<float>(M_1_PI); // 1.0f / M_PI
}

Point2f Warp::squareToUniformTriangle(const Point2f& sample) {

    float b0 = sample[0] * 0.5f;
    float b1 = sample[1] * 0.5f;

    float offset = b1 - b0; // offset = x/2 - y/2 = (x-y)/2 ???

    if (offset > 0.0f) b1 += offset;

    else b0 -= offset;

    return Point2f(b0,b1);
}

float Warp::squareToUniformTrianglePdf(const Point2f& p) {
    /*
    Area_triang = (b*h)/2; If both b & h are 1 then it's just 1/2
    */
    float Area_triang = 0.5f;

    bool is_inside = ((p.array() >= 0).all() && (p.array() <= 1).all() && (p[0] + p[1] <= 1));

    return (is_inside) ? 1.0f/Area_triang : 0.0f;
}


Vector3f Warp::squareToUniformSphere(const Point2f &sample) {
    /*
    When sampling on a sphere we get a square where the dimensions are azimuth
    */
   float z = 2.0f * sample[0] - 1.0f;
   float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
   float phi = 2 * static_cast<float>(M_PI) * sample[1];
   float x = r * std::cos(phi);
   float y = r * std::sin(phi);

   return Vector3f(x, y, z);
}

float Warp::squareToUniformSpherePdf(const Vector3f &v) {
    /*
    Area_sphere = 4 * PI * r^2;
    */
    return 1.0f / (4.0f * static_cast<float>(M_PI));
}

Vector3f Warp::squareToUniformHemisphere(const Point2f &sample) {
    float phi = 2 * static_cast<float>(M_PI) * sample[1];
    float cos_theta = sample[0];
    float sin_theta = std::sqrt(1.0 - std::pow(cos_theta, 2));

    float x = sin_theta * cos(phi);
    float y = sin_theta * sin(phi);
    float z = cos_theta;

    return Vector3f(x, y, z);
}

float Warp::squareToUniformHemispherePdf(const Vector3f &v) {
    if (v[2] < 0.0f) {
        return 0.0f;
    }
    
    return 1.0f / (2.0f * static_cast<float>(M_PI));
}

Vector3f Warp::squareToCosineHemisphere(const Point2f &sample) {
    float phi = 2.0f * static_cast<float>(M_PI) * sample[1];
    float sinTheta = std::sqrt(sample[0]);
    float cosTheta = std::sqrt(1.0f - sample[0]);

    float x = sinTheta * std::cos(phi);
    float y = sinTheta * std::sin(phi);
    float z = cosTheta;

    return Vector3f(x, y, z);
}

float Warp::squareToCosineHemispherePdf(const Vector3f &v) {
    if (v.z() < 0.0f) {
        return 0.0f;
    }
    return v.z() * static_cast<float>(M_1_PI);
}

Vector3f Warp::squareToBeckmann(const Point2f &sample, float alpha) {
    // Avoid log(0) if sample[0] == 1.0f
    float u1 = std::min(sample[0], 1.0f - 1e-7f);
    
    float phi = 2.0f * static_cast<float>(M_PI) * sample[1];
    
    // Calculate tan^2(theta) and cos^2(theta) directly to avoid costly trig functions
    float logSample = std::log(1.0f - u1);
    float tanTheta2 = -alpha * alpha * logSample;
    float cosTheta = 1.0f / std::sqrt(1.0f + tanTheta2);
    float sinTheta = std::sqrt(std::max(0.0f, 1.0f - cosTheta * cosTheta));

    float x = sinTheta * std::cos(phi);
    float y = sinTheta * std::sin(phi);
    float z = cosTheta;

    return Vector3f(x, y, z);
}

float Warp::squareToBeckmannPdf(const Vector3f &m, float alpha) {
    // Vectors in the lower hemisphere or on the horizon have a PDF of 0
    if (m.z() <= 0.0f) {
        return 0.0f;
    }

    float cosTheta = m.z();
    float cosTheta2 = cosTheta * cosTheta;
    float cosTheta3 = cosTheta2 * cosTheta;

    // tan^2(theta) = (1 - cos^2(theta)) / cos^2(theta) = (x^2 + y^2) / z^2
    float tanTheta2 = (m.x() * m.x() + m.y() * m.y()) / cosTheta2;
    float alpha2 = alpha * alpha;

    float exponent = -tanTheta2 / alpha2;
    float numerator = std::exp(exponent);
    float denominator = static_cast<float>(M_PI) * alpha2 * cosTheta3;

    return numerator / denominator;
}

NORI_NAMESPACE_END
