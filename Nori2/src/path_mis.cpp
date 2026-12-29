#include <nori/warp.h>
#include <nori/integrator.h>
#include <nori/scene.h>
#include <nori/emitter.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wreorder"
#include <nori/bsdf.h>
#pragma GCC diagnostic pop

NORI_NAMESPACE_BEGIN

class PathTracingMIS: public Integrator {
    public:

    PathTracingMIS(const PropertyList& props) {
        // No parameters this time
    }

    Color3f Li(const Scene* scene, Sampler* sampler, const Ray3f& ray) const {  
        return Li_rec(scene, sampler, ray, 0.f);
    }

    std::string toString() const {
        return "Path Tracing MIS []";
    }

    private:

    // Survival probability for Russian roulette, from the BSDF sample weight
    float russianRoulette(const Color3f& w) const {
        return std::min(std::max({w.r(), w.g(), w.b()}), 0.99f);
    }

    // prevPdf: solid-angle pdf with which the previous bounce sampled this ray
    Color3f Li_rec(const Scene* scene, Sampler* sampler, const Ray3f& ray, float prevPdf) const {
        Color3f L_nee(0.f);
        Color3f L_rr(0.f);
        
        Intersection its;
        if (!scene->rayIntersect(ray, its)) return scene->getBackground(ray);

        if (its.mesh->isEmitter()) {
            const Emitter* l = its.mesh->getEmitter();
            EmitterQueryRecord lRec(l, ray.o, its.p, its.shFrame.n, its.uv);
            Color3f Le = l->eval(lRec);

            if (prevPdf <= 0.f) return Le;

            float lightSelectPdf = 1.f / scene->getLights().size();
            float emsPdf = lightSelectPdf * l->pdf(lRec);
            return Le * (prevPdf / (prevPdf + emsPdf));
        }

        Vector3f viewerLocal = its.toLocal(-ray.d);
        const BSDF* bsdf = its.mesh->getBSDF();

        BSDFQueryRecord bRec(viewerLocal);
        bRec.uv = its.uv;
        Color3f bsdfWeight = bsdf->sample(bRec, sampler->next2D());
        // if (bsdfWeight.isZero()) return Color3f(0.f);

        bool discrete = (bRec.measure == EDiscrete);

        // NEE with MIS weight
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

                        float emsPdf  = lightSelectPdf * lRec.pdf; // prob. of NEE choosing this direction
                        float matsPdf = bsdf->pdf(nRec);           // prob. of BSDF sampling choosing it
                        float wEms = emsPdf / (emsPdf + matsPdf);

                        L_nee = wEms * radianceOverPdf * fr * cosTheta / lightSelectPdf;
                    }
                }
            }
        }

        // RR
        float P = russianRoulette(bsdfWeight);
        if (sampler->next1D() < P) {
            Ray3f bounceRay(its.p, its.toWorld(bRec.wo));
            float bounceMatsPdf = discrete ? 0.f : bsdf->pdf(bRec); // 0 -> next light counted fully
            L_rr = Li_rec(scene, sampler, bounceRay, bounceMatsPdf) * bsdfWeight / P;
        }

        return L_nee + L_rr;
    }
};

NORI_REGISTER_CLASS(PathTracingMIS, "path_mis");
NORI_NAMESPACE_END