#pragma once

#include "decoration/element_shapes.hpp"

namespace autochart {

// The simplest things a show is made of, each a metre large. The first channel lights their lower end and the
// second one their upper end, or the near and the far one of a floor. The site builds the same ones.
ShapePart pieceMesh(std::size_t kind, MeshDetail detail);

// A dot or a line that fades towards its edges.
ShapePart softDot(MeshDetail detail);
ShapePart softLine();

// With a back side for each of its triangles.
ShapePart twoSided(ShapePart part);

}
