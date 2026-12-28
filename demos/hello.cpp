// The smallest useful demo. Copy this file, change the names on the last line, rebuild.
#include "engine.h"
using namespace facet;

class Hello : public Demo {
    MeshRef shape, floor;

public:
    void init(Engine& e) override {
        // 1. Describe a solid as a distance function: negative inside, positive outside.
        Field f;
        f.dist = [](vec3 p) {
            float ring = sdf::torus(sdf::rotX(p, PI / 2), 1.0f, 0.32f);
            float cube = sdf::box(p, {0.62f, 0.62f, 0.62f}, 0.06f);
            return sdf::smoothUnite(ring, sdf::subtract(cube, sdf::sphere(p, 0.78f)), 0.12f);
        };
        // 2. Give it a material (this runs once per vertex).
        f.material = [](vec3 p, vec3) {
            Material m;
            m.color = mix(vec3(0.9f, 0.25f, 0.08f), vec3(0.95f, 0.7f, 0.25f), saturate(p.y * 0.5f + 0.5f));
            m.rough = 0.28f; m.metal = 1;
            return m;
        };
        // 3. Choose the maths that turns it into polygons.
        MeshSettings s;
        s.mesher = Mesher::DualContouring;
        s.simplify = 0.04f;
        shape = e.renderer.createMesh(polygonize(f, AABB{{-1.4f, -1.4f, -0.8f}, {1.4f, 1.4f, 0.8f}}, 96, s));

        Material ground; ground.color = {0.32f, 0.33f, 0.35f}; ground.rough = 0.3f;
        floor = e.renderer.createMesh(makePlane(200, 1, ground));

        // 4. Set the mood.
        e.env.sunElevation = 16; e.env.sunAzimuth = 60; e.env.clouds = 0.5f;
        e.camera.fov = 45;
    }
    bool tour(Engine&, float t, Camera& c) override { // the automatic camera (press C)
        c.pos = {std::sin(t * 0.2f) * 5.5f, 2.2f, std::cos(t * 0.2f) * 5.5f};
        c.lookAtPoint({0, 1.45f, 0});
        return true;
    }
    void update(Engine& e, float) override { // 5. Every frame: draw things.
        e.renderer.draw(floor);
        e.renderer.draw(shape, Instance::make({0, 1.6f, 0}, 1, e.time * 0.5f));
    }
};
FACET_DEMO(Hello, "hello", "Hello Facet", 8)
