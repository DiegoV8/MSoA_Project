/*
 * Implementation of the Measured Materials option in the MSoA final project.
 * Uses the MERL measured materials database.
 */

#include <nori/bsdf.h>
#include <nori/frame.h>
#include <nori/warp.h>
#include <nori/texture.h>
#include <filesystem/resolver.h>
#include <fstream>
#include <vector>
#include <cmath>
#include <algorithm>

NORI_NAMESPACE_BEGIN

namespace {
    // MERL variables
    constexpr int MERL_THETA_H_RES = 90;
    constexpr int MERL_THETA_D_RES = 90;
    constexpr int MERL_PHI_D_RES   = 180;
    constexpr double MERL_RED_SCALE   = 1.0 / 1500.0;
    constexpr double MERL_GREEN_SCALE = 1.15 / 1500.0;
    constexpr double MERL_BLUE_SCALE  = 1.66 / 1500.0;

    // Aux clamp float function
    inline float clampf(float val, float lo, float hi) {
        return std::max(lo, std::min(val, hi));
    }

    // Aux clamp integer function
    inline int clampi(int val, int lo, int hi) {
        return std::max(lo, std::min(val, hi));
    }

    // Aux function to rotate a 3D vector arround an axis at an angle
    inline Vector3f rotateVector(const Vector3f &v, const Vector3f &axis, float angle) {
        float cosA = std::cos(angle);
        float sinA = std::sin(angle);
        Vector3f crossAV(
            axis.y() * v.z() - axis.z() * v.y(),
            axis.z() * v.x() - axis.x() * v.z(),
            axis.x() * v.y() - axis.y() * v.x()
        );
        return v * cosA + crossAV * sinA + axis * (axis.dot(v) * (1.0f - cosA));
    }
}

/*
 * \brief Measured Materials model using MERL.
 */
class MeasuredBRDF : public BSDF {
public:
    MeasuredBRDF(const PropertyList &props) {
        m_filename = props.getString("filename");
        m_alpha = props.getFloat("alpha", 0.1f);
        filesystem::path filepath = getFileResolver()->resolve(m_filename);

        std::ifstream is(filepath.str(), std::ios::binary);
        if (is.fail())
            throw NoriException("MeasuredBRDF: unable to open file \"%s\"!", filepath);

        int dims[3] = {0, 0, 0};
        is.read(reinterpret_cast<char*>(dims), sizeof(int) * 3);
        if (!is || dims[0] != MERL_THETA_H_RES ||
            dims[1] != MERL_THETA_D_RES ||
            dims[2] != MERL_PHI_D_RES) {
            throw NoriException("MeasuredBRDF: invalid MERL dimensions in \"%s\"!", filepath);
        }

        const size_t nEntries = static_cast<size_t>(dims[0]) * dims[1] * dims[2];
        std::vector<double> raw(nEntries * 3);
        is.read(reinterpret_cast<char*>(raw.data()), static_cast<std::streamsize>(raw.size() * sizeof(double)));
        if (!is)
            throw NoriException("MeasuredBRDF: failed reading BRDF data from \"%s\"!", filepath);

        m_data.resize(nEntries);
        for (size_t i = 0; i < nEntries; ++i) {
            float r = static_cast<float>(std::max(0.0, raw[i] * MERL_RED_SCALE));
            float g = static_cast<float>(std::max(0.0, raw[i + nEntries] * MERL_GREEN_SCALE));
            float b = static_cast<float>(std::max(0.0, raw[i + 2 * nEntries] * MERL_BLUE_SCALE));
            m_data[i] = Color3f(r, g, b);
        }
    }

    Color3f eval(const BSDFQueryRecord &bRec) const override {
        /* This is a smooth BRDF -- return zero if the measure
           is wrong, or when queried for illumination on the backside */
        if (bRec.measure != ESolidAngle
            || Frame::cosTheta(bRec.wi) <= 0.0f
            || Frame::cosTheta(bRec.wo) <= 0.0f)
            return Color3f(0.0f);

        // Normalized Half-vector
        Vector3f h = (bRec.wi + bRec.wo).normalized();

        const float pi = std::acos(-1.0f);
        const float halfPi = 0.5f * pi;

        float theta_h = std::acos(clampf(h.z(), 0.0f, 1.0f)); // Angle between h and the surface normal
        float phi_h   = std::atan2(h.y(), h.x()); // azimuthal angle of the half-vector h

        Vector3f diff = rotateVector(bRec.wi, Vector3f(0.0f, 0.0f, 1.0f), -phi_h); // Rotation of wi into the half-vector frame to get theta_d and phi_d
        diff = rotateVector(diff, Vector3f(0.0f, 1.0f, 0.0f), -theta_h);

        float theta_d = std::acos(clampf(diff.z(), -1.0f, 1.0f)); // theta_d MERL parameter
        float phi_d   = std::atan2(diff.y(), diff.x()); // phi_d theta parameter
        if (phi_d < 0.0f)
            phi_d += pi;
        if (phi_d >= pi)
            phi_d -= pi;

        // Angles are turned into the array indices for the 90x90x180 MERL file
        float u_h = clampf(theta_h / halfPi, 0.0f, 1.0f);
        int idx_h = clampi(static_cast<int>(std::sqrt(u_h) * MERL_THETA_H_RES), 0, MERL_THETA_H_RES - 1);
        int idx_d = clampi(static_cast<int>(clampf(theta_d / halfPi, 0.0f, 1.0f) * MERL_THETA_D_RES), 0, MERL_THETA_D_RES - 1);
        int idx_p = clampi(static_cast<int>(clampf(phi_d / pi, 0.0f, 1.0f) * MERL_PHI_D_RES), 0, MERL_PHI_D_RES - 1);

        // Flatten the indeces to access the 1D data vector
        size_t idx = (static_cast<size_t>(idx_h) * MERL_THETA_D_RES + idx_d) * MERL_PHI_D_RES + idx_p;
        return m_data[idx];
    }

    /*
     * Solid-angle density of the directions generated by sample().
     * It is a 50/50 mixture of two strategies:
     *   - cosine-weighted hemisphere (covers the diffuse part)
     *   - Beckmann lobe around the mirror direction (covers the glossy part)
     */
    float pdf(const BSDFQueryRecord &bRec) const override {
        // Zero for the wrong measure or directions below the surface
        if (bRec.measure != ESolidAngle
            || Frame::cosTheta(bRec.wi) <= 0.0f
            || Frame::cosTheta(bRec.wo) <= 0.0f)
            return 0.0f;

        // Half-vector: the microfacet normal that reflects wi into wo
        Vector3f h = (bRec.wi + bRec.wo).normalized();

        // The Beckmann pdf is a density over h. Dividing by 4 (wo . h)
        // is the Jacobian that turns it into a density over wo
        float specPdf = Warp::squareToBeckmannPdf(h, m_alpha)
                        / (4.0f * bRec.wo.dot(h));
        float diffPdf = Warp::squareToCosineHemispherePdf(bRec.wo);

        // Both weights must match the selection probability in sample()
        return 0.5f * diffPdf + 0.5f * specPdf;
    }

    /*
     * Draws wo from the mixture above and returns the sample weight
     * eval * cos(theta_o) / pdf.
     */
    Color3f sample(BSDFQueryRecord &bRec, const Point2f &_sample) const override {
        // Set these first, so the record is valid even if we return early
        bRec.measure = ESolidAngle;
        bRec.eta = 1.0f;    // reflection only, no change of medium

        // The incoming direction is below the surface
        if (Frame::cosTheta(bRec.wi) <= 0.0f)
            return Color3f(0.0f);

        // u.x() chooses the strategy and is then rescaled to [0, 1),
        // so it can be reused to generate the direction
        Point2f u = _sample;
        if (u.x() < 0.5f) {
            // Diffuse strategy
            u.x() *= 2.0f;
            bRec.wo = Warp::squareToCosineHemisphere(u);
        } else {
            // Glossy strategy: sample a microfacet normal, then reflect wi
            u.x() = 2.0f * u.x() - 1.0f;
            Vector3f h = Warp::squareToBeckmann(u, m_alpha);
            bRec.wo = 2.0f * bRec.wi.dot(h) * h - bRec.wi;
        }

        // pdf() is zero if the reflected direction went below the surface
        float pdfVal = pdf(bRec);
        if (pdfVal <= 0.0f)
            return Color3f(0.0f);

        // Divide by the FULL mixture pdf, whichever strategy was chosen
        return eval(bRec) * Frame::cosTheta(bRec.wo) / pdfVal;
    }

    std::string toString() const override {
        return tfm::format(
            "MeasuredBRDF[\n"
            "  filename = \"%s\"\n"
            "]", m_filename);
    }

    EClassType getClassType() const override { return EBSDF; }

private:
    std::string m_filename;
    std::vector<Color3f> m_data;
    float m_alpha;
};

NORI_REGISTER_CLASS(MeasuredBRDF, "measured");
NORI_NAMESPACE_END