//
// Created by stefano on 11/09/26.
//

#include "scene/meshSystem.h"
#include "scene/MeshContainer.h"
#include "tangentGenerator.h"

#include <cstring>
#include <glm/common.hpp>
#include <volk.h>
#include <numeric>
#include <vk_mem_alloc.h>

namespace MeshSystem {
	void setBoundingBox(MeshContainer& meshContainer){
		for(Mesh& m : meshContainer.meshes){
			for(SubMesh s : m.subMeshes){
				size_t lastVertex = s.vertexStart + s.vertexCount;

				for (size_t i = s.vertexStart; i < lastVertex; ++i) {
					const glm::vec3& pos = meshContainer.vertices[i].position;
					m.boundingBox.min = glm::min(m.boundingBox.min, pos);
					m.boundingBox.max = glm::max(m.boundingBox.max, pos);
				}
			}
		}
	}

	// void generateTangents(std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
	// 	std::vector<glm::vec3> tanAccum(vertices.size(), glm::vec3(0.0f));
	// 	std::vector<glm::vec3> bitanAccum(vertices.size(), glm::vec3(0.0f));

	// 	for (size_t i = 0; i + 2 < indices.size(); i += 3) {
	// 		uint32_t i0 = indices[i];
	// 		uint32_t i1 = indices[i + 1];
	// 		uint32_t i2 = indices[i + 2];

	// 		const glm::vec3& p0 = vertices[i0].position;
	// 		const glm::vec3& p1 = vertices[i1].position;
	// 		const glm::vec3& p2 = vertices[i2].position;

	// 		const glm::vec2& uv0 = vertices[i0].uv;
	// 		const glm::vec2& uv1 = vertices[i1].uv;
	// 		const glm::vec2& uv2 = vertices[i2].uv;

	// 		glm::vec3 e1 = p1 - p0;
	// 		glm::vec3 e2 = p2 - p0;
	// 		glm::vec2 duv1 = uv1 - uv0;
	// 		glm::vec2 duv2 = uv2 - uv0;

	// 		float det = duv1.x * duv2.y - duv1.y * duv2.x;
	// 		if (std::abs(det) < 1e-8f) {
	// 			continue; // Skip degenerate UV triangles
	// 		}

	// 		float invDet = 1.0f / det;
	// 		glm::vec3 t = invDet * (duv2.y * e1 - duv1.y * e2);
	// 		glm::vec3 b = invDet * (-duv2.x * e1 + duv1.x * e2);

	// 		tanAccum[i0] += t; tanAccum[i1] += t; tanAccum[i2] += t;
	// 		bitanAccum[i0] += b; bitanAccum[i1] += b; bitanAccum[i2] += b;
	// 	}

	// 	for (size_t i = 0; i < vertices.size(); ++i) {
	// 		const glm::vec3& n = glm::normalize(vertices[i].normal);
	// 		const glm::vec3& t = tanAccum[i];
	// 		const glm::vec3& b = bitanAccum[i];

	// 		float tLenSq = glm::dot(t, t);
	// 		if (tLenSq < 1e-12f) {
	// 			// Fallback tangent perpendicular to n
	// 			glm::vec3 up = (std::abs(n.y) < 0.999f) ? glm::vec3(0.0f, 1.0f, 0.0f)
	// 													: glm::vec3(1.0f, 0.0f, 0.0f);
	// 			glm::vec3 orthoT = glm::normalize(glm::cross(up, n));
	// 			vertices[i].tangent = glm::vec4(orthoT, 1.0f);
	// 			continue;
	// 		}

	// 		glm::vec3 orthoT = glm::normalize(t - n * glm::dot(n, t));
	// 		float handedness = (glm::dot(glm::cross(n, orthoT), b) < 0.0f) ? -1.0f : 1.0f;
	// 		vertices[i].tangent = glm::vec4(orthoT, handedness);
	// 	}
	// }

    std::vector<uint32_t> loadMeshes(const tg3_model &model, const std::vector<uint32_t> &materialIds, MeshContainer &meshVerts) {
		std::vector<Mesh> &meshes = meshVerts.meshes;
		std::vector<uint32_t> meshIds(model.meshes_count);
		const size_t firstMesh = meshes.size();

		// One entry per primitive, in load order: does it need generated tangents?
		std::vector<bool> needsTangents;

		auto componentCount = [](auto type) -> size_t {
			switch (type) {
				case TG3_TYPE_VEC2: return 2;
				case TG3_TYPE_VEC3: return 3;
				case TG3_TYPE_VEC4: return 4;
				default:            return 1;
			}
		};

		// copies one float attribute accessor into meshVerts.vertices at vertOffset
		auto writeAttribute = [&model, &meshVerts, &componentCount]<typename T>(T Vertex::* member, const tg3_str_int_pair* attr) -> void {
			const tg3_accessor *accessor = &model.accessors[attr->value];
			const tg3_buffer_view *bufferView = &model.buffer_views[accessor->buffer_view];
			const tg3_buffer *buffer = &model.buffers[bufferView->buffer];
			const size_t bufferOffset = bufferView->byte_offset + accessor->byte_offset;
			// tightly packed stride comes from the accessor type, not from the destination member
			const size_t stride = bufferView->byte_stride != 0
				? bufferView->byte_stride
				: componentCount(accessor->type) * sizeof(float);

			for (uint64_t idx = 0; idx < accessor->count; idx++) {
				const size_t elementOffset = bufferOffset + idx * stride;
				const float* data = reinterpret_cast<const float*>(buffer->data.data + elementOffset);
				if constexpr (std::is_same<T, glm::vec3>()) {
					meshVerts.vertices[meshVerts.vertOffset + idx].*member = glm::vec3(data[0], data[1], data[2]);
				}
				else if constexpr (std::is_same<T, glm::vec2>()) {
					meshVerts.vertices[meshVerts.vertOffset + idx].*member = glm::vec2(data[0], data[1]);
				}
				else if constexpr (std::is_same<T, glm::vec4>()) {
					meshVerts.vertices[meshVerts.vertOffset + idx].*member = glm::vec4(data[0], data[1], data[2], data[3]);
				}
			}
		};

		// ---- load all gltf mesh and primitive data ----
		for (uint32_t i = 0; i < model.meshes_count; ++i) {
			Mesh mesh;
			const tg3_mesh *tg3mesh = &model.meshes[i];
			mesh.name = tg3mesh->name.data != nullptr ? tg3mesh->name.data : "No Name";

			mesh.subMeshes.resize(tg3mesh->primitives_count);
			for (uint32_t j = 0; j < tg3mesh->primitives_count; j++) {
				const tg3_primitive *primitive = &tg3mesh->primitives[j];
				auto &sub = mesh.subMeshes[j];
				sub.materialId  = materialIds[primitive->material];
				sub.vertexStart = static_cast<uint32_t>(meshVerts.vertOffset);
				sub.vertexCount = 0;
				sub.indexStart  = 0;
				sub.indexCount  = 0;

				bool hasNormal = false, hasUV = false, hasTangent = false;

				// vertex attributes
				for (uint32_t k = 0; k < primitive->attributes_count; k++) {
					const tg3_str_int_pair *attr = &primitive->attributes[k];
					const tg3_accessor *accessor = &model.accessors[attr->value];

					if (strcmp(attr->key.data, "POSITION") == 0) {
						assert(accessor->type == TG3_TYPE_VEC3 && accessor->component_type == TG3_COMPONENT_TYPE_FLOAT);
						assert(meshVerts.vertOffset + accessor->count <= meshVerts.vertices.size() && "Not enough space to load vertices");
						sub.vertexCount = static_cast<uint32_t>(accessor->count);
						writeAttribute(&Vertex::position, attr);
					}
					else if (strcmp(attr->key.data, "NORMAL") == 0) {
						assert(accessor->type == TG3_TYPE_VEC3 && accessor->component_type == TG3_COMPONENT_TYPE_FLOAT);
						writeAttribute(&Vertex::normal, attr);
						hasNormal = true;
					}
					else if (strcmp(attr->key.data, "COLOR_0") == 0) {
						assert(accessor->type == TG3_TYPE_VEC3 || accessor->type == TG3_TYPE_VEC4);
						assert(accessor->component_type == TG3_COMPONENT_TYPE_FLOAT);
						writeAttribute(&Vertex::color, attr);
					}
					else if (strcmp(attr->key.data, "TEXCOORD_0") == 0) {
						assert(accessor->type == TG3_TYPE_VEC2 && accessor->component_type == TG3_COMPONENT_TYPE_FLOAT);
						writeAttribute(&Vertex::uv, attr);
						hasUV = true;
					}
					else if (strcmp(attr->key.data, "TANGENT") == 0) {
						assert(accessor->type == TG3_TYPE_VEC4 && accessor->component_type == TG3_COMPONENT_TYPE_FLOAT);
						writeAttribute(&Vertex::tangent, attr);
						hasTangent = true;
					}
				}
				meshVerts.vertOffset += sub.vertexCount;

				// MikkTSpace needs normals and UVs; skip if the file already has tangents
				needsTangents.push_back(!hasTangent && hasNormal && hasUV);

				// index data (indices stay primitive-local, as in the glTF file)
				if (primitive->indices != -1) {
					const tg3_accessor *accessor = &model.accessors[primitive->indices];
					const tg3_buffer_view *bufferView = &model.buffer_views[accessor->buffer_view];
					const tg3_buffer *buffer = &model.buffers[bufferView->buffer];
					assert(meshVerts.idxOffset + accessor->count <= meshVerts.indices.size() && "Not enough space for indices");

					sub.indexStart = static_cast<uint32_t>(meshVerts.idxOffset);
					sub.indexCount = static_cast<uint32_t>(accessor->count);

					const uint8_t *src = buffer->data.data + bufferView->byte_offset + accessor->byte_offset;
					uint32_t *dst = &meshVerts.indices[meshVerts.idxOffset];

					if (accessor->component_type == TG3_COMPONENT_TYPE_UNSIGNED_INT) {
						memcpy(dst, src, accessor->count * sizeof(uint32_t));
					}
					else if (accessor->component_type == TG3_COMPONENT_TYPE_UNSIGNED_SHORT) {
						const uint16_t *s = reinterpret_cast<const uint16_t *>(src);
						for (uint64_t idx = 0; idx < accessor->count; idx++) dst[idx] = s[idx];
					}
					else if (accessor->component_type == TG3_COMPONENT_TYPE_UNSIGNED_BYTE) {
						for (uint64_t idx = 0; idx < accessor->count; idx++) dst[idx] = src[idx];
					}
					else {
						assert(false && "Unsupported index component type");
					}
					meshVerts.idxOffset += sub.indexCount;
				}
			}

			meshes.push_back(std::move(mesh));
			meshIds[i] = static_cast<uint32_t>(meshes.size());
		}

		// ---- trim the over-allocated buffers down to what was actually loaded ----
		meshVerts.vertices.resize(meshVerts.vertOffset);
		meshVerts.indices.resize(meshVerts.idxOffset);

		setBoundingBox(meshVerts);

		// ---- per-primitive tangent generation, rebuilding the merged buffers ----
		// MikkTSpace may split vertices, so each primitive's ranges change.
		std::vector<Vertex> newVerts;
		std::vector<uint32_t> newIdx;
		newVerts.reserve(meshVerts.vertices.size());
		newIdx.reserve(meshVerts.indices.size());

		size_t primitiveCounter = 0;
		for (size_t m = firstMesh; m < meshes.size(); ++m) {
			for (auto &sm : meshes[m].subMeshes) {
				std::vector<Vertex> v(
					meshVerts.vertices.begin() + sm.vertexStart,
					meshVerts.vertices.begin() + sm.vertexStart + sm.vertexCount);

				std::vector<uint32_t> idx;
				if (sm.indexCount > 0) {
					idx.assign(
						meshVerts.indices.begin() + sm.indexStart,
						meshVerts.indices.begin() + sm.indexStart + sm.indexCount);
				} else {
					// non-indexed primitive: make it indexed so every draw path is the same
					idx.resize(sm.vertexCount);
					std::iota(idx.begin(), idx.end(), 0u);
				}

				if (needsTangents[primitiveCounter++] && !idx.empty()) {
					if (!generateTangents(v, idx)) {
						fmt::print("Tangent generation failed for mesh '{}'\n", meshes[m].name);
					}
				}

				sm.vertexStart = static_cast<uint32_t>(newVerts.size());
				sm.vertexCount = static_cast<uint32_t>(v.size());
				sm.indexStart  = static_cast<uint32_t>(newIdx.size());
				sm.indexCount  = static_cast<uint32_t>(idx.size());

				newVerts.insert(newVerts.end(), v.begin(), v.end());
				newIdx.insert(newIdx.end(), idx.begin(), idx.end());
			}
		}

		meshVerts.vertices   = std::move(newVerts);
		meshVerts.indices    = std::move(newIdx);
		meshVerts.vertOffset = meshVerts.vertices.size();
		meshVerts.idxOffset  = meshVerts.indices.size();

		return meshIds;
	}
}
