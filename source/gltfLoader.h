


#pragma once

#include <string>
#include <vector>
#include <iostream>
#ifndef TINYGLTF_IMPLEMENTATION
#define TINYGLTF_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define TINYGLTF_NO_STB_IMAGE_WRITE
#include <tiny_gltf.h>
#endif
#ifndef GLM_IMPLEMENTATION
#define GLM_IMPLEMENTATION
#define GLM_FORCE_RADIANS
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#endif

#ifndef VERTEX_IMPLEMENTATION
#define VERTEX_IMPLEMENTATION
struct Vertex {
	glm::vec3 pos;
	glm::vec3 normal;
	glm::vec2 uv;
};
#endif

tinygltf::Model loadModel(const std::string& modelPath) {
	tinygltf::Model gltfModel;
	tinygltf::TinyGLTF loader;
	std::string err, warn;

	// Detect file extension to determine which loader to use
	bool ret = false;
	std::string extension = modelPath.substr(modelPath.find_last_of(".") + 1);
	std::transform(extension.begin(), extension.end(), extension.begin(), ::tolower);

	if (extension == "glb") {
		ret = loader.LoadBinaryFromFile(&gltfModel, &err, &warn, modelPath);
	}
	else if (extension == "gltf") {
		ret = loader.LoadASCIIFromFile(&gltfModel, &err, &warn, modelPath);
	}
	else {
		err = "Unsupported file extension: " + extension + ". Expected .gtlf or .glb";
	}

	// Handle errors and warnings
	if (!warn.empty()) {
		std::cout << "glTF warning: " << warn << std::endl;
	}
	if (!err.empty()) {
		std::cout << "glTF error: " << err << std::endl;
	}
	if (!ret) {
		throw std::runtime_error("Failed to load glTF model");
	}
	return gltfModel;
}

const uint8_t* accessorData(const tinygltf::Model& model, int accessorIndex, size_t& stride) {
	const tinygltf::Accessor& accessor = model.accessors[accessorIndex];
	const tinygltf::BufferView& view = model.bufferViews[accessor.bufferView];
	const tinygltf::Buffer& buffer = model.buffers[view.buffer];
	stride = accessor.ByteStride(view);
	return buffer.data.data() + view.byteOffset + accessor.byteOffset;
}

uint32_t readIndex(const uint8_t* p, int componentType) {
	if (componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE) 
		return *p;

	if (componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT) { 
		uint16_t v; 
		memcpy(&v, p, 2); 
		return v; 
	}

	uint32_t v; 
	memcpy(&v, p, 4); 
	return v;
}

glm::mat4 localTransform(const tinygltf::Node& node) {
	if (node.matrix.size() == 16) {
		glm::mat4 m(1.0f);
		for (int i = 0; i < 16; i++) m[i / 4][i % 4] = (float)node.matrix[i]; // column-major
		return m;
	}
	glm::mat4 m(1.0f);
	if (node.translation.size() == 3)
		m = glm::translate(m, glm::vec3(node.translation[0], node.translation[1], node.translation[2]));
	if (node.rotation.size() == 4) // glTF order is x,y,z,w but glm::quat wants w,x,y,z
		m *= glm::mat4_cast(glm::quat((float)node.rotation[3], (float)node.rotation[0], (float)node.rotation[1], (float)node.rotation[2]));
	if (node.scale.size() == 3)
		m = glm::scale(m, glm::vec3(node.scale[0], node.scale[1], node.scale[2]));
	return m;
}

void addPrimitive(const tinygltf::Model& model, const tinygltf::Primitive& prim, const glm::mat4& world,
	std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
	if (prim.mode != TINYGLTF_MODE_TRIANGLES) return;
	if (prim.attributes.count("POSITION") == 0) return;

	const uint32_t firstVertex = (uint32_t)vertices.size();
	const glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(world)));

	// Accessors
	const int posAccessor = prim.attributes.at("POSITION");
	const size_t vertexCount = model.accessors[posAccessor].count;
	size_t posStride = 0, nrmStride = 0, uvStride = 0;
	const uint8_t* posData = accessorData(model, posAccessor, posStride);
	const uint8_t* nrmData = prim.attributes.count("NORMAL") ? accessorData(model, prim.attributes.at("NORMAL"), nrmStride) : nullptr;
	const uint8_t* uvData = prim.attributes.count("TEXCOORD_0") ? accessorData(model, prim.attributes.at("TEXCOORD_0"), uvStride) : nullptr;
	
	// Vertices
	for (size_t i = 0; i < vertexCount; i++) {
		Vertex v{};
		v.normal = glm::vec3(0.0f, 0.0f, 1.0f);
		glm::vec3 pos;
		memcpy(&pos, posData + i * posStride, sizeof(glm::vec3));
		v.pos = glm::vec3(world * glm::vec4(pos, 1.0f));
		if (nrmData) {
			glm::vec3 n;
			memcpy(&n, nrmData + i * nrmStride, sizeof(glm::vec3));
			v.normal = glm::normalize(normalMatrix * n);
		}
		if (uvData) memcpy(&v.uv, uvData + i * uvStride, sizeof(glm::vec2));
		vertices.push_back(v);
	}

	// Indices
	const size_t firstIndex = indices.size();
	if (prim.indices >= 0) {
		size_t idxStride = 0;
		const uint8_t* idxData = accessorData(model, prim.indices, idxStride);
		const int type = model.accessors[prim.indices].componentType;
		for (size_t i = 0; i < model.accessors[prim.indices].count; i++)
			indices.push_back(firstVertex + readIndex(idxData + i * idxStride, type));
	}
	else {
		for (size_t i = 0; i < vertexCount; i++) indices.push_back(firstVertex + (uint32_t)i);
	}

	if (glm::determinant(world) < 0.0f) {
		for (size_t i = firstIndex; i + 2 < indices.size(); i += 3) std::swap(indices[i + 1], indices[i + 2]);
	}
}

void addNode(const tinygltf::Model& model, int nodeIndex, const glm::mat4& parentWorld, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
	const tinygltf::Node& node = model.nodes[nodeIndex];
	const glm::mat4 world = parentWorld * localTransform(node);
	if (node.mesh >= 0) {
		for (const tinygltf::Primitive& prim : model.meshes[node.mesh].primitives)
			addPrimitive(model, prim, world, vertices, indices);
	}
	for (int child : node.children)
		addNode(model, child, world, vertices, indices);
}

bool loadGltf(const std::string& path, std::vector<Vertex>& vertices, std::vector<uint32_t>& indices) {
	tinygltf::TinyGLTF loader;
	tinygltf::Model model;
	std::string err, warn;
	const bool ok = path.ends_with(".glb") ? loader.LoadBinaryFromFile(&model, &err, &warn, path)
		: loader.LoadASCIIFromFile(&model, &err, &warn, path);
	if (!warn.empty()) std::cerr << "glTF warning: " << warn << "\n";
	if (!ok) { std::cerr << "glTF error: " << err << "\n"; return false; }
	if (model.scenes.empty()) return false;

	const int sceneIndex = model.defaultScene >= 0 ? model.defaultScene : 0;
	for (int root : model.scenes[sceneIndex].nodes)
		addNode(model, root, glm::mat4(1.0f), vertices, indices);
	return !vertices.empty();
}
