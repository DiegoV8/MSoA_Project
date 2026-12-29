#include <nori/warp.h>
#include <nori/integrator.h>
#include <nori/scene.h>
#include <nori/emitter.h>
#include <nori/bsdf.h>

NORI_NAMESPACE_BEGIN

class DirectWhittedIntegrator: public Integrator {
    public:

    DirectWhittedIntegrator(const PropertyList& props) {
    // No parameters this time
    }

    Color3f Li(const Scene* scene, Sampler* sampler, const Ray3f& ray) const {
        Color3f Lo(0.0f);

        Intersection its;
        if (!scene->rayIntersect(ray, its))
            return scene->getBackground(ray);

        const std::vector<Emitter*> lights = scene->getLights();

        for (unsigned int i = 0; i < lights.size(); ++i) {
            const Emitter* em = lights[i];

            EmitterQueryRecord emitterRecord(its.p);
            Color3f Le = em->sample(emitterRecord, sampler->next2D(), 0.0f);
            if (Le.isZero()) continue;

            Ray3f Sray(its.p, emitterRecord.wi, 1e-4f, emitterRecord.dist - 1e-4f);
            if (scene->rayIntersect(Sray)) continue;

            float cosTheta = std::max(0.0f, its.shFrame.n.dot(emitterRecord.wi));
            if (cosTheta <= 0.0f) continue;

            Vector3f wiLocal = its.toLocal(emitterRecord.wi);
            Vector3f woLocal = its.toLocal(-ray.d);
            BSDFQueryRecord bsdfRecord(wiLocal, woLocal, its.uv, ESolidAngle);

            Lo += Le * cosTheta * its.mesh->getBSDF()->eval(bsdfRecord);
        }

        return Lo;
    }

    std::string toString() const {
        return "Direct Whitted Integrator []";
    }
};

NORI_REGISTER_CLASS(DirectWhittedIntegrator, "direct_whitted");
NORI_NAMESPACE_END