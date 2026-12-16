# Included after Premake's AU makefile, from build/gmake2.
CHECK_CXX = clang++ -std=c++17 -Wno-deprecated-declarations $(INCLUDES) $(DEFINES)
CHECK_SANITIZERS = -UNDEBUG -fsanitize=address,undefined -fno-omit-frame-pointer
.PHONY: native-checks
native-checks: message-checks watch-checks
	@$(CHECK_CXX) $(CHECK_SANITIZERS) ../../tests/MenuTests.cpp ../../src/plugin/view/Menu.cpp ../../src/retroplug/platform/Menu.cpp -o ../MenuTests
	@../MenuTests
	@$(CHECK_CXX) $(CHECK_SANITIZERS) ../../tests/DataBufferTests.cpp ../../src/retroplug/util/File.cpp -o ../DataBufferTests
	@../DataBufferTests
	@$(CHECK_CXX) ../../tests/EditorTests.cpp $(LIBS) -framework AppKit -framework CoreFoundation -framework CoreServices -framework IOKit -framework CoreAudio -framework Security -o ../EditorTests

.PHONY: message-checks
message-checks:
	@$(CHECK_CXX) $(CHECK_SANITIZERS) ../../tests/MessageTests.cpp -o ../MessageTests
	@../MessageTests

.PHONY: watch-checks
watch-checks:
	@$(CHECK_CXX) $(CHECK_SANITIZERS) ../../tests/FileWatcherTests.cpp ../../thirdparty/simplefilewatcher/source/FileWatcher.cpp ../../thirdparty/simplefilewatcher/source/FileWatcherOSX.cpp -o ../FileWatcherTests
	@../FileWatcherTests
