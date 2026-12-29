#include <nori/warp.h>
#include <nori/integrator.h>
#include <nori/scene.h>
#include <nori/emitter.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wreorder"
#include <nori/bsdf.h>
#pragma GCC diagnostic pop

NORI_NAMESPACE_BEGIN

class DirectMIS: public Integrator {
    public:

    DirectMIS(const PropertyList& props) {
        // No parameters this time
    }

    Color3f Li(const Scene* scene, Sampler* sampler, const Ray3f& ray) const {
        Color3f Le(0.0f);
        Color3f Lo_ems(0.0f);
        Color3f Lo_mats(0.0f);

        Intersection its;
        if (!scene->rayIntersect(ray, its))
            return scene->getBackground(ray);

        // Direct emission
        if (its.mesh->isEmitter()) {
            const Emitter* l = its.mesh->getEmitter();
            EmitterQueryRecord lRec(l, ray.o, its.p, its.shFrame.n, its.uv);
            Le = l->eval(lRec);
        }

        const BSDF* bsdf = its.mesh->getBSDF();
        Vector3f camLocal = its.toLocal(-ray.d);

        const std::vector<Emitter*>& emitters = scene->getLights();
        float lightSelectPdf = emitters.empty() ? 0.0f : (1.0f / emitters.size());

        // Strategy A: Emitter Sampling (EMS)
        if (!emitters.empty()) {
            float sampleLightPdf = 0.0f;
            const Emitter* emitter = scene->sampleEmitter(sampler->next1D(), sampleLightPdf);

            if (emitter && sampleLightPdf > 0.0f) {
                EmitterQueryRecord lRec(its.p);
                Color3f RadianceOverPdf = emitter->sample(lRec, sampler->next2D(), sampler->next1D());

                if (lRec.pdf > 0.0f && !RadianceOverPdf.isZero()) {
                    Ray3f shadowRay(its.p, lRec.wi, 1e-4f, lRec.dist - 1e-4f);

                    if (!scene->rayIntersect(shadowRay)) {
                        Vector3f lightLocal = its.toLocal(lRec.wi);

                        // Use (camLocal, lightLocal) so bsdf->pdf() matches bsdf->sample()
                        BSDFQueryRecord bRec(camLocal, lightLocal, its.uv, ESolidAngle);
                        Color3f fr = bsdf->eval(bRec);
                        float cosTheta = std::max(0.0f, Frame::cosTheta(lightLocal));

                        float emsPdf = sampleLightPdf * lRec.pdf; // Probability of ems choosing this direction
                        float matsPdf = bsdf->pdf(bRec); // probability off mats having chosen the same one

                        if (emsPdf + matsPdf > 0.0f) {
                            float wEms = emsPdf / (emsPdf + matsPdf);
                            Lo_ems = wEms * (RadianceOverPdf * fr * cosTheta) / sampleLightPdf;
                        }
                    }
                }
            }
        }

        // Strategy B: BSDF / Material Sampling (MATS)
        BSDFQueryRecord bRec(camLocal);
        bRec.uv = its.uv;
        Color3f bsdfWeight = bsdf->sample(bRec, sampler->next2D());

        if (!bsdfWeight.isZero()) {
            float matsPdf = bsdf->pdf(bRec);

            if (matsPdf > 0.0f) {
                Vector3f woWorld = its.toWorld(bRec.wo);
                Ray3f bounceRay(its.p, woWorld);

                Intersection lightIts;
                Color3f LiBounce(0.0f);
                float emsPdf = 0.0f;

                if (!scene->rayIntersect(bounceRay, lightIts)) {
                    LiBounce = scene->getBackground(bounceRay);
                    if (!LiBounce.isZero()) {
                        for (const Emitter* emitter : emitters) {
                            if (emitter->getEmitterType() == EmitterType::EMITTER_ENVIRONMENT) {
                                EmitterQueryRecord lRec(its.p);
                                lRec.wi = woWorld;
                                emsPdf = lightSelectPdf * emitter->pdf(lRec);
                                break;
                            }
                        }
                    }
                } else if (lightIts.mesh->isEmitter()) {
                    // Hit an area emitter
                    const Emitter* emitter = lightIts.mesh->getEmitter();
                    EmitterQueryRecord lRec(emitter, its.p, lightIts.p, lightIts.shFrame.n, lightIts.uv);
                    LiBounce = emitter->eval(lRec);
                    emsPdf = lightSelectPdf * emitter->pdf(lRec);
                }

                if (!LiBounce.isZero()) {
                    float wMats = matsPdf / (emsPdf + matsPdf);
                    Lo_mats = wMats * bsdfWeight * LiBounce;
                }
            }
        }

        return Le + Lo_ems + Lo_mats;
    }

    std::string toString() const {
        return "Direct MIS []";
    }

};

NORI_REGISTER_CLASS(DirectMIS, "direct_mis");
NORI_NAMESPACE_END