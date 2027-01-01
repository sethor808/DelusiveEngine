#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

//One tick of live play state, kept for dev rewind. The same Sync calls write the state
//and read it back, so each object lists its live fields once and the order can't drift.
//Authored fields that never change in play are left out.
class TickState {
public:
	TickState(std::vector<std::byte>& data, bool loading) : data(data), loading(loading) {}

	bool IsLoading() const { return loading; }

	template<typename T>
	void Sync(T& value) {
		static_assert(std::is_trivially_copyable_v<T>, "Sync its fields one by one or add an overload");
		SyncBytes(&value, sizeof(T));
	}

	void Sync(std::string& value) {
		size_t size = value.size();
		if (!SyncSize(size)) return;
		if (loading) value.resize(size);
		SyncBytes(value.data(), size);
	}

	template<typename T>
	void Sync(std::vector<T>& values) {
		size_t size = values.size();
		if (!SyncSize(size)) return;
		if (loading) values.resize(size);
		for (T& value : values) Sync(value);
	}

	template<typename K, typename V>
	void Sync(std::unordered_map<K, V>& values) {
		size_t size = values.size();
		if (!SyncSize(size)) return;
		if (!loading) {
			for (auto& [key, value] : values) {
				K savedKey = key;
				Sync(savedKey);
				Sync(value);
			}
			return;
		}

		values.clear();
		for (size_t i = 0; i < size && !failed; ++i) {
			K key{};
			V value{};
			Sync(key);
			Sync(value);
			values[key] = value;
		}
	}

	//Lists that can change mid-play (an edit, a new loadout) must match, or the rest of the block is dropped
	bool SyncCount(size_t count) {
		size_t saved = count;
		Sync(saved);
		if (loading && saved != count) failed = true;
		return !failed;
	}

	//A size-prefixed section; a read that fails inside it skips to its end and the next one reads on
	template<typename F>
	void Block(F&& sync) {
		uint32_t size = 0;
		if (!loading) {
			const size_t start = data.size();
			Sync(size);
			sync();
			size = static_cast<uint32_t>(data.size() - start - sizeof(size));
			std::memcpy(data.data() + start, &size, sizeof(size));
			return;
		}

		Sync(size);
		if (failed) return;
		const size_t end = offset + size;
		sync();
		failed = end > data.size();
		offset = end;
	}

private:
	std::vector<std::byte>& data;
	size_t offset = 0;
	bool loading;
	bool failed = false;

	//A size read back can't run past the data left
	bool SyncSize(size_t& size) {
		Sync(size);
		if (loading && size > data.size() - offset) failed = true;
		return !failed;
	}

	void SyncBytes(void* bytes, size_t size) {
		if (failed || size == 0) return;
		if (!loading) {
			const std::byte* source = static_cast<const std::byte*>(bytes);
			data.insert(data.end(), source, source + size);
			return;
		}
		if (size > data.size() - offset) {
			failed = true;
			return;
		}
		std::memcpy(bytes, data.data() + offset, size);
		offset += size;
	}
};
