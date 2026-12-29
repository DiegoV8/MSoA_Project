#include <nori/warp.h>
#include <nori/integrator.h>
#include <nori/scene.h>
#include <nori/emitter.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wreorder"
#include <nori/bsdf.h>
#pragma GCC diagnostic pop

NORI_NAMESPACE_BEGIN

class PathTracingNEE: public Integrator {
    public:

    PathTracingNEE(const PropertyList& props) {
        // No parameters this time
    }

    Color3f Li(const Scene* scene, Sampler* sampler, const Ray3f& ray) const {
        return Li_rec(scene, sampler, ray, true);
    }

    std::string toString() const {
        return "Path Tracing NEE []";
    }

    private:

    // Survival probability for Russian roulette, from the BSDF sample weight
    float russianRoulette(const Color3f& w) const {
        return std::min(std::max({w.r(), w.g(), w.b()}), 0.99f);
    }

    // countEmission: false if the previous bounce already did NEE
    Color3f Li_rec(const Scene* scene, Sampler* sampler, const Ray3f& ray, bool countEmission) const {
        Intersection its;
        if (!scene->rayIntersect(ray, its)) return scene->getBackground(ray);

        // Light hit only countS it if NEE could not have sampled it
        if (its.mesh->isEmitter()) {
            if (!countEmission) return Color3f(0.f);
            const Emitter* l = its.mesh->getEmitter();
            EmitterQueryRecord lRec(l, ray.o, its.p, its.shFrame.n, its.uv);
            return l->eval(lRec);
        }

        Vector3f viewerLocal = its.toLocal(-ray.d);
        const BSDF* bsdf = its.mesh->getBSDF();

        // Sample the BSDF
        BSDFQueryRecord bRec(viewerLocal);
        bRec.uv = its.uv;
        Color3f bsdfWeight = bsdf->sample(bRec, sampler->next2D());
        if (bsdfWeight.isZero()) return Color3f(0.f);

        bool discrete = (bRec.measure == EDiscrete);

        // NEE
        Color3f L_nee(0.f);
        if (!discrete && !scene->getLights().empty()) {
            float lightSelectPdf = 0.f;
            const Emitter* emitter = scene->sampleEmitter(sampler->next1D(), lightSelectPdf);

            if (emitter && lightSelectPdf > 0.f) {
                EmitterQueryRecord lRec(its.p);
                Color3f radianceOverPdf = emitter->sample(lRec, sampler->next2D(), sampler->next1D());

                if (lRec.pdf > 0.f && !radianceOverPdf.isZero()) {
                    Ray3f shadowRay(its.p, lRec.wi, 1e-4f, lRec.dist - 1e-4f);
                    if (!scene->rayIntersect(shadowRay)) {
                        Vector3f lightLocal = its.toLocal(lRec.wi);
                        BSDFQueryRecord nRec(viewerLocal, lightLocal, its.uv, ESolidAngle);
                        Color3f fr = bsdf->eval(nRec);
                        float cosTheta = std::max(0.f, Frame::cosTheta(lightLocal));
                        L_nee = radianceOverPdf * fr * cosTheta / lightSelectPdf;
                    }
                }
            }
        }

        // RR
        Color3f L_rr(0.f);
        float P = russianRoulette(bsdfWeight);
        if (sampler->next1D() < P) {
            Ray3f bounceRay(its.p, its.toWorld(bRec.wo));
            // Next light hit counts only if this bounce was perfectly specular
            L_rr = Li_rec(scene, sampler, bounceRay, discrete) * bsdfWeight / P;
        }

        return L_nee + L_rr;
    }
};

NORI_REGISTER_CLASS(PathTracingNEE, "path_nee");
NORI_NAMESPACE_END