#pragma once

// The 3D picture of the browser build: fxforge's render list drawn with
// WebGPU, as the native build's vsd backend draws it.
//
// The native vsd backend splits a frame in two. vsd-render draws the solid,
// lit meshes (HDR, a key light, ambient, fog, Reinhard tonemap, sRGB), and
// fxforge's Renderer3D draws everything else on top in display values. This
// renderer keeps that split in one pass: the meshes vsd would take go through
// a "body" shader that does vsd's lighting, tonemap and encode itself (no
// shadows), and the rest goes through a port of Renderer3D's fx.slang
// (blend modes, skinning, sprites, mesh particles, lines).

#include "web_gpu.h"

#include <core/player.h>
#include <render/camera.h>
#include <render/line_vertex.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace cr::web {

struct SceneFrame {
	const fx::RenderList* list = nullptr;
	fx::AssetCache* assets = nullptr;
	const fx::OrbitCamera* camera = nullptr;
	const std::vector<fx::LineVertex>* lines = nullptr;	///< may be null
	glm::vec3 background{ 0.f };	///< display colour behind the scene
	uint32_t width = 0, height = 0;	///< the pass's pixels
};

class SceneRenderer {
public:
	SceneRenderer();
	~SceneRenderer();

	bool init(Gpu& gpu, std::string& error);

	/// Uploads what the frame needs; before record(), in the same frame.
	void prepare(const SceneFrame& frame);
	/// Draws into the frame's pass (Gpu::pass()).
	void record(const wgpu::RenderPassEncoder& pass);

	size_t drawCalls() const { return m_drawCalls; }

	struct Impl;

private:
	std::unique_ptr<Impl> m_impl;
	size_t m_drawCalls = 0;
};

} // namespace cr::web
