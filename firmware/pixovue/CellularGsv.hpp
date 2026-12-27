#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>

namespace pixovue::cellular_usb {

// Consumes a byte stream and retains only aggregate GNSS reception metrics.
// The line buffer is transient and is cleared after each sentence.
class GsvMonitor {
 public:
  uint32_t sentences=0;
  uint32_t gsv=0;
  uint8_t peakView=0;
  uint8_t peakSnr=0;

  void feed(uint8_t byte) {
    if (byte=='$') {
      begin();
      return;
    }
    if (byte=='\r' || byte=='\n') {
      finish();
      return;
    }
    if (!inSentence_ || malformed_) return;
    if (starSeen_) {
      uint8_t nibble;
      if (checksumDigits_>=2 || !hex(static_cast<char>(byte),nibble)) {malformed_=true;return;}
      expectedChecksum_=static_cast<uint8_t>((expectedChecksum_<<4)|nibble);
      ++checksumDigits_;
      return;
    }
    if (byte<0x20 || byte>0x7e) {malformed_=true;return;}
    if (byte=='*') {starSeen_=true;return;}
    checksum_^=byte;
    if (prefixUsed_<prefix_.size()) {
      prefix_[prefixUsed_++]=static_cast<char>(byte);
      if (prefixUsed_==prefix_.size()) {
        gsvSentence_=prefix_[2]=='G'&&prefix_[3]=='S'&&prefix_[4]=='V';
        if (gsvSentence_) {
          for (char c:prefix_) if (!append(c)) return;
        }
      }
    } else if (gsvSentence_ && !append(static_cast<char>(byte))) return;
  }

 private:
  static constexpr size_t maxFields=32;
  std::array<char,128> line_{};
  std::array<char,5> prefix_{};
  size_t used_=0,prefixUsed_=0;
  uint8_t checksum_=0,expectedChecksum_=0,checksumDigits_=0;
  bool inSentence_=false,starSeen_=false,malformed_=false,gsvSentence_=false;

  static bool hex(char c,uint8_t& out) {
    if (c>='0'&&c<='9') out=static_cast<uint8_t>(c-'0');
    else if (c>='A'&&c<='F') out=static_cast<uint8_t>(c-'A'+10);
    else if (c>='a'&&c<='f') out=static_cast<uint8_t>(c-'a'+10);
    else return false;
    return true;
  }
  static bool decimal(std::string_view text,unsigned max,unsigned& value) {
    if (text.empty()) return false;
    unsigned n=0;
    for (char c:text) {
      if (c<'0'||c>'9') return false;
      const unsigned digit=static_cast<unsigned>(c-'0');
      if (n>(max-digit)/10) return false;
      n=n*10+digit;
    }
    value=n;
    return true;
  }
  static bool optionalDecimal(std::string_view text,unsigned max,unsigned& value) {
    if (text.empty()) {value=0;return true;}
    return decimal(text,max,value);
  }
  void begin() {
    clearLine();
    inSentence_=true;starSeen_=malformed_=gsvSentence_=false;
  }
  bool append(char c) {
    if (used_==line_.size()) {malformed_=true;return false;}
    line_[used_++]=c;
    return true;
  }
  void clearLine() {
    for (size_t i=0;i<used_;++i) line_[i]=0;
    prefix_.fill(0);
    used_=prefixUsed_=0;
    checksum_=expectedChecksum_=checksumDigits_=0;
    inSentence_=starSeen_=malformed_=gsvSentence_=false;
  }
  static bool split(std::string_view body,std::array<std::string_view,maxFields>& fields,size_t& count) {
    count=0;
    while (true) {
      if (count==fields.size()) return false;
      const size_t comma=body.find(',');
      fields[count++]=body.substr(0,comma);
      if (comma==body.npos) return true;
      body.remove_prefix(comma+1);
    }
  }
  static bool parseGsv(std::string_view body,uint8_t& view,uint8_t& snrPeak) {
    std::array<std::string_view,maxFields> fields{};
    size_t count=0;
    if (!split(body,fields,count) || count<4 || fields[0].size()!=5 ||
        fields[0].substr(2)!="GSV") return false;
    unsigned total,number,satellites;
    if (!decimal(fields[1],9,total) || !total || !decimal(fields[2],9,number) ||
        !number || number>total || !decimal(fields[3],99,satellites)) return false;
    const size_t rest=count-4;
    const bool hasSignalId=(rest%4)==1;
    if ((!hasSignalId && rest%4) || rest>(4u*4u+1u)) return false;
    const size_t groupFields=rest-(hasSignalId?1u:0u);
    if (groupFields/4>4) return false;
    uint8_t candidatePeak=0;
    for (size_t i=0;i<groupFields;i+=4) {
      unsigned id,elevation,azimuth,signal;
      if (!optionalDecimal(fields[4+i],999,id) || !optionalDecimal(fields[5+i],90,elevation) ||
          !optionalDecimal(fields[6+i],359,azimuth) || !optionalDecimal(fields[7+i],99,signal)) return false;
      if (!fields[7+i].empty() && signal>candidatePeak) candidatePeak=static_cast<uint8_t>(signal);
    }
    if (hasSignalId) {
      unsigned signalId;
      if (!optionalDecimal(fields[count-1],255,signalId)) return false;
    }
    view=static_cast<uint8_t>(satellites);
    snrPeak=candidatePeak;
    return true;
  }
  void finish() {
    if (!inSentence_) return;
    const bool valid=!malformed_&&prefixUsed_==prefix_.size()&&starSeen_&&checksumDigits_==2&&
      checksum_==expectedChecksum_;
    if (!valid) {clearLine();return;}
    for (char c:prefix_) {
      if (!((c>='A'&&c<='Z')||(c>='0'&&c<='9'))) {clearLine();return;}
    }
    if (gsvSentence_) {
      uint8_t view=0,snr=0;
      if (!parseGsv(std::string_view(line_.data(),used_),view,snr)) {clearLine();return;}
      if (gsv!=std::numeric_limits<uint32_t>::max()) ++gsv;
      if (view>peakView) peakView=view;
      if (snr>peakSnr) peakSnr=snr;
    }
    if (sentences!=std::numeric_limits<uint32_t>::max()) ++sentences;
    clearLine();
  }
};

}  // namespace pixovue::cellular_usb
