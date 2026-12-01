// Procedural primitive meshes for the renderer (cylinder, wedge, beveled box, cone, light cone).
#pragma once

#include "core/math.h"

#include <raylib.h>

namespace milly {

// Cylinder along Y (diameter 1, height 1): smooth side normals, sharp caps.
Mesh createCylinderMesh(int sides);

// Wedge (triangular prism): bottom y=-0.5, back z=+0.5, slope from (y=-0.5, z=-0.5) to (y=+0.5, z=+0.5).
Mesh createWedgeMesh();

// Beveled box [-0.5, 0.5]^3 with bevel f: 6 main faces, 12 edge bevels, 8 corner triangles.
Mesh createBevelMesh(float f);

// Closed cone or frustum along Y in unit space [-0.5 .. +0.5]^3.
Mesh createConeShapeMesh(int sides, float topRadius);

// Open frustum along +Z (z = 0 to z = 1) for volumetric light cones.
Mesh createConeMesh(int sides);

} // namespace milly
