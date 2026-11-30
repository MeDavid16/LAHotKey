# Builds HotKeyVault.exe (Windows x64) with MinGW-w64. On Windows, use build.bat instead.
CC      = x86_64-w64-mingw32-gcc
WINDRES = x86_64-w64-mingw32-windres
CFLAGS  = -std=c11 -Os -municode -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 \
          -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -ffunction-sections -fdata-sections -fno-asynchronous-unwind-tables \
          -fno-ident -fno-stack-protector
LDFLAGS = -municode -mwindows -s -Wl,--gc-sections -Wl,--build-id=none -static-libgcc
LIBS    = -lcomctl32 -lcrypt32 -lshell32 -luser32 -lgdi32 -ladvapi32
OUT     = dist/LAHotkey.exe

$(OUT): src/main.c src/store.c src/core.c src/known.c src/hook.c src/*.h res/app.rc res/app.manifest res/icon.ico
	mkdir -p dist build
	$(WINDRES) -O coff res/app.rc -o build/app.res
	$(CC) $(CFLAGS) src/main.c src/store.c src/core.c src/known.c src/hook.c build/app.res -o $@ $(LDFLAGS) $(LIBS)
	@ls -l $@

test:
	mkdir -p build
	cc -std=c11 -Wall -Wextra -O2 -Isrc tests/test_core.c src/core.c src/known.c -o build/test_core && ./build/test_core

clean:
	rm -rf build dist
.PHONY: test clean
