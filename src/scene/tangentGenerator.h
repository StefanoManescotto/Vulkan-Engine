#pragma once

#include <vector>
#include <glm/glm.hpp>

struct Vertex;

bool generateTangents(std::vector<Vertex>& vertices, std::vector<uint32_t>& indices);
