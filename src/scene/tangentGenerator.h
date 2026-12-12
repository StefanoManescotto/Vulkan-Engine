#pragma once

#include "scene/MeshContainer.h"
#include <vector>
#include <glm/glm.hpp>

bool generateTangents(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
