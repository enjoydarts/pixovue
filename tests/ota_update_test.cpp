#include "OtaUpdate.hpp"

#include <cassert>
#include <cstring>
#include <iostream>
#include <string>

using namespace pixovue::ota;

std::string profile(const char* version, bool rgb888, const char* hash = nullptr) {
  char url[256]{};
  assert(expectedAssetUrl(version, rgb888, url, sizeof(url)));
  const std::string digest = hash ? hash : std::string(64, 'a');
  return std::string("{\"url\":\"") + url + "\",\"size\":1024,\"sha256\":\"" + digest + "\"}";
}

std::string manifest(const char* version = "2.1.0", const char* board = "d1001-v1",
                     const char* layout = "ab-v1") {
  return std::string("{\"schemaVersion\":1,\"version\":\"") + version + "\",\"board\":\"" + board +
      "\",\"layout\":\"" + layout + "\",\"profiles\":{\"rgb888\":" + profile(version, true) +
      ",\"rgb565\":" + profile(version, false) + "}}";
}

Status parse(const std::string& json, bool rgb888, Offer& output, const char* running = "2.0.0") {
  return parseManifest(reinterpret_cast<const uint8_t*>(json.data()), json.size(), running, rgb888, output);
}

int main() {
  assert(compareVersion("2.1.0", "2.0.99") > 0);
  assert(compareVersion("2.0.0", "2.0.0") == 0);
  assert(compareVersion("2.0.0", "2.1.0") < 0);
  uint32_t versionParts[3]{};
  assert(parseVersion("10.20.300", versionParts) && versionParts[0] == 10 && versionParts[2] == 300);
  assert(!parseVersion("02.0.0", versionParts));
  assert(!parseVersion("2.0", versionParts));
  assert(!parseVersion("2.0.0-rc.1", versionParts));

  Offer selected{};
  const std::string valid = manifest();
  assert(parse(valid, true, selected) == Status::Available);
  assert(std::strcmp(selected.version, "2.1.0") == 0 && std::strcmp(selected.profile, "rgb888") == 0);
  assert(selected.size == 1024 && selected.sha256[0] == 0xaa);
  assert(parse(valid, false, selected) == Status::Available && std::strcmp(selected.profile, "rgb565") == 0);
  assert(parse(manifest("2.0.0"), true, selected) == Status::NoUpdate);
  assert(std::strcmp(selected.version, "2.0.0") == 0 && std::strcmp(selected.profile, "rgb888") == 0);
  assert(parse(manifest("2.1.0", "other-board"), true, selected) == Status::UnsupportedTarget);
  assert(parse(manifest("2.1.0", "d1001-v1", "factory"), true, selected) == Status::UnsupportedTarget);
  std::string invalidVersion = valid;
  const auto versionAt = invalidVersion.find("\"version\":\"2.1.0\"");
  assert(versionAt != std::string::npos);
  invalidVersion.replace(versionAt, std::strlen("\"version\":\"2.1.0\""), "\"version\":\"02.1.0\"");
  assert(parse(invalidVersion, true, selected) == Status::InvalidManifest);

  std::string extra = valid;
  extra.insert(1, "\"unexpected\":true,");
  assert(parse(extra, true, selected) == Status::InvalidManifest);
  std::string wrongUrl = valid;
  const auto urlStart = wrongUrl.find("https://github.com/");
  assert(urlStart != std::string::npos);
  wrongUrl.replace(urlStart, std::strlen("https://github.com/"), "https://attacker.invalid/");
  assert(parse(wrongUrl, true, selected) == Status::InvalidManifest);
  std::string wrongProfileUrl = valid;
  const auto rgb565 = wrongProfileUrl.find("pixovue-d1001-v1-rgb565-2.1.0.bin");
  assert(rgb565 != std::string::npos);
  wrongProfileUrl.replace(rgb565, std::strlen("pixovue-d1001-v1-rgb565-2.1.0.bin"), "pixovue-d1001-v1-2.1.0.bin");
  assert(parse(wrongProfileUrl, false, selected) == Status::InvalidManifest);
  std::string invalidHash = valid;
  const auto hash = invalidHash.find(std::string(64, 'a'));
  assert(hash != std::string::npos);
  invalidHash.replace(hash, 64, "not-a-sha256");
  assert(parse(invalidHash, true, selected) == Status::InvalidManifest);

  const std::string oversized(kManifestLimit + 1, ' ');
  assert(parse(oversized, true, selected) == Status::InvalidManifest);
  assert(std::strcmp(statusText(Status::RebootRequired), "再起動が必要です") == 0);
  std::cout << "ota update: ok\n";
}
