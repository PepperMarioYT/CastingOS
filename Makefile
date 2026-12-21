CC ?= gcc
CFLAGS ?= -O2 -std=c11 -Wall -Wextra -Werror

.PHONY: test preview
build/generated/font_native.h: scripts/generate_font.py assets/NotoSans-Regular.ttf
	python3 scripts/generate_font.py --native $@

build/tests/casting-ui: build/generated/font_native.h src/casting.c src/media_share.c src/kvmcast.c src/kvmcast.h src/media_wire.h src/font_atlas.h src/media_share.h src/alpha_state.h src/prerelease.h src/auto_update.h src/battery_state.h src/settings_model.h src/local_photo.h src/file_types.h src/wifi_ui.c src/wifi_ui.h src/outputs.c src/outputs.h src/wfd_client.c src/wfd_client.h src/wfd_shared.h src/wfd_diag.h
	mkdir -p build/tests
	$(CC) $(CFLAGS) -Ibuild/generated src/casting.c src/media_share.c src/kvmcast.c src/wifi_ui.c src/outputs.c src/wfd_client.c -lz -lm -o $@

build/tests/kvc-probe: tests/kvc_probe.c src/kvmcast.c src/kvmcast.h src/media_wire.h src/font_atlas.h
	mkdir -p build/tests
	$(CC) $(CFLAGS) tests/kvc_probe.c src/kvmcast.c -lz -lm -o $@

build/tests/casting-media: src/casting_media.c src/media_wire.h
	mkdir -p build/tests
	$(CC) $(CFLAGS) $< -Wl,-l:libgdk_pixbuf-2.0.so.0 -Wl,-l:libgobject-2.0.so.0 -Wl,-l:libglib-2.0.so.0 -Wl,-l:libopenh264.so.8 -o $@

build/tests/casting-audio: src/casting_audio.c
	mkdir -p build/tests
	$(CC) $(CFLAGS) $< -Wl,-l:libasound.so.2 -o $@

build/tests/casting-wfd-media: src/wfd_media.c src/wfd_shared.h
	mkdir -p build/tests
	$(CC) $(CFLAGS) $< -Wl,-l:libgstreamer-1.0.so.0 -Wl,-l:libgstapp-1.0.so.0 -Wl,-l:libglib-2.0.so.0 -o $@

build/tests/casting-wfd-radio: src/wfd_radio.c src/wfd_shared.h src/wfd_probe.h src/wfd_diag.h
	mkdir -p build/tests
	$(CC) $(CFLAGS) $< -o $@

build/tests/wfd-radio-test: tests/test_wfd_radio.c src/wfd_radio.c src/wfd_shared.h src/wfd_probe.h src/wfd_diag.h
	mkdir -p build/tests
	$(CC) $(CFLAGS) $< -o $@

build/tests/casting-clock: src/casting_clock.c
	mkdir -p build/tests
	$(CC) $(CFLAGS) $< -o $@

test: build/tests/casting-clock build/tests/wfd-radio-test build/tests/casting-ui build/tests/kvc-probe build/tests/casting-media build/tests/casting-audio build/tests/casting-wfd-media build/tests/casting-wfd-radio
	build/tests/casting-ui --self-test
	build/tests/casting-clock --self-test
	build/tests/wfd-radio-test
	python3 tests/test_experimental_probe.py
	python3 tests/test_kvc.py build/tests/kvc-probe
	python3 tests/test_sender.py
	python3 tests/test_media.py
	python3 tests/test_flow.py
	python3 tests/test_wfd.py

preview: build/tests/casting-ui
	mkdir -p build/previews
	build/tests/casting-ui --preview build/previews

.PHONY: test-beta
test-beta: test
	python3 tests/test_share.py
	python3 tests/test_photo.py

build/tests/test-auto-update: tests/test_auto_update.c src/auto_update.h
	mkdir -p build/tests
	$(CC) $(CFLAGS) $< -o $@

.PHONY: test-updates
test-updates: test-beta build/tests/test-auto-update
	build/tests/test-auto-update
	python3 tests/test_updates.py

build/tests/casting-photo: src/casting_photo.c
	mkdir -p build/tests
	$(CC) $(CFLAGS) $< -Wl,-l:libgdk_pixbuf-2.0.so.0 -Wl,-l:libgobject-2.0.so.0 -Wl,-l:libglib-2.0.so.0 -Wl,-l:libwebp.so.7 -o $@

build/tests/casting-files: src/casting_files.c src/wfd_shared.h
	mkdir -p build/tests
	$(CC) $(CFLAGS) $< -Wl,-l:libgstreamer-1.0.so.0 -Wl,-l:libgstapp-1.0.so.0 -Wl,-l:libgobject-2.0.so.0 -Wl,-l:libglib-2.0.so.0 -o $@

.PHONY: test-files
test-files: build/tests/casting-photo build/tests/casting-files build/tests/casting-audio
	python3 tests/test_files.py

.PHONY: test-wallpapers
test-wallpapers: build/tests/casting-photo
	python3 tests/test_wallpapers.py
