PYTHON ?= python3
D1001_REV ?= v1
CXX ?= c++
.PHONY: test test-pixovue setup-fw-d1001 fw-pixovue-d1001 fw-pixovue-d1001-fixture verify-pixovue

test: test-pixovue

.PHONY: test-cellular fw-pixovue-d1001-cellular
fw-pixovue-d1001-cellular:
	PIXOVUE_CELLULAR=1 $(MAKE) fw-pixovue-d1001

test-cellular:
	mkdir -p build/host
	$(PYTHON) tests/test_cellular_runtime.py
	$(PYTHON) -m unittest discover -s tests -p 'test_d1001_cellular*.py'
	for src in $(filter-out tests/cellular_runtime_test.cpp,$(wildcard tests/cellular_*_test.cpp)); do \
	  exe="build/host/$$(basename "$$src" .cpp)"; \
	  $(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -Ifirmware/platform/d1001 "$$src" -o "$$exe" && "$$exe" || exit 1; \
	done

test-pixovue: test-cellular
	mkdir -p build/host
	$(PYTHON) -m unittest discover -s tests -p 'test_d1001_wdt_*.py'
	for test in timing crash lcd orientation; do $(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -Ifirmware/platform/d1001 tests/d1001_$$test"_test.cpp" -o build/host/$$test && build/host/$$test || exit 1; done
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue tests/eew_state_test.cpp -o build/host/eew-state
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Itests/support/chime -Ifirmware/platform/d1001 tests/chime_delivery_test.cpp -o build/host/chime-delivery
	build/host/chime-delivery
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue tests/core_test.cpp -o build/host/core
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue tests/render_test.cpp -o build/host/render
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue tests/news_layout_test.cpp -o build/host/news-layout
	build/host/news-layout
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue tests/home_layout_test.cpp -o build/host/home-layout
	build/host/home-layout
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue tests/home_freshness_test.cpp -o build/host/home-freshness
	build/host/home-freshness
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue tests/home_api_test.cpp -o build/host/home-api
	build/host/home-api
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue tests/smart_profiles_test.cpp -o build/host/smart-profiles
	build/host/smart-profiles
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue tests/status_overlay_test.cpp -o build/host/status-overlay
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue tests/framebuffer_region_test.cpp -o build/host/framebuffer-region
	$(CXX) -std=c++17 -Wall -Wextra -Werror tests/board_test.cpp -o build/host/board
	$(CXX) -std=c++17 -Wall -Wextra -Werror tests/traffic_test.cpp -o build/host/traffic
	$(CXX) -std=c++17 -Wall -Wextra -Werror tests/traffic_restrictions_test.cpp -o build/host/traffic-restrictions
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue tests/quality_test.cpp -o build/host/quality
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue tests/antialias_test.cpp -o build/host/antialias
	$(PYTHON) tests/test_smooth_font_generator.py
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror -Ifirmware/pixovue tests/smooth_font_test.cpp -o build/host/smooth-font
	build/host/smooth-font
	build/host/quality
	build/host/antialias
	build/host/core
	build/host/eew-state
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue tests/disaster_map_test.cpp -o build/host/disaster-map
	build/host/disaster-map
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue tests/disaster_detail_layout_test.cpp -o build/host/disaster-detail-layout
	build/host/disaster-detail-layout
	build/host/render
	build/host/status-overlay
	build/host/framebuffer-region
	for fixture in tests/fixtures/board/*.json; do build/host/board "$$fixture" || exit 1; done
	build/host/traffic
	build/host/traffic-restrictions

setup-fw-d1001:
	D1001_REV=$(D1001_REV) $(PYTHON) tools/d1001.py --setup

fw-pixovue-d1001:
	D1001_REV=$(D1001_REV) $(PYTHON) tools/d1001.py --product

verify-pixovue: test-pixovue fw-pixovue-d1001
	$(MAKE) test-settings
	$(MAKE) fw-pixovue-d1001-fixture

fw-pixovue-d1001-fixture:
	D1001_REV=$(D1001_REV) $(PYTHON) tools/d1001.py --fixture

# The firmware build downloads the locked ArduinoJson source used by this host test.
.PHONY: test-settings
test-settings:
	mkdir -p build/host/generated
	cp firmware/shared/*.hpp build/host/generated/
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Itools/observatory-host -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/d1001_wifi_geometry_test.cpp -o build/host/d1001-wifi
	build/host/d1001-wifi
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/d1001_upload_test.cpp -o build/host/crash-upload
	build/host/crash-upload
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -Itests/support -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/settings_test.cpp -o build/host/settings
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -Itests/support -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/gallery_data_test.cpp -o build/host/gallery-data
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/gallery_render_test.cpp -o build/host/gallery-render
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/ambient_data_test.cpp -o build/host/ambient-data
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/ota_update_test.cpp -o build/host/ota-update
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/space_alert_data_test.cpp -o build/host/space-alert-data
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/space_weather_home_model_test.cpp -o build/host/space-weather-home-model
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue tests/space_alert_audio_test.cpp -o build/host/space-alert-audio
	build/host/settings
	build/host/gallery-data
	build/host/gallery-render
	build/host/ambient-data
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/home_snapshot_test.cpp -o build/host/home-snapshot
	build/host/home-snapshot
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/home_contract_test.cpp -o build/host/home-contract
	build/host/home-contract
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -Ibuild/host -Itests/support -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/home_services_test.cpp -o build/host/home-services
	node tests/home_services_fixtures.mjs | build/host/home-services
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/home_services_render_test.cpp -o build/host/home-services-render
	build/host/home-services-render
	build/host/ota-update
	build/host/space-alert-data
	build/host/space-weather-home-model
	build/host/space-alert-audio
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/disaster_data_test.cpp -lexpat -o build/host/disaster-data
	build/host/disaster-data
	$(CC) -std=c11 -DMINIZ_NO_ZLIB_COMPATIBLE_NAMES -c firmware/D1001/managed_components/m5stack__m5gfx/src/lgfx/utility/lgfx_miniz.c -o build/host/lgfx_miniz.o
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Itests/support/dmdata -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src -isystem firmware/D1001/managed_components/m5stack__m5gfx/src tests/dmdata_transport_test.cpp build/host/lgfx_miniz.o -o build/host/dmdata-transport
	build/host/dmdata-transport
	$(CXX) -std=c++17 -Wall -Wextra -Werror -DPIXOVUE_CELLULAR=1 -Itests/support/dmdata -Itests/support/cellular -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src -isystem firmware/D1001/managed_components/m5stack__m5gfx/src tests/dmdata_transport_test.cpp build/host/lgfx_miniz.o -o build/host/dmdata-transport-cellular
	build/host/dmdata-transport-cellular
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/infra_monitor_test.cpp -o build/host/infra-monitor
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/internet_health_test.cpp -o build/host/internet-health
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/scene_data_test.cpp -o build/host/scene-data
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/daily_scene_test.cpp -o build/host/daily-scene
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/scene_render_test.cpp -o build/host/scene-render
	build/host/infra-monitor
	build/host/internet-health
	build/host/scene-data
	build/host/daily-scene
	build/host/scene-render
	$(CXX) -std=c++17 -O1 -Wall -Wextra -Werror -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/portrait_scenes_test.cpp -o build/host/portrait-scenes
	build/host/portrait-scenes
	$(CXX) -std=c++17 -O1 -Wall -Wextra -Werror -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/observatory_moon_test.cpp -o build/host/observatory-moon
	build/host/observatory-moon
	$(CXX) -std=c++17 -O1 -Wall -Wextra -Werror -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tests/portrait_disaster_test.cpp -o build/host/portrait-disaster
	build/host/portrait-disaster
	$(CXX) -std=c++17 -Wall -Wextra -Werror -Ifirmware/pixovue tests/solar_terminator_test.cpp -o build/host/solar-terminator
	build/host/solar-terminator

.PHONY: fw-pixovue-d1001-rgb565
fw-pixovue-d1001-rgb565:
	D1001_REV=$(D1001_REV) $(PYTHON) tools/d1001.py --product --rgb565

.PHONY: preview-internet-health
preview-internet-health: test-settings
	mkdir -p build/host build/internet-health-preview
	$(CXX) -std=c++17 -O2 -Wall -Wextra -Werror -Ifirmware/pixovue -Ibuild/host -isystem firmware/D1001/managed_components/bblanchon__arduinojson/src tools/internet-health-preview.cpp -o build/host/internet-health-preview
	build/host/internet-health-preview tests/fixtures/internet-health/synthetic.json build/internet-health-preview
