#include <nori/warp.h>
#include <nori/integrator.h>
#include <nori/scene.h>
#include <nori/emitter.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wreorder"
#include <nori/bsdf.h>
#pragma GCC diagnostic pop

NORI_NAMESPACE_BEGIN

class DirectEmitterSampling: public Integrator {
    public:

    DirectEmitterSampling(const PropertyList& props) {
        // No parameters this time
    }

    Color3f Li(const Scene* scene, Sampler* sampler, const Ray3f& ray) const {
        Color3f Lo(0.);
        Color3f Le(0.);

        Intersection its; // Check what it intersects with
        if (!scene->rayIntersect(ray, its)) return scene->getBackground(ray);

        // Check if we have hit a light source (Le)
        if (its.mesh->isEmitter()) {
            // If so: check its information
            const Emitter* l = its.mesh->getEmitter();
        
            // Create the query record for the hit point
            EmitterQueryRecord lRec(l, ray.o, its.p, its.shFrame.n, its.uv);
        
            // Evaluate the emitted radiance
            Le = l->eval(lRec);
        }

        // We get all the emitters in the scene
        const std::vector<Emitter *> &emitters = scene->getLights();
        
        if (!emitters.empty()) { // If there are no emitters this will return Le, which will be 0.

            // Probability of choosing any single light uniformly
            float lightSelectPdf = 0.0f;
            const Emitter *emitter = scene->sampleEmitter(sampler->next1D(), lightSelectPdf);

            if (emitter && lightSelectPdf > 0.0f) {
                EmitterQueryRecord lRec(its.p);
                Color3f RadianceOverPdf = emitter->sample(lRec, sampler->next2D(), sampler->next1D());

                if (lRec.pdf > 0.0f && !RadianceOverPdf.isZero()) {
                    Ray3f shadowRay(its.p, lRec.wi, 1e-4f, lRec.dist - 1e-4f);

                    if (!scene->rayIntersect(shadowRay)) {
                        Vector3f woLocal = its.toLocal(-ray.d);
                        Vector3f wiLocal = its.toLocal(lRec.wi);

                        // Falta pasar a coords locales

                        BSDFQueryRecord bRec(wiLocal, woLocal, its.uv, ESolidAngle);
                        Color3f fr = its.mesh->getBSDF()->eval(bRec);

                        float cosTheta = std::max(0.0f, Frame::cosTheta(wiLocal));

                        // RadianceOverPdf already includes / lRec.pdf
                        Lo = (RadianceOverPdf * fr * cosTheta) / lightSelectPdf;
                    }
                }
            }
        }

        return Le + Lo;
    }

    std::string toString() const {
        return "Direct Emitter Sampling []";
    }

};

NORI_REGISTER_CLASS(DirectEmitterSampling, "direct_ems");
NORI_NAMESPACE_END