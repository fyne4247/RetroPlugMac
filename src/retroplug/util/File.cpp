#include "File.h"

#include <fstream>
#include <limits>
#include <sstream>
#include <type_traits>

#ifdef __APPLE__
#include <cstdio>
#include <cstdlib>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "DataBuffer.h"
#include "fs.h"

static bool validSize(size_t size) {
	return size <= static_cast<size_t>((std::numeric_limits<std::streamsize>::max)());
}

template <typename Buffer>
static bool readBinary(const tstring& path, Buffer& target) {
	std::error_code error;
	if (!fs::is_regular_file(path, error)) return false;
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	const auto end = file.tellg();
	if (end < 0 || !file.seekg(0)) return false;
	const auto size = static_cast<size_t>(end);
	if (!validSize(size) || static_cast<std::streamoff>(size) != end) return false;
	Buffer result;
	result.resize(size);
	if (size && !file.read(reinterpret_cast<char*>(result.data()), size)) return false;
	if constexpr (std::is_same_v<Buffer, DataBuffer<char>>) {
		// A caller can supply a non-owning view on external storage.
		if (target.data()) {
			target.resize(size);
			if (size) target.write(result.data(), size);
			return true;
		}
	}
	target = std::move(result);
	return true;
}

bool readFile(const tstring& path, std::vector<std::byte>& target) {
	return readBinary(path, target);
}

bool readFile(const tstring& path, DataBuffer<char>* target) {
	return target && readBinary(path, *target);
}

bool readFile(const tstring& path, std::byte* target, size_t size, bool binary) {
	if ((!target && size) || !validSize(size)) return false;
	std::ifstream file(path, binary ? std::ios::binary : std::ios::in);
	return file && (!size || file.read(reinterpret_cast<char*>(target), size));
}

bool readFile(const tstring& path, std::string& target) {
	std::error_code error;
	if (!fs::is_regular_file(path, error)) return false;
	std::ifstream file(path);
	if (!file) return false;
	std::ostringstream text;
	text << file.rdbuf();
	if (file.bad() || text.bad()) return false;
	target = text.str();
	return true;
}

bool writeFile(const tstring& path, const std::vector<std::byte>& data) {
	return writeFile(path, data.data(), data.size());
}

bool writeFile(const tstring& path, const DataBuffer<char>* data) {
	return data && writeFile(path, reinterpret_cast<const std::byte*>(data->data()), data->size());
}

bool writeFile(const tstring& path, const std::string& data) {
	return writeFile(path, reinterpret_cast<const std::byte*>(data.data()), data.size());
}

#ifdef __APPLE__
// A failed save must leave an existing cartridge or project intact. Create
// the temporary file in the destination directory so rename is atomic.
static bool replaceFile(const tstring& path, const std::byte* data, size_t size) {
	if (path.empty()) return false;
	std::string destination = path;
	struct stat info;
	const bool existing = lstat(path.c_str(), &info) == 0;
	if (existing) {
		if (S_ISLNK(info.st_mode)) {
			char* resolved = realpath(path.c_str(), nullptr);
			if (!resolved) return false;
			destination = resolved;
			std::free(resolved);
			if (stat(destination.c_str(), &info) != 0) return false;
		}
		if (!S_ISREG(info.st_mode) || access(destination.c_str(), W_OK) != 0) return false;
	}
	auto temp = (fs::path(destination).parent_path() / ".retroplug-XXXXXX").string();
	const int fd = mkstemp(temp.data());
	if (fd < 0) return false;
	FILE* file = fdopen(fd, "wb");
	bool ok = false;
	if (file) {
		ok = !size || std::fwrite(data, 1, size, file) == size;
		if (existing && fchmod(fd, info.st_mode & 0777) != 0) ok = false;
		if (std::fclose(file) != 0) ok = false;
	} else {
		close(fd);
	}
	if (ok && std::rename(temp.c_str(), destination.c_str()) == 0) return true;
	std::remove(temp.c_str());
	return false;
}
#endif

bool writeFile(const tstring& path, const std::byte* data, size_t size, bool binary) {
	if ((!data && size) || !validSize(size)) return false;
#ifdef __APPLE__
	// macOS uses the same byte representation for text and binary files.
	return replaceFile(path, data, size);
#else
	std::ofstream file(path, binary ? std::ios::binary : std::ios::out);
	if (!file) return false;
	if (size) file.write(reinterpret_cast<const char*>(data), size);
	file.close();
	return !file.fail();
#endif
}
