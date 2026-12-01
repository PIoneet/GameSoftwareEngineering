#include "stdafx.h"
#include "Gltf.h"
#include "Json.h"

#include <fstream>
#include <sstream>
#include <cstdlib>
#include <cstring>

namespace
{
	// ── 액세서 읽기 ──

	int ComponentSize(int componentType)
	{
		switch (componentType)
		{
		case 5120: case 5121: return 1;   // BYTE, UNSIGNED_BYTE
		case 5122: case 5123: return 2;   // SHORT, UNSIGNED_SHORT
		case 5125: case 5126: return 4;   // UNSIGNED_INT, FLOAT

		default:              return 0;
		}
	}

	int ComponentCount(const std::string& type)
	{
		if (type == "SCALAR") return 1;
		if (type == "VEC2")   return 2;
		if (type == "VEC3")   return 3;
		if (type == "VEC4")   return 4;
		if (type == "MAT4")   return 16;

		return 0;
	}

	// 액세서가 가리키는 바이트 구간의 시작. 범위를 벗어나면 0.
	const unsigned char* AccessorData(const JsonValue& root, const std::vector<unsigned char>& bin,
	                                  int accessor, int& outCount, int& outComps, int& outCompType)
	{
		const JsonValue* accessors = root.Arr("accessors");

		if (accessors == 0 || accessor < 0 || accessor >= (int)accessors->arr.size())
			return 0;

		const JsonValue& a = accessors->arr[accessor];

		outCount    = a.Int("count");
		outComps    = ComponentCount(a.Str("type"));
		outCompType = a.Int("componentType");

		int compSize = ComponentSize(outCompType);

		if (outComps == 0 || compSize == 0)
			return 0;

		const JsonValue* views = root.Arr("bufferViews");
		int              bv    = a.Int("bufferView", -1);

		if (views == 0 || bv < 0 || bv >= (int)views->arr.size())
			return 0;

		// byteStride 는 이 파일들에 없다 (전수 확인). 촘촘하다고 보고 읽는다.
		size_t offset = (size_t)views->arr[bv].Int("byteOffset")
		              + (size_t)a.Int("byteOffset");

		size_t need = (size_t)outCount * outComps * compSize;

		if (offset + need > bin.size())
			return 0;

		return bin.data() + offset;
	}

	// float 로 풀어 담는다. UNSIGNED_SHORT 색은 0~65535 를 0~1 로 정규화한다
	// (FORMAT.md §3 — COLOR_0 은 색이 아니라 배율이다).
	bool ReadFloats(const JsonValue& root, const std::vector<unsigned char>& bin,
	                int accessor, std::vector<float>& out)
	{
		int count = 0, comps = 0, ct = 0;

		const unsigned char* p = AccessorData(root, bin, accessor, count, comps, ct);

		if (p == 0)
			return false;

		out.resize((size_t)count * comps);

		for (int i = 0; i < count * comps; ++i)
		{
			switch (ct)
			{
			case 5126:  out[i] = ((const float*)p)[i];                              break;
			case 5123:  out[i] = (float)((const unsigned short*)p)[i] / 65535.0f;   break;
			case 5121:  out[i] = (float)p[i] / 255.0f;                              break;

			default:    out[i] = 0.0f;                                              break;
			}
		}

		return true;
	}

	bool ReadBytes(const JsonValue& root, const std::vector<unsigned char>& bin,
	               int accessor, std::vector<unsigned char>& out)
	{
		int count = 0, comps = 0, ct = 0;

		const unsigned char* p = AccessorData(root, bin, accessor, count, comps, ct);

		if (p == 0 || ct != 5121)
			return false;

		out.assign(p, p + (size_t)count * comps);

		return true;
	}

	bool ReadIndices(const JsonValue& root, const std::vector<unsigned char>& bin,
	                 int accessor, std::vector<unsigned int>& out)
	{
		int count = 0, comps = 0, ct = 0;

		const unsigned char* p = AccessorData(root, bin, accessor, count, comps, ct);

		if (p == 0)
			return false;

		out.resize(count);

		for (int i = 0; i < count; ++i)
		{
			if      (ct == 5123) out[i] = ((const unsigned short*)p)[i];
			else if (ct == 5125) out[i] = ((const unsigned int*)p)[i];
			else if (ct == 5121) out[i] = p[i];
			else                 out[i] = 0;
		}

		return true;
	}

	std::string DirOf(const char* path)
	{
		std::string s(path);
		size_t      cut = s.find_last_of("/\\");

		return (cut == std::string::npos) ? std::string() : s.substr(0, cut + 1);
	}

	bool ReadWholeFile(const std::string& path, std::vector<unsigned char>& out)
	{
		std::ifstream f(path.c_str(), std::ios::binary);

		if (!f)
			return false;

		f.seekg(0, std::ios::end);
		std::streamoff len = f.tellg();
		f.seekg(0, std::ios::beg);

		if (len <= 0)
			return false;

		out.resize((size_t)len);
		f.read((char*)out.data(), len);

		return true;
	}
}


// ─────────────────────────────────────────────────────────────────────────
//  GltfModel
// ─────────────────────────────────────────────────────────────────────────

bool GltfModel::Load(const char* path)
{
	m_Loaded = false;
	m_Error.clear();

	m_Meshes.clear();
	m_Materials.clear();
	m_Nodes.clear();
	m_Skins.clear();
	m_Animations.clear();

	std::vector<unsigned char> text;

	if (!ReadWholeFile(path, text))
	{
		m_Error = "gltf 파일을 열 수 없음";
		return false;
	}

	text.push_back('\0');

	JsonValue root;

	if (!JsonParseText((const char*)text.data(), root) || root.kind != JsonValue::OBJ)
	{
		m_Error = "JSON 파싱 실패";
		return false;
	}

	// ── .bin ──
	// 버퍼는 하나뿐이고 uri 로 옆 파일을 가리킨다 (FORMAT.md §1, GLTF_SEPARATE).
	std::vector<unsigned char> bin;

	const JsonValue* buffers = root.Arr("buffers");

	if (buffers != 0 && !buffers->arr.empty())
	{
		std::string uri = buffers->arr[0].Str("uri");

		if (uri.empty() || !ReadWholeFile(DirOf(path) + uri, bin))
		{
			m_Error = "bin 파일을 열 수 없음";
			return false;
		}
	}

	// ── 머티리얼 ──
	const JsonValue* mats = root.Arr("materials");

	if (mats != 0)
	{
		for (size_t i = 0; i < mats->arr.size(); ++i)
		{
			const JsonValue& m = mats->arr[i];

			GltfMaterial out;
			out.name = m.Str("name");

			const JsonValue* pbr = m.Find("pbrMetallicRoughness");

			if (pbr != 0 && pbr->kind == JsonValue::OBJ)
			{
				const JsonValue* bc = pbr->Arr("baseColorFactor");

				if (bc != 0)
				{
					for (size_t k = 0; k < bc->arr.size() && k < 4; ++k)
						out.baseColor[k] = (float)bc->arr[k].n;
				}

				out.roughness = (float)pbr->Num("roughnessFactor", 1.0);
			}

			const JsonValue* em = m.Arr("emissiveFactor");

			if (em != 0)
			{
				for (size_t k = 0; k < em->arr.size() && k < 3; ++k)
					out.emissive[k] = (float)em->arr[k].n;
			}

			m_Materials.push_back(out);
		}
	}

	// ── 메시 ──
	const JsonValue* meshes = root.Arr("meshes");

	if (meshes != 0)
	{
		for (size_t i = 0; i < meshes->arr.size(); ++i)
		{
			const JsonValue& m = meshes->arr[i];

			GltfMesh out;
			out.name = m.Str("name");

			const JsonValue* prims = m.Arr("primitives");

			if (prims != 0)
			{
				for (size_t k = 0; k < prims->arr.size(); ++k)
				{
					const JsonValue& p = prims->arr[k];

					// TRIANGLES 뿐이다. 다른 모드가 나오면 통째로 건너뛴다.
					if (p.Int("mode", 4) != 4)
						continue;

					const JsonValue* at = p.Find("attributes");

					if (at == 0 || at->kind != JsonValue::OBJ)
						continue;

					GltfPrimitive prim;
					prim.material = p.Int("material", -1);

					ReadFloats(root, bin, at->Int("POSITION", -1), prim.position);
					ReadFloats(root, bin, at->Int("NORMAL",   -1), prim.normal);
					ReadFloats(root, bin, at->Int("COLOR_0",  -1), prim.color);
					ReadFloats(root, bin, at->Int("WEIGHTS_0", -1), prim.weights);
					ReadBytes (root, bin, at->Int("JOINTS_0",  -1), prim.joints);

					ReadIndices(root, bin, p.Int("indices", -1), prim.indices);

					if (prim.position.empty() || prim.indices.empty())
						continue;

					out.prims.push_back(prim);
				}
			}

			m_Meshes.push_back(out);
		}
	}

	// ── 노드 ──
	const JsonValue* nodes = root.Arr("nodes");

	if (nodes != 0)
	{
		for (size_t i = 0; i < nodes->arr.size(); ++i)
		{
			const JsonValue& n = nodes->arr[i];

			GltfNode out;

			out.name = n.Str("name");
			out.mesh = n.Int("mesh", -1);
			out.skin = n.Int("skin", -1);

			const JsonValue* t = n.Arr("translation");
			const JsonValue* r = n.Arr("rotation");
			const JsonValue* s = n.Arr("scale");

			if (t != 0) for (size_t k = 0; k < t->arr.size() && k < 3; ++k) out.translation[k] = (float)t->arr[k].n;
			if (r != 0) for (size_t k = 0; k < r->arr.size() && k < 4; ++k) out.rotation[k]    = (float)r->arr[k].n;
			if (s != 0) for (size_t k = 0; k < s->arr.size() && k < 3; ++k) out.scale[k]       = (float)s->arr[k].n;

			const JsonValue* ch = n.Arr("children");

			if (ch != 0)
			{
				for (size_t k = 0; k < ch->arr.size(); ++k)
					out.children.push_back((int)ch->arr[k].n);
			}

			m_Nodes.push_back(out);
		}
	}

	// ── 스킨 ──
	const JsonValue* skins = root.Arr("skins");

	if (skins != 0)
	{
		for (size_t i = 0; i < skins->arr.size(); ++i)
		{
			const JsonValue& sk = skins->arr[i];

			GltfSkin out;

			const JsonValue* js = sk.Arr("joints");

			if (js != 0)
			{
				for (size_t k = 0; k < js->arr.size(); ++k)
					out.joints.push_back((int)js->arr[k].n);
			}

			ReadFloats(root, bin, sk.Int("inverseBindMatrices", -1), out.inverseBind);

			m_Skins.push_back(out);
		}
	}

	// ── 애니메이션 ──
	const JsonValue* anims = root.Arr("animations");

	if (anims != 0)
	{
		for (size_t i = 0; i < anims->arr.size(); ++i)
		{
			const JsonValue& an = anims->arr[i];

			GltfAnimation out;
			out.name = an.Str("name");

			const JsonValue* samplers = an.Arr("samplers");
			const JsonValue* channels = an.Arr("channels");

			if (samplers == 0 || channels == 0)
				continue;

			for (size_t k = 0; k < channels->arr.size(); ++k)
			{
				const JsonValue& ch = channels->arr[k];
				const JsonValue* tg = ch.Find("target");

				if (tg == 0 || tg->kind != JsonValue::OBJ)
					continue;

				int si = ch.Int("sampler", -1);

				if (si < 0 || si >= (int)samplers->arr.size())
					continue;

				const JsonValue& sm = samplers->arr[si];

				GltfChannel c;

				c.node = tg->Int("node", -1);

				std::string path = tg->Str("path");

				if      (path == "rotation")    c.path = GLTF_ROTATION;
				else if (path == "scale")       c.path = GLTF_SCALE;
				else if (path == "translation") c.path = GLTF_TRANSLATION;
				else                            continue;   // weights — 쓰지 않는다

				c.step = (sm.Str("interpolation") == "STEP");

				if (!ReadFloats(root, bin, sm.Int("input",  -1), c.times) ||
				    !ReadFloats(root, bin, sm.Int("output", -1), c.values))
					continue;

				if (c.node < 0 || c.times.empty())
					continue;

				for (size_t t = 0; t < c.times.size(); ++t)
					if (c.times[t] > out.duration)
						out.duration = c.times[t];

				out.channels.push_back(c);
			}

			m_Animations.push_back(out);
		}
	}

	m_Loaded = !m_Meshes.empty();

	if (!m_Loaded)
		m_Error = "읽을 메시가 없음";

	return m_Loaded;
}

int GltfModel::FindAnimation(const char* name) const
{
	if (name == 0)
		return -1;

	for (size_t i = 0; i < m_Animations.size(); ++i)
		if (m_Animations[i].name == name)
			return (int)i;

	return -1;
}

int GltfModel::FindNode(const char* name) const
{
	if (name == 0)
		return -1;

	for (size_t i = 0; i < m_Nodes.size(); ++i)
		if (m_Nodes[i].name == name)
			return (int)i;

	return -1;
}

int GltfModel::FindMesh(const char* name) const
{
	if (name == 0)
		return -1;

	for (size_t i = 0; i < m_Meshes.size(); ++i)
		if (m_Meshes[i].name == name)
			return (int)i;

	return -1;
}
