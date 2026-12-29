#include <nori/warp.h>
#include <nori/integrator.h>
#include <nori/scene.h>
#include <nori/emitter.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wreorder"
#include <nori/bsdf.h>
#pragma GCC diagnostic pop

NORI_NAMESPACE_BEGIN

class DirectMaterialSampling: public Integrator {
    public:

    DirectMaterialSampling(const PropertyList& props) {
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

        Vector3f wiLocal = its.toLocal(-ray.d); // Incomind direction to local shading coordinates
        BSDFQueryRecord bRec(wiLocal);
        bRec.uv = its.uv;

        Color3f bsdfWeight = its.mesh->getBSDF()->sample(bRec, sampler->next2D()); // Sample BSDF Materials

        if (!bsdfWeight.isZero()) {
            // Transform sampled direction to world space and trace bounce ray
            Vector3f woWorld = its.toWorld(bRec.wo);
            Ray3f bounceRay(its.p, woWorld);

            Intersection lightIts;
            Color3f LiBounce(0.0f);

            if (!scene->rayIntersect(bounceRay, lightIts)) {
                // Escaped scene: gather environment/background radiance
                LiBounce = scene->getBackground(bounceRay);
            } else if (lightIts.mesh->isEmitter()) {
                // Hit an area light: evaluate its emitted radiance
                const Emitter* emitter = lightIts.mesh->getEmitter();
                EmitterQueryRecord lRec(emitter, its.p, lightIts.p, lightIts.shFrame.n, lightIts.uv);
                LiBounce = emitter->eval(lRec);
            } // If it hits no light source it stays as 0.0

            Lo = bsdfWeight * LiBounce;
        }

        return Le + Lo;
        
    }

    std::string toString() const {
        return "Direct Material Sampling []";
    }

};

NORI_REGISTER_CLASS(DirectMaterialSampling, "direct_mats");
NORI_NAMESPACE_END