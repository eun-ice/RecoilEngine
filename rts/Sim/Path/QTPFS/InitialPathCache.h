/* This file is part of the Spring engine (GPL v2 or later), see LICENSE.html */
#pragma once

// POSIX cache for local launches, included by PathManager.cpp.
#include <bit>
#include <cstdio>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <type_traits>
#include "zlib.h"
#include "Game/GameVersion.h"
#include <cstdlib>
#include "Map/ReadMap.h"
#include "Sim/Misc/GroundBlockingObjectMap.h"
#include "Sim/Misc/YardmapStatusEffectsMap.h"
#include "Game/GameSetup.h"

namespace QTPFS {
	// No live layer, registry, allocator or object pointers survive the reload.
	struct InitialLayer {
		struct Node {
			uint32_t number, index, children, count;
			unsigned short xmin, xmax, zmin, zmax;
			float cost;
		};
		std::vector<Node> nodes;
		std::vector<INode::NeighbourPoints> edges;
		std::vector<SpeedBinType> squares;
		uint32_t leaves = 0, open = 0, closed = 0;

		bool Capture(const NodeLayer& layer) {
			const auto count = layer.GetNodeCount();
			if (count != layer.GetMaxNodesAlloced())
				return false;
			for (size_t i = 0; i < layer.nodeIndcs.size(); ++i)
				if (layer.nodeIndcs[i] != POOL_TOTAL_SIZE - i - 1)
					return false;
			leaves = layer.numLeafNodes;
			open = layer.numOpenNodes;
			closed = layer.numClosedNodes;
			squares.reserve(layer.mapSquareStatusCache.size() * NodeLayer::NODE_CACHE_SECTOR_SIZE);
			for (const auto& sector: layer.mapSquareStatusCache)
				for (const auto& square: sector)
					squares.push_back(square.bin);
			nodes.reserve(count);
			size_t total = 0;
			for (int i = 0; i < count; ++i)
				total += layer.GetPoolNode(i)->neighbours.size();
			edges.reserve(total);
			for (int i = 0; i < count; ++i) {
				const auto& n = *layer.GetPoolNode(i);
				nodes.push_back({n.nodeNumber, n.index, n.childBaseIndex, uint32_t(n.neighbours.size()),
					n._xmin, n._xmax, n._zmin, n._zmax, n.moveCostAvg});
				for (const auto& edge: n.neighbours)
					edges.push_back(edge);
			}
			return true;
		}

		bool Valid(unsigned roots) const {
			if (nodes.size() < roots || leaves > nodes.size() || open > nodes.size() || closed > nodes.size())
				return false;
			size_t remaining = edges.size();
			for (size_t i = 0; i < nodes.size(); ++i) {
				const auto& n = nodes[i];
				if ((n.index & INode::NODE_INDEX_MASK) != i || n.count > remaining ||
					n.xmin >= n.xmax || n.zmin >= n.zmax || n.xmax > mapDims.mapx || n.zmax > mapDims.mapy)
					return false;
				if (n.children != UINT32_MAX && (n.children <= i || size_t(n.children) + 4 > nodes.size()))
					return false;
				remaining -= n.count;
			}
			for (const auto& e: edges)
				if (e.nodeId < 0 || size_t(e.nodeId) >= nodes.size())
					return false;
			return remaining == 0;
		}

		void Restore(NodeLayer& layer) const {
			layer.numLeafNodes = leaves;
			layer.numOpenNodes = open;
			layer.numClosedNodes = closed;
			size_t index = 0;
			for (auto& sector: layer.mapSquareStatusCache)
				for (auto& square: sector)
					square.bin = squares[index++];
			layer.maxNodesAlloced = nodes.size();
			layer.nodeIndcs.resize(POOL_TOTAL_SIZE - nodes.size());
			size_t first = 0;
			for (size_t i = 0; i < nodes.size(); ++i) {
				if (i % NodeLayer::POOL_CHUNK_SIZE == 0)
					layer.poolNodes[i / NodeLayer::POOL_CHUNK_SIZE].resize(NodeLayer::POOL_CHUNK_SIZE);
				auto& n = *layer.GetPoolNode(i);
				const auto& src = nodes[i];
				n.nodeNumber = src.number;
				n.index = src.index;
				n.childBaseIndex = src.children;
				n._xmin = src.xmin;
				n._xmax = src.xmax;
				n._zmin = src.zmin;
				n._zmax = src.zmax;
				n.moveCostAvg = src.cost;
				if (src.count != 0)
					n.neighbours.assign(edges.begin() + first, edges.begin() + first + src.count);
				first += src.count;
			}
		}
	};

	static bool ReadPathInputs(std::vector<uint32_t>& out) {
		const int w = mapDims.mapx, h = mapDims.mapy;
		if (size_t(w) * h > 4u * 1024 * 1024)
			return false;
		out.reserve(w * h * 2);
		out.push_back(w);
		out.push_back(h);
		out.push_back(moveDefHandler.GetCheckSum());
		auto add = [&](float f) { out.push_back(std::bit_cast<uint32_t>(f)); };
		const auto& rules = mapInfo->pfs.qtpfs_constants;
		out.push_back(rules.minNodeSizeX);
		out.push_back(rules.minNodeSizeZ);
		out.push_back(rules.maxNodeDepth);
		out.push_back(rules.numSpeedModBins);
		add(rules.minSpeedModVal);
		add(rules.maxSpeedModVal);
		const auto* heights = readMap->GetMaxHeightMapSynced();
		const auto* slopes = readMap->GetSlopeMapSynced();
		const auto* terrain = readMap->GetTypeMapSynced();
		for (int i = 0; i < mapDims.hmapx * mapDims.hmapy; ++i) {
			add(slopes[i]);
			out.push_back(terrain[i]);
		}
		const ObjectCollisionMapHelper yard;
		for (int i = 0; i < w*h; ++i) {
			if (!std::isfinite(heights[i]))
				return false;
			add(heights[i]);
			const auto cell = groundBlockingObjectMap.GetCellUnsafeConst(i);
			if (cell.size() == 0 && !yard.IsExitOnlyAt(i % w, i / w))
				continue;
			// Tag the location explicitly; object ids vary with the seed.
			out.push_back(0x7fc00000);
			out.push_back(i);
			out.push_back(yard.IsExitOnlyAt(i % w, i / w));
			out.push_back(cell.size());
			for (size_t j = 0; j < cell.size(); ++j) {
				const CSolidObject& ob = *cell[j];
				if (!ob.immobile || ob.moveDef != nullptr)
					return false;
				add(ob.pos.y);
				add(ob.height);
				add(ob.crushResistance);
				out.push_back(ob.IsInWater() | (ob.IsUnderWater()<<1) | (ob.crushable<<2) |
					(ob.IsBlocking()<<3) | (ob.pos.IsInBounds()<<4) |
					(ob.HasCollidableStateBit(CSolidObject::CSTATE_BIT_SOLIDOBJECTS)<<5));
			}
		}
		return true;
	}

	// Private, same-build cache. Key the file on the effective initial inputs
	// as well as the archives, since game Lua can change the map at startup.
	struct InitialPathCache {
		static constexpr size_t maxBytes = 512u << 20;
		sha512::raw_digest key = {};
		std::string file;
		unsigned roots = 0;

		bool Prepare(const sha512::raw_digest& map, const sha512::raw_digest& game, int rootSize, unsigned count) {
			const char* dir = std::getenv("BAR_QTPFS_CACHE_DIR");
			if (!CGameSetup::forceOnlyLocal || !dir || dir[0] != '/')
				return false;
			struct stat st;
			if (lstat(dir, &st) || !S_ISDIR(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 0077) != 0)
				return false;

			std::vector<uint32_t> inputs;
			if (!ReadPathInputs(inputs))
				return false;
			roots = (mapDims.mapx / rootSize) * (mapDims.mapy / rootSize);
			inputs.insert(inputs.end(), {1u, count, roots, sizeof(InitialLayer::Node),
				sizeof(INode::NeighbourPoints), sizeof(NodeLayer::NodeSpeedBinCache), POOL_TOTAL_SIZE});
			for (const auto& digest: {map, game})
				inputs.insert(inputs.end(), digest.begin(), digest.end());
			const auto& version = SpringVersion::GetFull();
			inputs.insert(inputs.end(), version.begin(), version.end());
			inputs.push_back(version.size());
			sha512::calc_digest(reinterpret_cast<const uint8_t*>(inputs.data()), inputs.size() * sizeof(uint32_t), key.data());
			sha512::hex_digest hex;
			sha512::dump_digest(key, hex);
			file = std::string(dir) + "/qtpfs-v1-" + hex.data() + ".bin";
			return true;
		}

		// Native fixed-width records only. Check bounds before allocation and
		// validate every layer and the file CRC before touching live state.
		struct Stream {
			FILE* fp;
			size_t remaining;
			bool writing;
			uint32_t crc = 0;

			template<typename T>
			bool Transfer(T* ptr, size_t count) {
				static_assert(std::is_trivially_copyable_v<T>);
				if (count > remaining / sizeof(T))
					return false;
				if (count == 0)
					return true;
				const size_t bytes = sizeof(T) * count;
				if ((writing ? fwrite(ptr, 1, bytes, fp) : fread(ptr, 1, bytes, fp)) != bytes)
					return false;
				crc = crc32(crc, reinterpret_cast<const Bytef*>(ptr), bytes);
				remaining -= bytes;
				return true;
			}

			template<typename T>
			bool Vector(std::vector<T>& data, size_t count) {
				if (count > remaining / sizeof(T))
					return false;
				if (!writing)
					data.resize(count);
				return data.size() == count && Transfer(data.data(), count);
			}

			bool Layer(InitialLayer& l, unsigned roots) {
				uint32_t header[] = {uint32_t(l.nodes.size()), uint32_t(l.edges.size()), l.leaves, l.open, l.closed};
				if (!Transfer(header, 5) || header[0] > POOL_TOTAL_SIZE || header[1] > 16ull * header[0])
					return false;
				l.leaves = header[2];
				l.open = header[3];
				l.closed = header[4];
				const size_t sectors = size_t(mapDims.mapx) * mapDims.mapy / NodeLayer::NODE_CACHE_SECTOR_SIZE;
				return Vector(l.nodes, header[0]) && Vector(l.edges, header[1]) &&
					Vector(l.squares, sectors * NodeLayer::NODE_CACHE_SECTOR_SIZE) && l.Valid(roots);
			}
		};

		bool Read(std::vector<InitialLayer>& layers) const {
			const int fd = ::open(file.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
			if (fd < 0)
				return false;
			struct stat st;
			if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid != geteuid() || (st.st_mode & 0077) ||
				st.st_size < off_t(key.size() + 4) || st.st_size > off_t(maxBytes)) {
				close(fd);
				return false;
			}
			FILE* fp = fdopen(fd, "rb");
			if (!fp) {
				close(fd);
				return false;
			}
			Stream in{fp, size_t(st.st_size) - 4, false};
			sha512::raw_digest stored;
			bool ok = in.Transfer(stored.data(), stored.size()) && stored == key;
			for (auto& layer: layers)
				ok = ok && in.Layer(layer, roots);
			uint32_t crc;
			ok = ok && in.remaining == 0 && fread(&crc, sizeof(crc), 1, fp) == 1 && crc == in.crc;
			fclose(fp);
			return ok;
		}

		bool Write(const std::vector<NodeLayer>& layers, std::vector<InitialLayer>* keep = nullptr) {
			std::string temp = file + ".XXXXXX";
			const int fd = mkstemp(temp.data());
			if (fd < 0)
				return false;
			FILE* fp = fdopen(fd, "wb");
			if (!fp) {
				close(fd);
				unlink(temp.c_str());
				return false;
			}
			Stream out{fp, maxBytes - 4, true};
			bool ok = out.Transfer(key.data(), key.size());
			if (keep) {
				keep->clear();
				keep->reserve(layers.size());
			}
			for (const auto& layer: layers) {
				InitialLayer snapshot;
				if (!ok || !snapshot.Capture(layer) || !out.Layer(snapshot, roots)) {
					ok = false;
					break;
				}
				if (keep)
					keep->emplace_back(std::move(snapshot));
			}
			ok = ok && fwrite(&out.crc, sizeof(out.crc), 1, fp) == 1;
			ok = fclose(fp) == 0 && ok;
			if (ok && rename(temp.c_str(), file.c_str()) == 0)
				return true;
			unlink(temp.c_str());
			return false;
		}
	};
}
