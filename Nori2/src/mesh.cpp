/*
    This file is part of Nori, a simple educational ray tracer

    Copyright (c) 2015 by Wenzel Jakob

    v1 - Dec 2020
    Copyright (c) 2020 by Adrian Jarabo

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


#include <nori/mesh.h>
#include <nori/bbox.h>
#include <nori/bsdf.h>
#include <nori/emitter.h>
#include <nori/warp.h>
#include <Eigen/Geometry>
#include <filesystem/resolver.h>
#include <fstream>

NORI_NAMESPACE_BEGIN

Mesh::Mesh() { }

Mesh::~Mesh() {
    m_pdf.clear();
    delete m_bsdf;
    delete m_emitter;
}

void Mesh::activate() {
    if (!m_bsdf) {
        /* If no material was assigned, instantiate a diffuse BRDF */
        m_bsdf = static_cast<BSDF *>(
            NoriObjectFactory::createInstance("diffuse", PropertyList()));
    }

    m_pdf.clear();
    m_pdf.reserve(m_F.cols());
    for (n_UINT i = 0; i < (n_UINT) m_F.cols(); ++i) {
        m_pdf.append(surfaceArea(i));
    }
    m_pdf.normalize();
}

float Mesh::surfaceArea(n_UINT index) const {
    n_UINT i0 = m_F(0, index), i1 = m_F(1, index), i2 = m_F(2, index);

    const Point3f p0 = m_V.col(i0), p1 = m_V.col(i1), p2 = m_V.col(i2);

    return 0.5f * Vector3f((p1 - p0).cross(p2 - p0)).norm();
}

bool Mesh::rayIntersect(n_UINT index, const Ray3f &ray, float &u, float &v, float &t) const {
    n_UINT i0 = m_F(0, index), i1 = m_F(1, index), i2 = m_F(2, index);
    const Point3f p0 = m_V.col(i0), p1 = m_V.col(i1), p2 = m_V.col(i2);

    /* Find vectors for two edges sharing v[0] */
    Vector3f edge1 = p1 - p0, edge2 = p2 - p0;

    /* Begin calculating determinant - also used to calculate U parameter */
    Vector3f pvec = ray.d.cross(edge2);

    /* If determinant is near zero, ray lies in plane of triangle */
    float det = edge1.dot(pvec);

    if (det > -1e-8f && det < 1e-8f)
        return false;
    float inv_det = 1.0f / det;

    /* Calculate distance from v[0] to ray origin */
    Vector3f tvec = ray.o - p0;

    /* Calculate U parameter and test bounds */
    u = tvec.dot(pvec) * inv_det;
    if (u < 0.0 || u > 1.0)
        return false;

    /* Prepare to test V parameter */
    Vector3f qvec = tvec.cross(edge1);

    /* Calculate V parameter and test bounds */
    v = ray.d.dot(qvec) * inv_det;
    if (v < 0.0 || u + v > 1.0)
        return false;

    /* Ray intersects triangle -> compute t */
    t = edge2.dot(qvec) * inv_det;

    return t >= ray.mint && t <= ray.maxt;
}

BoundingBox3f Mesh::getBoundingBox(n_UINT index) const {
    BoundingBox3f result(m_V.col(m_F(0, index)));
    result.expandBy(m_V.col(m_F(1, index)));
    result.expandBy(m_V.col(m_F(2, index)));
    return result;
}

Point3f Mesh::getCentroid(n_UINT index) const {
    return (1.0f / 3.0f) *
        (m_V.col(m_F(0, index)) +
         m_V.col(m_F(1, index)) +
         m_V.col(m_F(2, index)));
}

/**
 * \brief Uniformly sample a position on the mesh with
 * respect to surface area. Returns both position and normal
 */
void Mesh::samplePosition(const Point2f &sample, Point3f &p, Normal3f &n, Point2f &uv) const
{
    // Sample Random Triangle
    float sampleX = sample.x();
    uint32_t idx = m_pdf.sampleReuse(sampleX);

    // Baricentric Coords
    Point2f bary = Warp::squareToUniformTriangle(Point2f(sampleX, sample.y()));
    float u = bary.x();
    float v = bary.y();
    float w = 1.0f - u - v;

    // Selected Triangle Vertices
    uint32_t i0 = m_F(0, idx);
    uint32_t i1 = m_F(1, idx);
    uint32_t i2 = m_F(2, idx);

    // Position Interpolation
    Point3f p0 = m_V.col(i0);
    Point3f p1 = m_V.col(i1);
    Point3f p2 = m_V.col(i2);
    p = w * p0 + u * p1 + v * p2;

    // Normal
    if (m_N.cols() > 0) {
        Normal3f n0 = m_N.col(i0);
        Normal3f n1 = m_N.col(i1);
        Normal3f n2 = m_N.col(i2);
        n = (w * n0 + u * n1 + v * n2).normalized();
    } else {
        Vector3f edge1 = p1 - p0;
        Vector3f edge2 = p2 - p0;
        n = edge1.cross(edge2).normalized();
    }

    // UV
    if (m_UV.cols() > 0) {
        Point2f uv0 = m_UV.col(i0);
        Point2f uv1 = m_UV.col(i1);
        Point2f uv2 = m_UV.col(i2);
        uv = w * uv0 + u * uv1 + v * uv2;
    } else {
        uv = Point2f(0.0f, 0.0f);
    }
}

/// Return the surface area of the given triangle
float Mesh::pdf(const Point3f &p) const
{
    return m_pdf.getNormalization();   // = 1 / total surface area
}

/*
 * Final Project Bump Mapping functions.
 */

void Mesh::loadBumpMap(const PropertyList &props) {
    std::string name = props.getString("bump", "");
    if (name.empty())
        return;

    m_bumpScale = props.getFloat("bumpScale", 0.005f);
    m_bumpRepeat = props.getFloat("bumpRepeat", 1.0f);

    /* Binary 8-bit PGM (P5): a short text header and one byte per texel.
       Values are read as they are, with no gamma decoding.
       Header comments (lines starting with #) are skipped */
    filesystem::path path = getFileResolver()->resolve(name);
    std::ifstream is(path.str(), std::ios::binary);
    auto token = [&is]() {
        std::string s, rest;
        while (is >> s && s[0] == '#')
            std::getline(is, rest);
        return s;
    };

    if (token() != "P5")
        throw NoriException("Mesh: \"%s\" is missing or not a binary PGM", name);
    m_bumpW = std::atoi(token().c_str());
    m_bumpH = std::atoi(token().c_str());
    int maxVal = std::atoi(token().c_str());
    if (m_bumpW <= 0 || m_bumpH <= 0 || maxVal <= 0 || maxVal > 255)
        throw NoriException("Mesh: unsupported PGM header in \"%s\"", name);
    is.get(); // single whitespace before the pixel data

    std::vector<unsigned char> raw((size_t) m_bumpW * m_bumpH);
    is.read(reinterpret_cast<char *>(raw.data()), raw.size());
    if (!is)
        throw NoriException("Mesh: \"%s\" is truncated", name);

    m_bump.resize(raw.size());
    for (size_t i = 0; i < raw.size(); ++i)
        m_bump[i] = raw[i] / (float) maxVal;
}

float Mesh::bumpHeight(const Point2f &uv) const {
    /* Texel coordinates, with texel centers at +0.5 */
    float x = uv.x() * m_bumpRepeat * m_bumpW - 0.5f;
    float y = uv.y() * m_bumpRepeat * m_bumpH - 0.5f;
    int x0 = (int) std::floor(x), y0 = (int) std::floor(y);
    float fx = x - x0, fy = y - y0;

    /* Wrap around so that the map tiles */
    auto texel = [this](int i, int j) {
        i = (i % m_bumpW + m_bumpW) % m_bumpW;
        j = (j % m_bumpH + m_bumpH) % m_bumpH;
        return m_bump[(size_t) j * m_bumpW + i];
    };

    return (1 - fy) * ((1 - fx) * texel(x0, y0)     + fx * texel(x0 + 1, y0)) +
           fy       * ((1 - fx) * texel(x0, y0 + 1) + fx * texel(x0 + 1, y0 + 1));
}

void Mesh::applyBump(n_UINT index, Intersection &its) const {
    if (m_bump.empty() || m_UV.cols() == 0)
        return;

    n_UINT i0 = m_F(0, index), i1 = m_F(1, index), i2 = m_F(2, index);
    Point3f p0 = m_V.col(i0), p1 = m_V.col(i1), p2 = m_V.col(i2);
    Point2f uv0 = m_UV.col(i0), uv1 = m_UV.col(i1), uv2 = m_UV.col(i2);

    /* Solve for dp/du and dp/dv from the two triangle edges */
    Vector3f dp1 = p1 - p0, dp2 = p2 - p0;
    Point2f duv1 = uv1 - uv0, duv2 = uv2 - uv0;
    float det = duv1.x() * duv2.y() - duv1.y() * duv2.x();
    if (std::abs(det) < 1e-12f)
        return; // degenerate UVs: leave the surface smooth

    Vector3f dpdu = (dp1 * duv2.y() - dp2 * duv1.y()) / det;
    Vector3f dpdv = (dp2 * duv1.x() - dp1 * duv2.x()) / det;

    /* Project onto the tangent plane of the (interpolated) shading normal */
    Vector3f n = its.shFrame.n;
    dpdu -= n * n.dot(dpdu);
    dpdv -= n * n.dot(dpdv);

    /* Slope of the height map by finite differences, one texel apart */
    float du = 1.0f / (m_bumpW * m_bumpRepeat);
    float dv = 1.0f / (m_bumpH * m_bumpRepeat);
    float h = bumpHeight(its.uv);
    float dhdu = (bumpHeight(Point2f(its.uv.x() + du, its.uv.y())) - h) / du;
    float dhdv = (bumpHeight(Point2f(its.uv.x(), its.uv.y() + dv)) - h) / dv;

    /* Tangents of the displaced surface and its normal */
    Vector3f su = dpdu + n * (m_bumpScale * dhdu);
    Vector3f sv = dpdv + n * (m_bumpScale * dhdv);
    Vector3f nb = su.cross(sv).normalized();
    if (nb.dot(n) < 0) // mirrored UVs flip the cross product
        nb = -nb;

    its.shFrame = Frame(its.p, nb);
}

/*
 * End of Final Project Bump Mapping functions.
 */

void Mesh::addChild(NoriObject *obj, const std::string& name) {
    switch (obj->getClassType()) {
        case EBSDF:
            if (m_bsdf)
                throw NoriException(
                    "Mesh: tried to register multiple BSDF instances!");
            m_bsdf = static_cast<BSDF *>(obj);
            break;

        case EEmitter: {
                Emitter *emitter = static_cast<Emitter *>(obj);
                if (m_emitter)
                    throw NoriException(
                        "Mesh: tried to register multiple Emitter instances!");
                m_emitter = emitter;
            }
            break;

        default:
            throw NoriException("Mesh::addChild(<%s>) is not supported!",
                                classTypeName(obj->getClassType()));
    }
}

std::string Mesh::toString() const {
    return tfm::format(
        "Mesh[\n"
        "  name = \"%s\",\n"
        "  vertexCount = %i,\n"
        "  triangleCount = %i,\n"
        "  bsdf = %s,\n"
        "  emitter = %s\n"
        "]",
        m_name,
        m_V.cols(),
        m_F.cols(),
        m_bsdf ? indent(m_bsdf->toString()) : std::string("null"),
        m_emitter ? indent(m_emitter->toString()) : std::string("null")
    );
}

std::string Intersection::toString() const {
    if (!mesh)
        return "Intersection[invalid]";

    return tfm::format(
        "Intersection[\n"
        "  p = %s,\n"
        "  t = %f,\n"
        "  uv = %s,\n"
        "  shFrame = %s,\n"
        "  geoFrame = %s,\n"
        "  mesh = %s\n"
        "]",
        p.toString(),
        t,
        uv.toString(),
        indent(shFrame.toString()),
        indent(geoFrame.toString()),
        mesh ? mesh->toString() : std::string("null")
    );
}

NORI_NAMESPACE_END
