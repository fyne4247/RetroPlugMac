#include <cassert>
#include <cstdint>
#include <stdexcept>
#include <filesystem>
#include <iostream>
#include <unistd.h>
#include "retroplug/util/File.h"

#include "retroplug/util/DataBuffer.h"

static void checkFiles() {
	namespace fs = std::filesystem;
	char directory[] = "file-test-XXXXXX";
	const char* created = mkdtemp(directory);
	assert(created);
	const fs::path root(created);
	const auto path = (root / "Sound ü.sav").string();
	const auto link = (root / "alias.sav").string();
	const auto missing = (root / "absent" / "missing.sav").string();
	std::string value("one\0two", 7);
	assert(!readFile(missing, value) && value.size() == 7);
	assert(!writeFile(missing, value) && !writeFile(root.string(), value));
	std::vector<std::byte> bytes{std::byte{7}};
	assert(!readFile(path, bytes) && bytes.size() == 1);
	assert(!readFile(root.string(), bytes));
	assert(writeFile(path, value));
	assert(readFile(path, bytes) && bytes.size() == 7 && bytes[3] == std::byte{0});
	std::byte tooLarge[8]{};
	assert(!readFile(path, tooLarge, sizeof(tooLarge)));
	char storage[7]{};
	DataBuffer<char> buffer(storage, sizeof(storage), false);
	assert(readFile(path, &buffer) && buffer.data() == storage && !memcmp(storage, value.data(), 7));
	assert(!readFile(missing, &buffer) && buffer.size() == 7);
	assert(!writeFile(path, static_cast<const std::byte*>(nullptr), 3));
	assert(readFile(path, value) && value == std::string("one\0two", 7));
	fs::create_symlink("Sound ü.sav", link);
	assert(writeFile(link, std::string("next")) && fs::is_symlink(link));
	assert(readFile(path, value) && value == "next");
	assert(writeFile(path, std::string()) && readFile(path, bytes) && bytes.empty());
	assert(fs::remove(link) && fs::remove(path) && fs::remove(root));
}

int main() {
	DataBuffer<char> buffer(4);
	const char initial[] = { 1, 2, 3, 4 };
	buffer.write(initial, sizeof(initial));

	buffer.resize(8);
	assert(buffer.size() == 8);
	assert(buffer.capacity() >= 8);
	for (size_t i = 0; i < sizeof(initial); ++i) {
		assert(buffer.get(i) == initial[i]);
	}

	buffer.resize(2);
	assert(buffer.size() == 2);
	assert(buffer.capacity() >= 8);
	assert(buffer.get(0) == 1);
	assert(buffer.get(1) == 2);

	char externalData[] = { 5, 6, 7, 8 };
	DataBuffer<char> external(externalData, sizeof(externalData), false);
	assert(external.size() == sizeof(externalData));
	external.clear();
	for (char value : externalData) {
		assert(value == 0);
	}

	bool rejectedGrowth = false;
	try {
		external.resize(sizeof(externalData) + 1);
	} catch (const std::logic_error&) {
		rejectedGrowth = true;
	}
	assert(rejectedGrowth);

	DataBuffer<char> bytes(5);
	const char encoded[] = { 0, 0x78, 0x56, 0x34, 0x12 };
	bytes.write(encoded, sizeof(encoded));
	assert(bytes.readUint32(1) == UINT32_C(0x12345678));

	bool rejectedRead = false;
	try {
		bytes.readUint32(2);
	} catch (const std::out_of_range&) {
		rejectedRead = true;
	}
	assert(rejectedRead);
	for (bool writing : {false, true}) {
		bool blocked = false;
		try {
			if (writing) bytes.set(bytes.size(), 0);
			else bytes.get(bytes.size());
		} catch (const std::out_of_range&) {
			blocked = true;
		}
		assert(blocked);
	}
	DataBuffer<char> empty;
	empty.clear();
	assert(empty.clone().toString().empty());
	checkFiles();
	std::cout << "PASS: buffer bounds, short reads, failed writes and binary save replacement\n";
	return 0;
}
