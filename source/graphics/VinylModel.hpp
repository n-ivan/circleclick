#pragma once

namespace practice {

class VinylModel {
public:
    VinylModel();
    ~VinylModel();
    VinylModel(const VinylModel&) = delete;
    VinylModel& operator=(const VinylModel&) = delete;

    bool ready() const { return geometry != nullptr; }
    // Draw with the home vertex program and its 400×240 projection already bound.
    void draw() const;

private:
    struct Geometry;
    Geometry* geometry = nullptr;
};

}
