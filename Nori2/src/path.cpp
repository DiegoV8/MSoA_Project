#include <nori/warp.h>
#include <nori/integrator.h>
#include <nori/scene.h>
#include <nori/emitter.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wreorder"
#include <nori/bsdf.h>
#pragma GCC diagnostic pop

NORI_NAMESPACE_BEGIN

class PathTracing: public Integrator {
    public:

    PathTracing(const PropertyList& props) {
        // No parameters this time
    }

    Color3f Li(const Scene* scene, Sampler* sampler, const Ray3f& ray) const {
        Color3f L(0.);

        Intersection its; // Check what it intersects with
        if (!scene->rayIntersect(ray, its)) return scene->getBackground(ray);

        // Check if we have hit a light source (Le)
        if (its.mesh->isEmitter()) {
            // If so: check its information
            const Emitter* l = its.mesh->getEmitter();
        
            // Create the query record for the hit point
            EmitterQueryRecord lRec(l, ray.o, its.p, its.shFrame.n, its.uv);
        
            // Evaluate the emitted radiance
            L = l->eval(lRec);
        } else {

            Vector3f wiLocal = its.toLocal(-ray.d); // Incomind direction to local shading coordinates
            BSDFQueryRecord bRec(wiLocal);
            bRec.uv = its.uv;

            Color3f bsdfWeight = its.mesh->getBSDF()->sample(bRec, sampler->next2D()); // Sample BSDF Materials

            if (!bsdfWeight.isZero()) {
                // RR HERE
                float P = russianRoulette(bsdfWeight, sampler);
                
                if (sampler->next1D() < P) {
                    Ray3f bounceRay(its.p, its.toWorld(bRec.wo));
                    L = Li(scene, sampler, bounceRay) * bsdfWeight / P;
                }
            }
        }

        return L;
    }

    std::string toString() const {
        return "Path Tracing []";
    }

    private:
    // Aux Russian Roulette Function
    float russianRoulette(Color3f w, Sampler* sampler) const {
        return std::min(std::max({w.r(), w.g(), w.b()}), 0.99f);
    } 
};

NORI_REGISTER_CLASS(PathTracing, "path");
NORI_NAMESPACE_END