#include "scene_renderer.h"

#include "scene_shaders.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cstring>
#include <numeric>

namespace cr::web {

namespace {

using fx::BlendMode;

struct CameraUBO {
	glm::mat4 viewProj;
	glm::vec4 camPos, camRight, camUp, lightDir;
	glm::vec4 lightPos, lightColor, ambient, fog;
};

struct MeshPush {
	glm::mat4 model;
	glm::vec4 color;
	glm::vec4 emissive;
	glm::ivec4 info;
};

struct ParticlePush {
	glm::vec4 tint;
	glm::vec4 params;
	glm::vec4 up;
	glm::vec4 atlas;
	glm::vec4 base;
	glm::vec4 node[3];
};
static_assert(sizeof(ParticlePush) == 128 && sizeof(MeshPush) <= 128);

struct ParticleInstance {
	glm::vec4 posSize, color, velRot, extra;
};

/// A draw's push block lives in its own slot of one uniform buffer, bound
/// with a dynamic offset: WebGPU has no push constants.
constexpr uint32_t kPushStride = 256;
constexpr uint32_t kPushSize = 128;

// As the native vsd backend (fxforge's vsd_viewport_renderer.cpp).
const glm::vec3 kLightDir = glm::normalize(glm::vec3(0.4f, 1.f, 0.6f));
constexpr float kLightDistance = 14.f;
const glm::vec3 kLightColor(1.f, 0.96f, 0.9f);
constexpr float kLightIntensity = 2.6f;
const glm::vec3 kAmbientColor(0.42f, 0.52f, 0.72f);	// vsd's default
constexpr float kAmbientIntensity = 0.35f;
constexpr float kFogDensity = 0.0016f;

glm::vec3 toLinear(const glm::vec3& c)
{
	return glm::pow(glm::max(c, glm::vec3(0.f)), glm::vec3(2.2f));
}

glm::vec3 untonemapped(const glm::vec3& c)
{
	const glm::vec3 l = glm::min(toLinear(c), glm::vec3(0.95f));
	return l / (glm::vec3(1.f) - l);
}

bool writesDepth(BlendMode blend)
{
	return blend == BlendMode::Cutout;
}

/// Colour blending for -1 (opaque) or a BlendMode, as Renderer3D's blendTarget().
wgpu::BlendState blendState(int blend, bool& enabled)
{
	using F = wgpu::BlendFactor;
	wgpu::BlendState b{};
	b.color = { wgpu::BlendOperation::Add, F::One, F::Zero };
	b.alpha = { wgpu::BlendOperation::Add, F::One, F::OneMinusSrcAlpha };
	enabled = blend >= 0 && BlendMode(blend) != BlendMode::Cutout;
	if (!enabled) return b;
	switch (BlendMode(blend)) {
	case BlendMode::Alpha:
		b.color = { wgpu::BlendOperation::Add, F::SrcAlpha, F::OneMinusSrcAlpha };
		break;
	case BlendMode::Additive:
		b.color = { wgpu::BlendOperation::Add, F::SrcAlpha, F::One };
		b.alpha.dstFactor = F::One;
		break;
	case BlendMode::Premultiplied:
		b.color = { wgpu::BlendOperation::Add, F::One, F::OneMinusSrcAlpha };
		break;
	case BlendMode::Multiply:
		b.color = { wgpu::BlendOperation::Add, F::Dst, F::Zero };
		b.alpha = { wgpu::BlendOperation::Add, F::Zero, F::One };
		break;
	case BlendMode::Screen:
		b.color = { wgpu::BlendOperation::Add, F::One, F::OneMinusSrc };
		break;
	case BlendMode::Subtract:
		b.color = { wgpu::BlendOperation::ReverseSubtract, F::SrcAlpha, F::One };
		b.alpha = { wgpu::BlendOperation::Add, F::Zero, F::One };
		break;
	case BlendMode::Cutout: break;
	}
	return b;
}

} // namespace

struct SceneRenderer::Impl {
	struct Texture {
		wgpu::Texture tex;
		wgpu::BindGroup group;
	};
	struct Model {
		std::weak_ptr<const fx::Model> source;
		wgpu::Buffer vertices, indices;
		std::vector<std::unique_ptr<Texture>> images;
	};
	enum class Kind : uint8_t { Mesh, Sprites, MeshParticles };
	/// One draw, worked out in prepare().
	struct Draw {
		wgpu::RenderPipeline pipeline;
		Kind kind;
		Model* model;	///< null for sprites
		const wgpu::BindGroup* texture;
		uint32_t push;	///< byte offset of its push slot
		uint32_t first, count;	///< index range (meshes), vertices (sprites)
		int32_t baseVertex;
		uint32_t firstInstance, instances;
	};
	struct MeshCmd {
		Model* model;
		const fx::ModelPrimitive* prim;
		MeshPush push;
		const wgpu::BindGroup* texture;
		bool body;		///< vsd's: lit by bodyFS
		bool opaque;
		BlendMode blend;
		float depth;
	};

	Gpu* gpu = nullptr;
	wgpu::ShaderModule module;
	wgpu::BindGroupLayout frameLayout, texLayout;
	wgpu::PipelineLayout layout;
	wgpu::RenderPipeline line, meshOpaque, body, particleMeshSolid;
	std::array<wgpu::RenderPipeline, fx::kBlendModeCount> meshPipe, particlePipe, particleMeshPipe;
	wgpu::Sampler sampler;
	std::unique_ptr<Texture> white;

	wgpu::Buffer camera, joints, pushes, instances, lines;
	size_t jointsCapacity = 0, pushesCapacity = 0, instancesCapacity = 0, linesCapacity = 0;
	wgpu::BindGroup frameGroup;
	bool frameGroupStale = true;

	std::map<std::string, std::unique_ptr<Texture>> particleTextures;
	std::map<const fx::Model*, std::unique_ptr<Model>> models;
	std::map<std::pair<const fx::Model*, int>, std::pair<std::weak_ptr<const fx::Model>, bool>> opaqueImages;
	uint64_t assetGeneration = 0;

	// this frame
	std::vector<Draw> draws;
	std::vector<uint8_t> pushData;
	uint32_t lineCount = 0;
	size_t lineDrawIndex = 0;	///< lines go in after the body meshes

	void build();
	wgpu::RenderPipeline pipeline(const char* label, Kind kind, const char* vs, const char* fs, int blend, bool depthWrite,
		bool lineList = false);
	wgpu::Buffer buffer(size_t bytes, wgpu::BufferUsage usage, const char* label);
	void ensure(wgpu::Buffer& buf, size_t& capacity, size_t bytes, wgpu::BufferUsage usage, const char* label);
	std::unique_ptr<Texture> texture(const fx::ModelImage& img, bool srgb);
	Texture* particleTexture(const std::string& name, fx::AssetCache& assets);
	Model* model(const std::shared_ptr<const fx::Model>& m);
	bool opaqueImage(const std::shared_ptr<const fx::Model>& m, int image);
	bool drawnByVsd(const fx::MeshDraw& md, const fx::MeshNodeDraw& nd);
	uint32_t push(const void* data, size_t size);
};

wgpu::Buffer SceneRenderer::Impl::buffer(size_t bytes, wgpu::BufferUsage usage, const char* label)
{
	wgpu::BufferDescriptor d{};
	d.label = label;
	d.size = (bytes + 3) & ~size_t(3);
	d.usage = usage | wgpu::BufferUsage::CopyDst;
	return gpu->device().CreateBuffer(&d);
}

void SceneRenderer::Impl::ensure(wgpu::Buffer& buf, size_t& capacity, size_t bytes, wgpu::BufferUsage usage, const char* label)
{
	if (buf && capacity >= bytes) return;
	capacity = std::max(bytes, capacity * 2);
	buf = buffer(capacity, usage, label);
}

wgpu::RenderPipeline SceneRenderer::Impl::pipeline(const char* label, Kind kind, const char* vs, const char* fs, int blend,
	bool depthWrite, bool lineList)
{
	// vertex layouts, as Renderer3D's
	const std::array<wgpu::VertexAttribute, 2> lineAttrs{ {
		{ nullptr, wgpu::VertexFormat::Float32x3, offsetof(fx::LineVertex, pos), 0 },
		{ nullptr, wgpu::VertexFormat::Float32x4, offsetof(fx::LineVertex, color), 1 },
	} };
	const std::array<wgpu::VertexAttribute, 5> meshAttrs{ {
		{ nullptr, wgpu::VertexFormat::Float32x3, offsetof(fx::ModelVertex, pos), 0 },
		{ nullptr, wgpu::VertexFormat::Float32x3, offsetof(fx::ModelVertex, normal), 1 },
		{ nullptr, wgpu::VertexFormat::Float32x2, offsetof(fx::ModelVertex, uv), 2 },
		{ nullptr, wgpu::VertexFormat::Uint16x4, offsetof(fx::ModelVertex, joints), 3 },
		{ nullptr, wgpu::VertexFormat::Float32x4, offsetof(fx::ModelVertex, weights), 4 },
	} };
	auto instanceAttrs = [](uint32_t loc) {
		return std::array<wgpu::VertexAttribute, 4>{ {
			{ nullptr, wgpu::VertexFormat::Float32x4, offsetof(ParticleInstance, posSize), loc },
			{ nullptr, wgpu::VertexFormat::Float32x4, offsetof(ParticleInstance, color), loc + 1 },
			{ nullptr, wgpu::VertexFormat::Float32x4, offsetof(ParticleInstance, velRot), loc + 2 },
			{ nullptr, wgpu::VertexFormat::Float32x4, offsetof(ParticleInstance, extra), loc + 3 },
		} };
	};
	const auto spriteAttrs = instanceAttrs(0);
	const auto meshInstanceAttrs = instanceAttrs(3);

	std::array<wgpu::VertexBufferLayout, 2> buffers{};
	uint32_t bufferCount = 1;
	if (lineList) {
		buffers[0] = { nullptr, wgpu::VertexStepMode::Vertex, sizeof(fx::LineVertex), lineAttrs.size(), lineAttrs.data() };
	} else if (kind == Kind::Sprites) {
		buffers[0] = { nullptr, wgpu::VertexStepMode::Instance, sizeof(ParticleInstance), spriteAttrs.size(), spriteAttrs.data() };
	} else if (kind == Kind::MeshParticles) {
		// the particle shader reads position, normal and uv only
		buffers[0] = { nullptr, wgpu::VertexStepMode::Vertex, sizeof(fx::ModelVertex), 3, meshAttrs.data() };
		buffers[1] = { nullptr, wgpu::VertexStepMode::Instance, sizeof(ParticleInstance), meshInstanceAttrs.size(),
			meshInstanceAttrs.data() };
		bufferCount = 2;
	} else {
		buffers[0] = { nullptr, wgpu::VertexStepMode::Vertex, sizeof(fx::ModelVertex), meshAttrs.size(), meshAttrs.data() };
	}

	bool blending = false;
	const wgpu::BlendState bs = blendState(blend, blending);
	wgpu::ColorTargetState target{};
	target.format = gpu->format();
	target.blend = blending ? &bs : nullptr;
	wgpu::FragmentState fragment{};
	fragment.module = module;
	fragment.entryPoint = fs;
	fragment.targetCount = 1;
	fragment.targets = &target;
	wgpu::DepthStencilState ds{};
	ds.format = Gpu::kDepthFormat;
	ds.depthWriteEnabled = depthWrite ? wgpu::OptionalBool::True : wgpu::OptionalBool::False;
	ds.depthCompare = wgpu::CompareFunction::LessEqual;

	wgpu::RenderPipelineDescriptor d{};
	d.label = label;
	d.layout = layout;
	d.vertex.module = module;
	d.vertex.entryPoint = vs;
	d.vertex.bufferCount = bufferCount;
	d.vertex.buffers = buffers.data();
	d.primitive.topology = lineList ? wgpu::PrimitiveTopology::LineList : wgpu::PrimitiveTopology::TriangleList;
	d.primitive.cullMode = wgpu::CullMode::None;
	d.depthStencil = &ds;
	d.multisample.count = Gpu::kSamples;
	d.fragment = &fragment;
	return gpu->device().CreateRenderPipeline(&d);
}

void SceneRenderer::Impl::build()
{
	const wgpu::Device& dev = gpu->device();
	module = shaderModule(dev, "scene", kSceneWgsl);
	std::array<wgpu::BindGroupLayoutEntry, 3> fe{};
	fe[0].binding = 0;
	fe[0].visibility = wgpu::ShaderStage::Vertex | wgpu::ShaderStage::Fragment;
	fe[0].buffer.type = wgpu::BufferBindingType::Uniform;
	fe[0].buffer.minBindingSize = sizeof(CameraUBO);
	fe[1].binding = 1;
	fe[1].visibility = wgpu::ShaderStage::Vertex;
	fe[1].buffer.type = wgpu::BufferBindingType::ReadOnlyStorage;
	fe[2].binding = 2;
	fe[2].visibility = wgpu::ShaderStage::Vertex | wgpu::ShaderStage::Fragment;
	fe[2].buffer.type = wgpu::BufferBindingType::Uniform;
	fe[2].buffer.hasDynamicOffset = true;
	fe[2].buffer.minBindingSize = kPushSize;
	wgpu::BindGroupLayoutDescriptor fd{};
	fd.entryCount = fe.size();
	fd.entries = fe.data();
	frameLayout = dev.CreateBindGroupLayout(&fd);

	std::array<wgpu::BindGroupLayoutEntry, 2> te{};
	te[0].binding = 0;
	te[0].visibility = wgpu::ShaderStage::Fragment;
	te[0].texture.sampleType = wgpu::TextureSampleType::Float;
	te[0].texture.viewDimension = wgpu::TextureViewDimension::e2D;
	te[1].binding = 1;
	te[1].visibility = wgpu::ShaderStage::Fragment;
	te[1].sampler.type = wgpu::SamplerBindingType::Filtering;
	wgpu::BindGroupLayoutDescriptor td{};
	td.entryCount = te.size();
	td.entries = te.data();
	texLayout = dev.CreateBindGroupLayout(&td);

	const wgpu::BindGroupLayout layouts[2] = { frameLayout, texLayout };
	wgpu::PipelineLayoutDescriptor pld{};
	pld.bindGroupLayoutCount = 2;
	pld.bindGroupLayouts = layouts;
	layout = dev.CreatePipelineLayout(&pld);

	wgpu::SamplerDescriptor sd{};
	sd.magFilter = wgpu::FilterMode::Linear;
	sd.minFilter = wgpu::FilterMode::Linear;
	sd.addressModeU = wgpu::AddressMode::Repeat;
	sd.addressModeV = wgpu::AddressMode::Repeat;
	sampler = dev.CreateSampler(&sd);

	fx::ModelImage px;
	px.width = px.height = 1;
	px.rgba = { 255, 255, 255, 255 };
	white = texture(px, false);

	line = pipeline("lines", Kind::Mesh, "lineVS", "lineFS", int(BlendMode::Alpha), false, true);
	meshOpaque = pipeline("mesh opaque", Kind::Mesh, "meshVS", "meshFS", -1, true);
	body = pipeline("body", Kind::Mesh, "meshVS", "bodyFS", -1, true);
	for (int b = 0; b < fx::kBlendModeCount; ++b) {
		const bool dw = writesDepth(BlendMode(b));
		meshPipe[size_t(b)] = pipeline("mesh", Kind::Mesh, "meshVS", "meshFS", b, dw);
		particlePipe[size_t(b)] = pipeline("sprites", Kind::Sprites, "particleVS", "particleFS", b, dw);
		particleMeshPipe[size_t(b)] = pipeline("mesh particles", Kind::MeshParticles, "particleMeshVS", "particleMeshFS", b, dw);
	}
	particleMeshSolid = pipeline("solid mesh particles", Kind::MeshParticles, "particleMeshVS", "particleMeshFS",
		int(BlendMode::Alpha), true);

	camera = buffer(sizeof(CameraUBO), wgpu::BufferUsage::Uniform, "camera");
}

std::unique_ptr<SceneRenderer::Impl::Texture> SceneRenderer::Impl::texture(const fx::ModelImage& img, bool srgb)
{
	if (img.width <= 0 || img.height <= 0 || img.rgba.size() < size_t(img.width) * size_t(img.height) * 4) return nullptr;
	auto t = std::make_unique<Texture>();
	const uint32_t w = uint32_t(img.width), h = uint32_t(img.height);
	wgpu::TextureDescriptor td{};
	td.size = { w, h, 1 };
	td.format = srgb ? wgpu::TextureFormat::RGBA8UnormSrgb : wgpu::TextureFormat::RGBA8Unorm;
	td.usage = wgpu::TextureUsage::TextureBinding | wgpu::TextureUsage::CopyDst;
	t->tex = gpu->device().CreateTexture(&td);
	wgpu::TexelCopyTextureInfo dst{};
	dst.texture = t->tex;
	wgpu::TexelCopyBufferLayout layoutInfo{};
	layoutInfo.bytesPerRow = w * 4;
	layoutInfo.rowsPerImage = h;
	const wgpu::Extent3D extent{ w, h, 1 };
	gpu->queue().WriteTexture(&dst, img.rgba.data(), size_t(w) * h * 4, &layoutInfo, &extent);

	std::array<wgpu::BindGroupEntry, 2> e{};
	e[0].binding = 0;
	e[0].textureView = t->tex.CreateView();
	e[1].binding = 1;
	e[1].sampler = sampler;
	wgpu::BindGroupDescriptor bgd{};
	bgd.layout = texLayout;
	bgd.entryCount = e.size();
	bgd.entries = e.data();
	t->group = gpu->device().CreateBindGroup(&bgd);
	return t;
}

SceneRenderer::Impl::Texture* SceneRenderer::Impl::particleTexture(const std::string& name, fx::AssetCache& assets)
{
	auto it = particleTextures.find(name);
	if (it == particleTextures.end()) {
		std::shared_ptr<const fx::ModelImage> img = assets.texture(name);
		it = particleTextures.emplace(name, img ? texture(*img, false) : nullptr).first;
	}
	return it->second ? it->second.get() : white.get();
}

SceneRenderer::Impl::Model* SceneRenderer::Impl::model(const std::shared_ptr<const fx::Model>& m)
{
	auto it = models.find(m.get());
	if (it != models.end() && !it->second->source.expired()) return it->second.get();
	if (m->vertices.empty() || m->indices.empty()) return nullptr;
	auto g = std::make_unique<Model>();
	g->source = m;
	const size_t vb = m->vertices.size() * sizeof(fx::ModelVertex), ib = m->indices.size() * sizeof(uint32_t);
	g->vertices = buffer(vb, wgpu::BufferUsage::Vertex, "model vertices");
	g->indices = buffer(ib, wgpu::BufferUsage::Index, "model indices");
	gpu->queue().WriteBuffer(g->vertices, 0, m->vertices.data(), vb);
	gpu->queue().WriteBuffer(g->indices, 0, m->indices.data(), ib);
	for (const fx::ModelImage& img : m->images) g->images.push_back(texture(img, true));
	Model* raw = g.get();
	models[m.get()] = std::move(g);
	return raw;
}

bool SceneRenderer::Impl::opaqueImage(const std::shared_ptr<const fx::Model>& m, int image)
{
	const auto key = std::make_pair(m.get(), image);
	auto it = opaqueImages.find(key);
	if (it != opaqueImages.end() && !it->second.first.expired()) return it->second.second;
	bool opaque = true;
	if (image < int(m->images.size())) {
		const std::vector<uint8_t>& rgba = m->images[size_t(image)].rgba;
		for (size_t i = 3; i < rgba.size(); i += 4)
			if (rgba[i] < 255) {
				opaque = false;
				break;
			}
	}
	opaqueImages[key] = { m, opaque };
	return opaque;
}

// fxforge's VsdViewportRenderer::drawnByVsd, without glass (drawn here as
// Renderer3D draws it: see-through by its glass amount).
bool SceneRenderer::Impl::drawnByVsd(const fx::MeshDraw& md, const fx::MeshNodeDraw& nd)
{
	if (!md.model || md.unlit || md.emissive > 0.f || md.glass > 0.f || md.blend != BlendMode::Alpha || md.tint.a < 0.999f)
		return false;
	const fx::Model& m = *md.model;
	if (nd.mesh < 0 || nd.mesh >= int(m.meshes.size()) || nd.jointOffset >= 0) return false;
	const fx::ModelMesh& mesh = m.meshes[size_t(nd.mesh)];
	if (mesh.primitives.empty()) return false;
	for (const fx::ModelPrimitive& p : mesh.primitives) {
		if (p.skinned || p.indexCount < 3) return false;
		if (p.material >= 0 && p.material < int(m.materials.size())) {
			const fx::ModelMaterial& mat = m.materials[size_t(p.material)];
			if (mat.doubleSided || mat.blend || mat.baseColor.a < 0.999f || glm::any(glm::greaterThan(mat.emissive, glm::vec3(0.f))))
				return false;
			if (mat.baseColorImage >= 0 && !opaqueImage(md.model, mat.baseColorImage)) return false;
		}
	}
	return true;
}

uint32_t SceneRenderer::Impl::push(const void* data, size_t size)
{
	const uint32_t offset = uint32_t(pushData.size());
	pushData.resize(offset + kPushStride, 0);
	std::memcpy(pushData.data() + offset, data, std::min<size_t>(size, kPushSize));
	return offset;
}

SceneRenderer::SceneRenderer() : m_impl(std::make_unique<Impl>()) {}
SceneRenderer::~SceneRenderer() = default;

bool SceneRenderer::init(Gpu& gpu, std::string& error)
{
	if (!gpu.device()) {
		error = "no WebGPU device";
		return false;
	}
	m_impl->gpu = &gpu;
	m_impl->build();
	return true;
}

void SceneRenderer::prepare(const SceneFrame& frame)
{
	Impl& r = *m_impl;
	const fx::RenderList& list = *frame.list;
	fx::AssetCache& assets = *frame.assets;
	const fx::OrbitCamera& cam = *frame.camera;
	const wgpu::Queue& queue = r.gpu->queue();
	r.draws.clear();
	r.pushData.clear();
	m_drawCalls = 0;

	if (assets.generation() != r.assetGeneration) {
		r.particleTextures.clear();
		r.assetGeneration = assets.generation();
	}
	for (auto it = r.models.begin(); it != r.models.end();)
		it = it->second->source.expired() ? r.models.erase(it) : std::next(it);

	// camera: fxforge's projection flips Y for Vulkan; WebGPU's clip space is
	// y-up, as OpenGL's, so it flips back
	const float aspect = frame.height ? float(frame.width) / float(frame.height) : 1.f;
	const glm::mat4 view = cam.view();
	const glm::mat4 flip = glm::scale(glm::mat4(1.f), glm::vec3(1.f, -1.f, 1.f));
	CameraUBO ubo;
	ubo.viewProj = flip * cam.projection(aspect) * view;
	const glm::vec3 eye = cam.position();
	ubo.camPos = glm::vec4(eye, 1.f);
	ubo.camRight = glm::vec4(view[0][0], view[1][0], view[2][0], 0.f);
	ubo.camUp = glm::vec4(view[0][1], view[1][1], view[2][1], 0.f);
	ubo.lightDir = glm::vec4(kLightDir, 0.f);
	ubo.lightPos = glm::vec4(cam.target + kLightDir * kLightDistance, kLightIntensity);
	ubo.lightColor = glm::vec4(kLightColor, 0.f);
	ubo.ambient = glm::vec4(kAmbientColor, kAmbientIntensity);
	ubo.fog = glm::vec4(untonemapped(frame.background), kFogDensity);
	queue.WriteBuffer(r.camera, 0, &ubo, sizeof(ubo));

	const size_t jointBytes = std::max<size_t>(list.joints.size(), 1) * sizeof(glm::mat4);
	if (!r.joints || r.jointsCapacity < jointBytes) {
		r.ensure(r.joints, r.jointsCapacity, jointBytes, wgpu::BufferUsage::Storage, "joints");
		r.frameGroupStale = true;
	}
	if (!list.joints.empty()) queue.WriteBuffer(r.joints, 0, list.joints.data(), list.joints.size() * sizeof(glm::mat4));

	// meshes
	std::vector<Impl::MeshCmd> meshes;
	for (const fx::MeshDraw& md : list.meshes) {
		if (!md.model) continue;
		Impl::Model* g = r.model(md.model);
		if (!g) continue;
		const fx::Model& m = *md.model;
		for (const fx::MeshNodeDraw& nd : md.nodes) {
			if (nd.mesh < 0 || nd.mesh >= int(m.meshes.size())) continue;
			const bool body = r.drawnByVsd(md, nd);
			for (const fx::ModelPrimitive& p : m.meshes[size_t(nd.mesh)].primitives) {
				Impl::MeshCmd c{};
				c.model = g;
				c.prim = &p;
				const fx::ModelMaterial* mat = p.material >= 0 && p.material < int(m.materials.size()) ? &m.materials[size_t(p.material)] : nullptr;
				const glm::vec4 base = mat ? mat->baseColor : glm::vec4(1.f);
				glm::vec4 color = base * md.tint;
				if (md.blend == BlendMode::Alpha) color.a *= 1.f - md.glass;
				const glm::vec3 emissive = (mat ? mat->emissive : glm::vec3(0.f)) + glm::vec3(color) * md.emissive;
				const int jointOffset = p.skinned && nd.jointOffset >= 0 && nd.jointCount > 0 ? nd.jointOffset : -1;
				// vsd's material colour: the glTF base (linear) times the tint (picked on screen)
				if (body) color = glm::vec4(glm::vec3(base) * toLinear(glm::vec3(md.tint)), 1.f);
				c.push = { nd.world, color, glm::vec4(emissive * md.tint.a, md.unlit ? 1.f : 0.f),
					glm::ivec4(jointOffset, int(md.blend), jointOffset >= 0 ? nd.jointCount : 0, 0) };
				c.body = body;
				c.blend = md.blend;
				c.opaque = body || md.blend == BlendMode::Cutout
					|| (md.blend == BlendMode::Alpha && color.a >= 0.999f && !(mat && mat->blend));
				c.texture = &r.white->group;
				if (mat && mat->baseColorImage >= 0 && mat->baseColorImage < int(g->images.size()) && g->images[size_t(mat->baseColorImage)])
					c.texture = &g->images[size_t(mat->baseColorImage)]->group;
				c.depth = (ubo.viewProj * nd.world * glm::vec4((m.boundsMin + m.boundsMax) * 0.5f, 1.f)).w;
				meshes.push_back(c);
			}
		}
	}
	// vsd's meshes, then opaque, then transparent back to front
	std::stable_sort(meshes.begin(), meshes.end(), [](const Impl::MeshCmd& a, const Impl::MeshCmd& b) {
		if (a.body != b.body) return a.body;
		if (a.opaque != b.opaque) return a.opaque;
		if (!a.opaque) return a.depth > b.depth;
		return false;
	});
	r.lineDrawIndex = 0;
	for (const Impl::MeshCmd& c : meshes) {
		Impl::Draw d{};
		d.pipeline = c.body ? r.body : c.opaque && c.blend != BlendMode::Cutout ? r.meshOpaque : r.meshPipe[size_t(c.blend)];
		d.kind = Impl::Kind::Mesh;
		d.model = c.model;
		d.texture = c.texture;
		d.push = r.push(&c.push, sizeof(c.push));
		d.first = c.prim->firstIndex;
		d.count = c.prim->indexCount;
		d.baseVertex = c.prim->vertexOffset;
		d.instances = 1;
		r.draws.push_back(d);
		if (c.body) r.lineDrawIndex = r.draws.size();
	}

	// particles
	std::vector<ParticleInstance> inst;
	inst.reserve(list.particles.size());
	std::vector<uint32_t> order;
	std::vector<float> depth;
	std::vector<glm::mat4> globals;
	for (const fx::ParticleBatch& b : list.batches) {
		if (b.count == 0 || b.first + b.count > list.particles.size()) continue;
		order.resize(b.count);
		std::iota(order.begin(), order.end(), uint32_t(b.first));
		if (b.blend == BlendMode::Alpha || b.blend == BlendMode::Premultiplied) {
			depth.resize(list.particles.size());
			for (uint32_t i : order) depth[i] = glm::dot(list.particles[i].pos - eye, list.particles[i].pos - eye);
			std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t c) { return depth[a] > depth[c]; });
		}
		ParticlePush pp{};
		pp.tint = b.tint;
		pp.params = glm::vec4(b.stretch, float(int(b.blend)), float(int(b.orient)), float(int(b.shading)));
		pp.up = glm::vec4(b.up, b.emissive);
		pp.atlas = glm::vec4(float(std::max(b.tilesX, 1)), float(std::max(b.tilesY, 1)), b.softEdge, 0.f);
		Impl::Model* g = b.mesh ? r.model(b.mesh) : nullptr;

		const uint32_t start = uint32_t(inst.size());
		auto write = [&](uint32_t i) {
			const fx::ParticleVisual& v = list.particles[i];
			glm::vec4 turn(v.vel, v.rotation);
			if (g) {
				const glm::quat q = fx::meshParticleRotation(b.orient, v.vel, v.rotation, v.id, b.up);
				turn = glm::vec4(q.x, q.y, q.z, q.w);
			}
			inst.push_back({ glm::vec4(v.pos, v.size), v.color, turn, glm::vec4(v.frame, v.erosion, fx::particleRandom(v.id), 0.f) });
		};

		if (!g) {
			for (uint32_t i : order) write(i);
			Impl::Draw d{};
			d.pipeline = r.particlePipe[size_t(b.blend)];
			d.kind = Impl::Kind::Sprites;
			d.texture = &r.particleTexture(b.texture, assets)->group;
			d.push = r.push(&pp, sizeof(pp));
			d.count = 6;
			d.firstInstance = start;
			d.instances = uint32_t(inst.size()) - start;
			r.draws.push_back(d);
			continue;
		}

		// Alpha mesh particles at full alpha go first, writing depth; the
		// fading ones follow, back to front, and only test it.
		const bool split = b.blend == BlendMode::Alpha && b.shading != fx::ParticleShading::Rim && b.tint.a >= 0.999f;
		auto solid = [&](uint32_t i) { return list.particles[i].color.a >= 0.999f; };
		uint32_t solidCount = 0;
		if (split) {
			for (uint32_t i : order)
				if (solid(i)) write(i);
			solidCount = uint32_t(inst.size()) - start;
		}
		for (uint32_t i : order)
			if (!split || !solid(i)) write(i);
		const uint32_t total = uint32_t(inst.size()) - start;

		const fx::Model& m = *b.mesh;
		m.globals(m.restPose(), globals);
		auto parts = [&](uint32_t first, uint32_t count, bool solidRun) {
			if (!count) return;
			for (size_t n = 0; n < m.nodes.size(); ++n) {
				const fx::ModelNode& node = m.nodes[n];
				if (node.mesh < 0 || size_t(node.mesh) >= m.meshes.size()) continue;
				const glm::mat4 rows = glm::transpose(node.skin >= 0 ? glm::mat4(1.f) : globals[n]);
				for (const fx::ModelPrimitive& p : m.meshes[size_t(node.mesh)].primitives) {
					const fx::ModelMaterial* mat = p.material >= 0 && p.material < int(m.materials.size()) ? &m.materials[size_t(p.material)] : nullptr;
					ParticlePush part = pp;
					part.base = mat ? mat->baseColor : glm::vec4(1.f);
					part.node[0] = rows[0];
					part.node[1] = rows[1];
					part.node[2] = rows[2];
					const bool seeThrough = part.base.a < 0.999f || (mat && mat->blend);
					Impl::Draw d{};
					d.pipeline = solidRun && !seeThrough ? r.particleMeshSolid : r.particleMeshPipe[size_t(b.blend)];
					d.kind = Impl::Kind::MeshParticles;
					d.model = g;
					d.texture = &r.white->group;
					if (mat && mat->baseColorImage >= 0 && mat->baseColorImage < int(g->images.size()) && g->images[size_t(mat->baseColorImage)])
						d.texture = &g->images[size_t(mat->baseColorImage)]->group;
					d.push = r.push(&part, sizeof(part));
					d.first = p.firstIndex;
					d.count = p.indexCount;
					d.baseVertex = p.vertexOffset;
					d.firstInstance = first;
					d.instances = count;
					r.draws.push_back(d);
				}
			}
		};
		parts(start, solidCount, true);
		parts(start + solidCount, total - solidCount, false);
	}
	const size_t instBytes = std::max<size_t>(inst.size(), 1) * sizeof(ParticleInstance);
	r.ensure(r.instances, r.instancesCapacity, instBytes, wgpu::BufferUsage::Vertex, "particles");
	if (!inst.empty()) queue.WriteBuffer(r.instances, 0, inst.data(), inst.size() * sizeof(ParticleInstance));

	// lines
	r.lineCount = frame.lines ? uint32_t(frame.lines->size()) : 0;
	if (r.lineCount) {
		const size_t bytes = r.lineCount * sizeof(fx::LineVertex);
		r.ensure(r.lines, r.linesCapacity, bytes, wgpu::BufferUsage::Vertex, "lines");
		// WriteBuffer wants a multiple of 4 bytes; a LineVertex is 28
		queue.WriteBuffer(r.lines, 0, frame.lines->data(), bytes);
	}

	// push slots, and the frame's bind group over them
	if (r.pushData.empty()) r.pushData.resize(kPushStride, 0);
	if (!r.pushes || r.pushesCapacity < r.pushData.size()) {
		r.ensure(r.pushes, r.pushesCapacity, r.pushData.size(), wgpu::BufferUsage::Uniform, "push slots");
		r.frameGroupStale = true;
	}
	queue.WriteBuffer(r.pushes, 0, r.pushData.data(), r.pushData.size());
	if (r.frameGroupStale) {
		std::array<wgpu::BindGroupEntry, 3> e{};
		e[0].binding = 0;
		e[0].buffer = r.camera;
		e[0].size = sizeof(CameraUBO);
		e[1].binding = 1;
		e[1].buffer = r.joints;
		e[1].size = r.jointsCapacity & ~size_t(63);
		e[2].binding = 2;
		e[2].buffer = r.pushes;
		e[2].size = kPushSize;
		wgpu::BindGroupDescriptor bgd{};
		bgd.layout = r.frameLayout;
		bgd.entryCount = e.size();
		bgd.entries = e.data();
		r.frameGroup = r.gpu->device().CreateBindGroup(&bgd);
		r.frameGroupStale = false;
	}
}

void SceneRenderer::record(const wgpu::RenderPassEncoder& pass)
{
	Impl& r = *m_impl;
	if (!r.frameGroup) return;
	const wgpu::RenderPipeline* bound = nullptr;
	const Impl::Model* boundModel = nullptr;
	const wgpu::BindGroup* boundTex = nullptr;
	bool instancesBound = false;
	uint32_t boundPush = UINT32_MAX;

	auto drawLines = [&] {
		if (!r.lineCount) return;
		pass.SetPipeline(r.line);
		pass.SetBindGroup(0, r.frameGroup, 1, &(boundPush = 0));
		pass.SetBindGroup(1, r.white->group);
		pass.SetVertexBuffer(0, r.lines, 0, r.lineCount * sizeof(fx::LineVertex));
		pass.Draw(r.lineCount);
		++m_drawCalls;
		bound = &r.line;
		boundModel = nullptr;
		boundTex = &r.white->group;
		instancesBound = false;
	};

	for (size_t i = 0; i < r.draws.size(); ++i) {
		if (i == r.lineDrawIndex) drawLines();
		const Impl::Draw& d = r.draws[i];
		if (!d.instances) continue;
		if (bound != &d.pipeline) {
			pass.SetPipeline(d.pipeline);
			bound = &d.pipeline;
		}
		if (boundPush != d.push) {
			pass.SetBindGroup(0, r.frameGroup, 1, &d.push);
			boundPush = d.push;
		}
		if (boundTex != d.texture) {
			pass.SetBindGroup(1, *d.texture);
			boundTex = d.texture;
		}
		if (d.kind == Impl::Kind::Sprites) {
			pass.SetVertexBuffer(0, r.instances);
			boundModel = nullptr;
			instancesBound = false;
			pass.Draw(6, d.instances, 0, d.firstInstance);
			++m_drawCalls;
			continue;
		}
		if (boundModel != d.model) {
			pass.SetVertexBuffer(0, d.model->vertices);
			pass.SetIndexBuffer(d.model->indices, wgpu::IndexFormat::Uint32);
			boundModel = d.model;
		}
		if (d.kind == Impl::Kind::MeshParticles && !instancesBound) {
			pass.SetVertexBuffer(1, r.instances);
			instancesBound = true;
		}
		pass.DrawIndexed(d.count, d.instances, d.first, d.baseVertex, d.firstInstance);
		++m_drawCalls;
	}
	if (r.lineDrawIndex >= r.draws.size()) drawLines();
}

} // namespace cr::web
